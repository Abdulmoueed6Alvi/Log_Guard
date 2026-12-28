// LogGuard distributed WORKER.
//
// Connects to the coordinator, receives byte-range tasks, processes each task
// with the OpenMP engine (shared-memory parallelism inside the node), and
// returns the partial aggregate.  Threads: receiver (fills a task queue so
// the coordinator never blocks), heartbeat sender, and the compute thread
// (which runs an OpenMP team per task).
//
// --coord takes a list (primary,standby).  The worker follows the coordinator
// that answers WELCOME with the highest epoch of the job; if its coordinator
// dies or stays silent for --coord-timeout seconds it tries the next address.
//
// Usage: lg_worker --coord 192.168.1.10:5555 --data auth.log --threads 8 [--name w1]
//        [--block-kb 4096] [--schedule dynamic] [--reconnect-sec 0] [--serve]
//        [--encoding sharded|compact|raw] [--hb-ms 250]
//  sharded (default): thread-local maps are kept between tasks and encoded in
//  parallel into SHARDS sections (no merge inside the worker); compact/raw: the
//  thread-local maps are merged and encoded serially (Part 2 / early Part 3 path).
//  fault injection (for experiments):
//        [--die-after-tasks K]  crash (process exit) when the (K+1)-th task arrives
//        [--die-after-sec S]    crash S seconds after the first task arrives
//        [--hang-after-sec S]   freeze (no heartbeats, no results) after S seconds
//        [--slow F]             straggler: sleep F x compute time after each task
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include "engine.hpp"
#include "net.hpp"

using namespace lg;

struct TaskMsg { u32 id; u64 b, e, total, base; u8 shipped; std::string bytes; };

static double g_t0 = now_s();
#define WLOG(...) do { fprintf(stderr, "[worker %7.3f] ", now_s() - g_t0); fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); fflush(stderr); } while (0)

