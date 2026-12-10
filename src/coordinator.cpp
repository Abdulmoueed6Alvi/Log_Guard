// LogGuard distributed COORDINATOR (master).
//
// * Splits the input into byte-range tasks (data decomposition).
// * Dynamic, pull-style load balancing: each worker keeps up to --inflight
//   tasks; a new task is sent as soon as a result comes back.
// * Failure detection: TCP disconnect (crash) or missing heartbeats for
//   --hb-timeout seconds (frozen node / network partition).
// * Recovery: in-flight tasks of a dead worker go back to the queue and are
//   re-executed by survivors.  Results are merged exactly once per task id
//   (duplicates from speculation / late workers are discarded), so the final
//   output equals the sequential baseline.
// * Optional speculative execution of stragglers and coordinator
//   checkpoint/restart (--checkpoint FILE --checkpoint-every K --resume).
// * A separate merge thread folds results into the global aggregate while
//   the network loop keeps serving workers (pipelining).
//
// Usage: lg_coord --data auth.log --port 5555 --expect 3 --out report.txt
//        [--bind 0.0.0.0] [--task-mb 64] [--inflight 2] [--hb-timeout 3]
//        [--ship] [--speculate] [--checkpoint ck.bin --checkpoint-every 8 [--resume]]
//        [--json stats.json] [--ingress-mbps 117]
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <thread>
#include "net.hpp"

using namespace lg;

static double g_t0 = now_s();
#define CLOG(...) do { fprintf(stderr, "[coord %8.3f] ", now_s() - g_t0); fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); fflush(stderr); } while (0)

struct Task {
    u64 b = 0, e = 0;
    bool done = false;
    int attempts = 0;
    std::vector<int> runners;
    double t_start = 0, dur = 0;
};
struct WorkerC {
    int id = 0; sock_t s = LG_BADSOCK; std::string name; int threads = 0; u64 local_size = 0;
    bool alive = true; double last_seen = 0, joined = 0;
    std::vector<int> inflight;
    u64 tasks_done = 0, bytes_in = 0, bytes_out = 0, lines = 0;
    double compute = 0, send = 0, wait = 0, task_compute = 0;
};
struct FailEvent { double t; int worker; std::string name, reason; int requeued; double t_recovered = -1; std::vector<int> tasks; };

// --------------------------------------------------------------- merge thread
struct Merger {
    std::mutex mu;
    std::condition_variable cv;
    std::deque<std::pair<int, std::string>> q;
    bool closing = false;
    Agg global;
    std::vector<int> merged;
    double busy = 0, ck_time = 0;
    int ck_count = 0;
    std::string ck_path; int ck_every = 0; u64 size = 0, task_bytes = 0; u32 ntasks = 0;
    std::thread th;

    void start() { th = std::thread([this] { run(); }); }
    void push(int id, std::string&& blob) { std::lock_guard<std::mutex> g(mu); q.emplace_back(id, std::move(blob)); cv.notify_one(); }
    void finish() { { std::lock_guard<std::mutex> g(mu); closing = true; cv.notify_one(); } th.join(); }
    void run() {
        for (;;) {
            std::pair<int, std::string> item;
            {
                std::unique_lock<std::mutex> g(mu);
                cv.wait(g, [&] { return closing || !q.empty(); });
                if (q.empty()) return;
                item = std::move(q.front());
                q.pop_front();
            }
            double t0 = now_s();
            global.merge_blob(item.second.data(), item.second.size());
            merged.push_back(item.first);
            busy += now_s() - t0;
            if (!ck_path.empty() && ck_every > 0 && merged.size() % (size_t)ck_every == 0 && merged.size() < ntasks) write_checkpoint();
        }
    }
    void write_checkpoint() {
        double t0 = now_s();
        std::string blob;
        global.serialize(blob);
        Writer w;
        w.put((u32)0x4C47434B).put(size).put(task_bytes).put(ntasks).put((u32)merged.size());
        for (int id : merged) w.put((u32)id);
        w.put((u64)blob.size());
        std::string tmp = ck_path + ".tmp";
        FILE* f = fopen(tmp.c_str(), "wb");
        if (!f) { CLOG("cannot write checkpoint"); return; }
        fwrite(w.s.data(), 1, w.s.size(), f);
        fwrite(blob.data(), 1, blob.size(), f);
        fflush(f);
        fclose(f);
#ifdef _WIN32
        MoveFileExA(tmp.c_str(), ck_path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
#else
        std::rename(tmp.c_str(), ck_path.c_str());
#endif
        ck_time += now_s() - t0;
        ck_count++;
        CLOG("checkpoint %d written: %zu/%u tasks merged, %.1f MB, %.3f s", ck_count, merged.size(), ntasks,
             (w.s.size() + blob.size()) / 1e6, now_s() - t0);
    }
};

static bool load_checkpoint(const std::string& path, Merger& m, std::vector<Task>& tasks) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    std::string all;
    char buf[1 << 16];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) all.append(buf, n);
    fclose(f);
    PReader r(all);
    if (r.get<u32>() != 0x4C47434B) throw std::runtime_error("bad checkpoint");
    u64 size = r.get<u64>(), tb = r.get<u64>();
    u32 nt = r.get<u32>(), nm = r.get<u32>();
    if (size != m.size || tb != m.task_bytes || nt != m.ntasks) throw std::runtime_error("checkpoint does not match this job");
    for (u32 i = 0; i < nm; i++) { u32 id = r.get<u32>(); tasks[id].done = true; m.merged.push_back((int)id); }
    u64 bl = r.get<u64>();
    m.global.merge_blob(all.data() + r.p, (size_t)bl);
    return true;
}