int main(int argc, char** argv) {
    Args a(argc, argv);
    std::string coord = a.get("--coord", "127.0.0.1:5555"), data = a.get("--data", "");
    auto addrs = parse_addrs(coord);
    if (addrs.empty()) { WLOG("--coord needs host:port[,host:port]"); return 1; }
    const bool ha = addrs.size() > 1;
    double coord_timeout = a.dbl("--coord-timeout", 2.0);
    size_t ai = 0;                       // address in use
    u64 job = 0, finished_job = 0; u32 epoch = 0;  // newest coordinator seen
    int threads = (int)a.num("--threads", omp_get_max_threads());
    u64 block = (u64)a.num("--block-kb", 4096) * 1024;
    std::string sched = a.get("--schedule", "dynamic");
    std::string name = a.get("--name", "worker");
    long long die_after_tasks = a.num("--die-after-tasks", -1);
    double die_after_sec = a.dbl("--die-after-sec", -1), hang_after_sec = a.dbl("--hang-after-sec", -1), slow = a.dbl("--slow", 0);
    double reconnect_sec = a.dbl("--reconnect-sec", ha ? 30 : 0);
    std::string encoding = a.has("--raw") ? "raw" : a.get("--encoding", "sharded");
    if (encoding != "sharded" && encoding != "compact" && encoding != "raw") { WLOG("unknown --encoding %s", encoding.c_str()); return 1; }
    int hb_ms = (int)a.num("--hb-ms", 250);
    bool serve = a.has("--serve");  // stay alive after SHUTDOWN and wait for the next job (LAN experiments)
    std::vector<Agg> locals((size_t)threads);  // thread-local aggregates, reused by every task
    ShardEncoder enc;
    u64 local_size = data.empty() ? 0 : file_size(data);

    std::atomic<bool> hang{false}, fault_armed{false};
    u64 tasks_done_total = 0;
    double cum_send = 0, cum_wait = 0, cum_compute = 0, cum_scan = 0, cum_tmerge = 0, cum_enc = 0;

    double t_lost = now_s();
    for (;;) {  // one iteration per connection (reconnect after coordinator restart)
        sock_t s = LG_BADSOCK;
        double tc = now_s();
        for (;;) {
            s = tcp_connect(addrs[ai].first, addrs[ai].second);
            if (s != LG_BADSOCK) break;
            ai = (ai + 1) % addrs.size();
            if (!serve && now_s() - tc > std::max(15.0, reconnect_sec)) { WLOG("cannot connect to %s", coord.c_str()); return 2; }
            std::this_thread::sleep_for(std::chrono::milliseconds(ha ? 50 : 300));
        }
        Writer hello;
        hello.str(name).put((u32)threads).put(local_size);
        if (!send_msg(s, M_HELLO, hello.s)) { LG_CLOSESOCK(s); continue; }
        {   // the first answer decides whether this coordinator may lead us
            u32 type = 0; std::string pl;
            set_recv_timeout(s, 5000);
            bool ok = recv_msg(s, type, pl) && type == M_WELCOME, stale = false;
            if (ok) {
                PReader r(pl);
                u64 j = r.get<u64>(); u32 ep = r.get<u32>();
                stale = j == finished_job || (j == job && ep < epoch);
                if (stale) { send_msg(s, M_STALE, std::string()); WLOG("refusing outdated coordinator (epoch %u, newest seen %u)", ep, epoch); }
                else { job = j; epoch = ep; }
            }
            if (!ok || stale) {
                LG_CLOSESOCK(s);
                if (!serve && now_s() - t_lost > std::max(15.0, reconnect_sec)) { WLOG("no active coordinator"); return 2; }
                ai = (ai + 1) % addrs.size();
                std::this_thread::sleep_for(std::chrono::milliseconds(ha ? 50 : 200));
                continue;
            }
            set_recv_timeout(s, ha ? (int)(coord_timeout * 1000) : 0);
            if (ha) set_send_timeout(s, (int)(coord_timeout * 1000));
        }
        WLOG("%s connected to %s:%d (%d threads, epoch %u)", name.c_str(), addrs[ai].first.c_str(), addrs[ai].second, threads, epoch);

        std::mutex send_mu, qmu;
        std::condition_variable qcv;
        std::deque<TaskMsg> q;
        std::atomic<bool> stop{false}, shutdown{false};

        std::thread hb([&] {
            while (!stop) {
                std::this_thread::sleep_for(std::chrono::milliseconds(hb_ms));
                if (stop) break;
                if (hang) continue;  // frozen node: stops heart-beating
                std::lock_guard<std::mutex> g(send_mu);
                if (!send_msg(s, M_HEARTBEAT, std::string())) { stop = true; qcv.notify_all(); }
            }
        });
        std::thread rx([&] {
            u32 type; std::string payload;
            while (!stop) {
                if (!recv_msg(s, type, payload)) break;
                if (type == M_CRASH && a.has("--allow-test-crash")) { WLOG("FAULT INJECTION: crash ordered by the coordinator"); lg::quit_now(3); }
                if (type == M_SHUTDOWN) { shutdown = true; break; }
                if (type == M_TASK) {
                    PReader r(payload);
                    TaskMsg t;
                    t.id = r.get<u32>(); t.b = r.get<u64>(); t.e = r.get<u64>(); t.total = r.get<u64>();
                    t.shipped = r.get<u8>(); t.base = r.get<u64>();
                    if (t.shipped) t.bytes = payload.substr(r.p);
                    std::lock_guard<std::mutex> g(qmu);
                    q.push_back(std::move(t));
                    qcv.notify_all();
                }
            }
            stop = true;
            if (ha && !shutdown) sock_abort(s);
            qcv.notify_all();
        });

        for (;;) {
            double w0 = now_s();
            TaskMsg t;
            {
                std::unique_lock<std::mutex> g(qmu);
                qcv.wait(g, [&] { return stop || !q.empty(); });
                if (q.empty()) break;
                t = std::move(q.front());
                q.pop_front();
            }
            if (tasks_done_total > 0) cum_wait += now_s() - w0;  // idle waiting for work
            if (!fault_armed) {
                fault_armed = true;
                if (die_after_sec >= 0) std::thread([=] {
                    std::this_thread::sleep_for(std::chrono::milliseconds((long long)(die_after_sec * 1000)));
                    WLOG("FAULT INJECTION: simulated crash after %.1f s", die_after_sec);
                    lg::quit_now(3);
                }).detach();
                if (hang_after_sec >= 0) std::thread([&, hang_after_sec] {
                    std::this_thread::sleep_for(std::chrono::milliseconds((long long)(hang_after_sec * 1000)));
                    WLOG("FAULT INJECTION: node frozen after %.1f s", hang_after_sec);
                    hang = true;
                }).detach();
            }
            if (die_after_tasks >= 0 && (long long)tasks_done_total >= die_after_tasks) {
                WLOG("FAULT INJECTION: simulated crash on task %u after %llu tasks", t.id, (unsigned long long)tasks_done_total);
                lg::quit_now(3);
            }
            double c0 = now_s();
            EngineStats es;
            u64 task_lines = 0;
            std::string blob;
            try {
                std::string bytes;
                std::function<std::unique_ptr<Source>()> mk;
                if (t.shipped) {
                    bytes = std::move(t.bytes);
                    const char* p = bytes.data();
                    u64 base = t.base, len = bytes.size(), total = t.total;
                    mk = [=] { return std::unique_ptr<Source>(new MemSource(p, base, len, total)); };
                } else {
                    if (t.total != local_size) throw std::runtime_error("local replica size differs from coordinator's file");
                    mk = [&] { return std::unique_ptr<Source>(new FileSource(data)); };
                }
                scan_range_into(locals, mk, t.b, t.e, threads, block, sched, &es);
                cum_scan += es.t_scan;
                double e0 = now_s();
                if (encoding == "sharded") {
                    enc.encode(locals.data(), (size_t)threads, threads, blob);
                    cum_enc += now_s() - e0;
                } else {
                    Agg all;  // serial merge, then serial encoding
                    for (int i = 0; i < threads; i++) all.merge(locals[(size_t)i]);
                    double e1 = now_s();
                    cum_tmerge += e1 - e0;
                    if (encoding == "compact") all.serialize_compact(blob); else all.serialize(blob);
                    cum_enc += now_s() - e1;
                }
                for (int i = 0; i < threads; i++) task_lines += locals[(size_t)i].lines;
            } catch (std::exception& ex) {
                WLOG("task %u failed: %s", t.id, ex.what());
                lg::quit_now(4);
            }
            double compute = now_s() - c0;
            cum_compute += compute;
            if (slow > 0) std::this_thread::sleep_for(std::chrono::milliseconds((long long)(compute * slow * 1000)));
            while (hang) std::this_thread::sleep_for(std::chrono::seconds(1));
            Writer res;
            res.put(t.id).put(compute).put(cum_send).put(cum_wait).put(cum_compute).put(task_lines);
            res.s += blob;
            double s0 = now_s();
            bool ok;
            {
                std::lock_guard<std::mutex> g(send_mu);
                ok = send_msg(s, M_RESULT, res.s);
            }
            cum_send += now_s() - s0;
            if (!ok) break;
            tasks_done_total++;
        }
        stop = true;
        LG_CLOSESOCK(s);
        rx.join();
        hb.join();
        t_lost = now_s();
        if (shutdown) finished_job = job;
        if (shutdown) {
            WLOG("%s shutdown: %llu tasks, compute %.3f s (scan %.3f, merge %.3f, encode %.3f), send %.3f s, idle %.3f s", name.c_str(),
                 (unsigned long long)tasks_done_total, cum_compute, cum_scan, cum_tmerge, cum_enc, cum_send, cum_wait);
            if (!serve) return 0;
            tasks_done_total = 0; cum_send = cum_wait = cum_compute = 0;
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            WLOG("--serve: waiting for the next job");
            continue;
        }
        if (serve && !ha) { std::this_thread::sleep_for(std::chrono::milliseconds(500)); continue; }
        if (reconnect_sec <= 0 && !serve) { WLOG("lost connection to coordinator"); return 2; }
        WLOG("lost connection, reconnecting...");
        ai = (ai + 1) % addrs.size();
    }
}