int main(int argc, char** argv) {
    Args a(argc, argv);
    std::string data = a.get("--data", "auth.log"), outp = a.get("--out", "report_dist.txt");
    std::string bind = a.get("--bind", "0.0.0.0");
    int port = (int)a.num("--port", 5555);
    int expect = (int)a.num("--expect", 3);
    u64 task_bytes = (u64)a.num("--task-mb", 64) << 20;
    int inflight = (int)a.num("--inflight", 2);
    double hb_timeout = a.dbl("--hb-timeout", 3.0);
    bool ship = a.has("--ship"), speculate = a.has("--speculate");
    double spec_factor = a.dbl("--spec-factor", 2.5);
    // Emulated network: cap the coordinator's ingress bandwidth (MB/s) to model
    // a shared 1 GbE link when all processes run on one host.  0 = unlimited.
    double ingress_mbps = a.dbl("--ingress-mbps", 0);
    double link_free_at = 0, egress_free_at = 0;  // full duplex: separate in/out timelines
    u64 size = file_size(data);

    std::vector<Task> tasks;
    for (u64 b = 0; b < size; b += task_bytes) { Task t; t.b = b; t.e = std::min(size, b + task_bytes); tasks.push_back(t); }
    Merger m;
    m.size = size; m.task_bytes = task_bytes; m.ntasks = (u32)tasks.size();
    m.ck_path = a.get("--checkpoint", ""); m.ck_every = (int)a.num("--checkpoint-every", 0);
    size_t done_count = 0;
    double t_resume = 0;
    if (a.has("--resume") && !m.ck_path.empty()) {
        double r0 = now_s();
        if (load_checkpoint(m.ck_path, m, tasks)) {
            done_count = m.merged.size();
            t_resume = now_s() - r0;
            CLOG("resumed from checkpoint: %zu/%zu tasks already merged (load %.3f s)", done_count, tasks.size(), t_resume);
        }
    }
    CLOG("input %s: %.1f MB, %zu tasks of %llu MB, mode=%s, inflight=%d, hb-timeout=%.1fs%s", data.c_str(), size / 1e6,
         tasks.size(), (unsigned long long)(task_bytes >> 20), ship ? "ship" : "replicated", inflight, hb_timeout,
         speculate ? ", speculation on" : "");

    sock_t ls = tcp_listen(bind, port);
    if (ls == LG_BADSOCK) { CLOG("cannot listen on %s:%d", bind.c_str(), port); return 1; }
    std::vector<WorkerC> W;
    std::vector<FailEvent> fails;
    std::unique_ptr<FileSource> shipsrc;
    if (ship) shipsrc.reset(new FileSource(data));
    double t_send = 0, t_recv = 0;
    u64 dup_results = 0, spec_launched = 0, reassigned = 0;
    std::vector<double> durations;
    bool started = false;
    double t_start = 0;
    m.start();

    auto alive_count = [&] { int c = 0; for (auto& w : W) c += w.alive; return c; };
    auto mark_dead = [&](WorkerC& w, const char* reason) {
        if (!w.alive) return;
        w.alive = false;
        LG_CLOSESOCK(w.s);
        FailEvent fe{now_s() - t_start, w.id, w.name, reason, 0, -1, {}};
        for (int id : w.inflight) {
            Task& t = tasks[(size_t)id];
            t.runners.erase(std::remove(t.runners.begin(), t.runners.end(), w.id), t.runners.end());
            if (!t.done && t.runners.empty()) { fe.requeued++; fe.tasks.push_back(id); reassigned++; }
        }
        w.inflight.clear();
        CLOG("FAILURE DETECTED: worker %d (%s) %s; %d in-flight task(s) re-queued; %d worker(s) alive", w.id, w.name.c_str(),
             reason, fe.requeued, alive_count());
        fails.push_back(fe);
    };
    auto send_task = [&](WorkerC& w, int id) {
        Task& t = tasks[(size_t)id];
        Writer p;
        p.put((u32)id).put(t.b).put(t.e).put(size).put((u8)(ship ? 1 : 0));
        if (ship) {
            u64 rs = t.b ? t.b - 1 : 0, re = std::min<u64>(size, t.e + MAX_LINE);
            p.put(rs);
            std::vector<char> buf;
            shipsrc->read(rs, (size_t)(re - rs), buf);
            p.s.append(buf.data(), buf.size());
        } else {
            p.put((u64)0);
        }
        double s0 = now_s();
        bool ok = send_msg(w.s, M_TASK, p.s);
        if (ingress_mbps > 0) {  // same emulated link, outbound direction
            double start = std::max(s0, egress_free_at);
            egress_free_at = start + (double)(p.s.size() + sizeof(MsgHdr)) / (ingress_mbps * 1e6);
            double wait = egress_free_at - now_s();
            if (wait > 0) std::this_thread::sleep_for(std::chrono::microseconds((long long)(wait * 1e6)));
        }
        t_send += now_s() - s0;
        if (!ok) { mark_dead(w, "send failed"); return; }
        w.bytes_out += p.s.size() + sizeof(MsgHdr);
        if (t.runners.empty()) t.t_start = now_s();
        t.runners.push_back(w.id);
        t.attempts++;
        w.inflight.push_back(id);
    };

    size_t next_pending_hint = 0;
    bool waiting_logged = false;
    while (done_count < tasks.size()) {
        fd_set rd;
        FD_ZERO(&rd);
        FD_SET(ls, &rd);
        sock_t maxfd = ls;
        for (auto& w : W) if (w.alive) { FD_SET(w.s, &rd); if (w.s > maxfd) maxfd = w.s; }
        timeval tv{0, 50000};
        int r = select((int)maxfd + 1, &rd, nullptr, nullptr, &tv);
        double now = now_s();
        if (r > 0 && FD_ISSET(ls, &rd)) {
            sock_t cs = accept(ls, nullptr, nullptr);
            if (cs != LG_BADSOCK) {
                set_nodelay(cs);
                set_recv_timeout(cs, 15000);
                u32 type; std::string pl;
                if (recv_msg(cs, type, pl) && type == M_HELLO) {
                    PReader pr(pl);
                    WorkerC w;
                    w.id = (int)W.size(); w.s = cs; w.name = pr.str(); w.threads = (int)pr.get<u32>(); w.local_size = pr.get<u64>();
                    w.last_seen = w.joined = now;
                    if (!ship && w.local_size != size) {
                        CLOG("rejecting %s: local replica is %llu bytes, expected %llu", w.name.c_str(), (unsigned long long)w.local_size, (unsigned long long)size);
                        LG_CLOSESOCK(cs);
                    } else {
                        W.push_back(w);
                        CLOG("worker %d (%s, %d threads) joined%s", w.id, w.name.c_str(), w.threads, started ? " during the run" : "");
                        waiting_logged = false;
                    }
                } else LG_CLOSESOCK(cs);
            }
        }
        if (r > 0) {
            for (auto& w : W) {
                if (!w.alive || !FD_ISSET(w.s, &rd)) continue;
                u32 type; std::string pl;
                double r0 = now_s();
                if (!recv_msg(w.s, type, pl)) { mark_dead(w, "connection lost"); continue; }
                if (ingress_mbps > 0) {  // the bytes occupy the link for len/bandwidth seconds
                    double start = std::max(r0, link_free_at);
                    link_free_at = start + (double)(pl.size() + sizeof(MsgHdr)) / (ingress_mbps * 1e6);
                    double wait = link_free_at - now_s();
                    if (wait > 0) std::this_thread::sleep_for(std::chrono::microseconds((long long)(wait * 1e6)));
                }
                double r1 = now_s();
                w.last_seen = r1;
                w.bytes_in += pl.size() + sizeof(MsgHdr);
                if (type != M_RESULT) continue;
                t_recv += r1 - r0;
                PReader pr(pl);
                int id = (int)pr.get<u32>();
                double comp = pr.get<double>();
                w.send = pr.get<double>(); w.wait = pr.get<double>(); w.compute = pr.get<double>();
                u64 lines = pr.get<u64>();
                w.inflight.erase(std::remove(w.inflight.begin(), w.inflight.end(), id), w.inflight.end());
                Task& t = tasks[(size_t)id];
                t.runners.erase(std::remove(t.runners.begin(), t.runners.end(), w.id), t.runners.end());
                if (t.done) { dup_results++; continue; }
                t.done = true;
                t.dur = r1 - t.t_start;
                durations.push_back(t.dur);
                w.tasks_done++; w.lines += lines; w.task_compute += comp;
                done_count++;
                for (auto& fe : fails)
                    if (fe.t_recovered < 0 && std::find(fe.tasks.begin(), fe.tasks.end(), id) != fe.tasks.end()) {
                        bool all = true;
                        for (int x : fe.tasks) all = all && tasks[(size_t)x].done;
                        if (all) { fe.t_recovered = r1 - t_start; CLOG("recovery complete for failure of %s (%.3f s after detection)", fe.name.c_str(), fe.t_recovered - fe.t); }
                    }
                m.push(id, pl.substr(pr.p));
            }
        }
        now = now_s();
        for (auto& w : W) if (w.alive && now - w.last_seen > hb_timeout) mark_dead(w, "heartbeat timeout");
        if (!started) {
            if (alive_count() < expect) continue;
            started = true;
            t_start = now_s();
            CLOG("%d worker(s) connected - job started", alive_count());
        }
        // ---- scheduling: fill every alive worker up to `inflight` tasks
        for (auto& w : W) {
            while (w.alive && (int)w.inflight.size() < inflight) {
                int pick = -1;
                for (size_t i = next_pending_hint; i < tasks.size(); i++)
                    if (!tasks[i].done && tasks[i].runners.empty()) { pick = (int)i; break; }
                if (pick < 0)
                    for (size_t i = 0; i < next_pending_hint && i < tasks.size(); i++)
                        if (!tasks[i].done && tasks[i].runners.empty()) { pick = (int)i; break; }
                if (pick >= 0) { next_pending_hint = (size_t)pick + 1; send_task(w, pick); continue; }
                if (speculate && durations.size() >= 3 && w.inflight.empty()) {  // backup task for a straggler
                    std::vector<double> d = durations;
                    std::nth_element(d.begin(), d.begin() + d.size() / 2, d.end());
                    double med = d[d.size() / 2];
                    int best = -1; double age = 0;
                    for (size_t i = 0; i < tasks.size(); i++) {
                        Task& t = tasks[i];
                        if (t.done || t.runners.size() != 1 || t.runners[0] == w.id) continue;
                        double el = now - t.t_start;
                        if (el > spec_factor * med && el > age) { age = el; best = (int)i; }
                    }
                    if (best >= 0) {
                        spec_launched++;
                        CLOG("speculative backup of task %d on %s (running %.2f s, median %.2f s)", best, w.name.c_str(), age, med);
                        send_task(w, best);
                    }
                }
                break;
            }
        }
        if (alive_count() == 0 && !waiting_logged) { CLOG("no live workers - waiting for a worker to (re)join"); waiting_logged = true; }
    }
    double t_dist = now_s() - t_start;
    m.finish();
    double t_after_merge = now_s() - t_start;
    for (auto& w : W) if (w.alive) { send_msg(w.s, M_SHUTDOWN, std::string()); LG_CLOSESOCK(w.s); }
    LG_CLOSESOCK(ls);
    double f0 = now_s();
    FinalTimes ft;
    std::string rep = build_report(m.global, &ft);
    write_file(outp, rep);
    double t_final = now_s() - f0;
    double t_total = now_s() - t_start;
    CLOG("done: %zu tasks, %llu lines, total %.3f s (distributed phase %.3f s, merge-tail %.3f s, finalize %.3f s)",
         tasks.size(), (unsigned long long)m.global.lines, t_total, t_dist, t_after_merge - t_dist, t_final);

    // ---------------------------------------------------------- JSON stats
    std::string js;
    char b[2048];
    double sum_comp = 0; u64 bin = 0, bout = 0;
    for (auto& w : W) { sum_comp += w.task_compute; bin += w.bytes_in; bout += w.bytes_out; }
    snprintf(b, sizeof b,
             "{\"prog\":\"dist\",\"workers\":%zu,\"expect\":%d,\"mode\":\"%s\",\"tasks\":%zu,\"task_mb\":%llu,\"inflight\":%d,"
             "\"lines\":%llu,\"t_total\":%.4f,\"t_dist\":%.4f,\"t_merge_tail\":%.4f,\"t_merge_busy\":%.4f,\"t_finalize\":%.4f,"
             "\"t_sort\":%.4f,\"t_coord_send\":%.4f,\"t_coord_recv\":%.4f,\"sum_task_compute\":%.4f,\"bytes_to_workers\":%llu,"
             "\"bytes_from_workers\":%llu,\"failures\":%zu,\"reassigned\":%llu,\"dup_results\":%llu,\"spec_launched\":%llu,"
             "\"checkpoints\":%d,\"t_checkpoint\":%.4f,\"t_resume\":%.4f,\"ingress_mbps\":%.1f,",
             W.size(), expect, ship ? "ship" : "replicated", tasks.size(), (unsigned long long)(task_bytes >> 20), inflight,
             (unsigned long long)m.global.lines, t_total, t_dist, t_after_merge - t_dist, m.busy, t_final, ft.sort, t_send,
             t_recv, sum_comp, (unsigned long long)bout, (unsigned long long)bin, fails.size(), (unsigned long long)reassigned,
             (unsigned long long)dup_results, (unsigned long long)spec_launched, m.ck_count, m.ck_time, t_resume, ingress_mbps);
    js = b;
    js += "\"per_worker\":[";
    for (size_t i = 0; i < W.size(); i++) {
        auto& w = W[i];
        snprintf(b, sizeof b,
                 "%s{\"id\":%d,\"name\":\"%s\",\"threads\":%d,\"alive\":%s,\"tasks\":%llu,\"lines\":%llu,\"compute\":%.4f,"
                 "\"send\":%.4f,\"idle\":%.4f,\"bytes_in\":%llu,\"bytes_out\":%llu}",
                 i ? "," : "", w.id, w.name.c_str(), w.threads, w.alive ? "true" : "false", (unsigned long long)w.tasks_done,
                 (unsigned long long)w.lines, w.task_compute, w.send, w.wait, (unsigned long long)w.bytes_in,
                 (unsigned long long)w.bytes_out);
        js += b;
    }
    js += "],\"failure_events\":[";
    for (size_t i = 0; i < fails.size(); i++) {
        auto& f = fails[i];
        snprintf(b, sizeof b, "%s{\"t_detect\":%.4f,\"worker\":\"%s\",\"reason\":\"%s\",\"requeued\":%d,\"t_recovered\":%.4f}",
                 i ? "," : "", f.t, f.name.c_str(), f.reason.c_str(), f.requeued, f.t_recovered);
        js += b;
    }
    js += "]}";
    printf("%s\n", js.c_str());
    std::string jp = a.get("--json", "");
    if (!jp.empty()) write_file(jp, js + "\n");
    return 0;
}
