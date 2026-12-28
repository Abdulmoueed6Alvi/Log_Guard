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
// * Suspicion: a worker silent for --suspect-after seconds (default 1 s, i.e.
//   4 missed heartbeats) is SUSPECTED: it gets no new work and its in-flight
//   tasks are re-executed elsewhere at once, before it is declared dead at
//   --hb-timeout.  A false suspicion only costs a duplicate (discarded) result.
// * Optional speculative execution of stragglers and coordinator
//   checkpoint/restart (--checkpoint FILE --checkpoint-every K --resume):
//   write-ahead log of accepted results (default) or whole-aggregate snapshots
//   (--checkpoint-mode snapshot, the earlier method).
// * --merge-threads M threads fold the sharded results into the global
//   aggregate while the network loop keeps serving workers (pipelining).
//
// Usage: lg_coord --data auth.log --port 5555 --expect 3 --out report.txt
//        [--bind 0.0.0.0] [--task-mb 64] [--inflight 2] [--hb-timeout 3]
//        [--ship] [--speculate] [--checkpoint ck.bin --checkpoint-every 8 [--resume]]
//        [--json stats.json] [--ingress-mbps 117] [--merge-threads 4] [--suspect-after 1]
//        [--checkpoint-mode wal|snapshot]
//        [--http 8080 [--http-bind 0.0.0.0] [--http-linger 60]]   live dashboard
// High availability (one standby coordinator on another PC):
//   primary: lg_coord ... --ha
//   standby: lg_coord ... --port 5556 --standby-of 192.168.1.10:5555 [--failover-after 1.5]
//   workers: --coord 192.168.1.10:5555,192.168.1.11:5556
//   The primary streams every accepted result to the standby, which merges it
//   at once (hot standby).  When the primary is silent the standby takes over
//   only after a MAJORITY of the workers has come to it: a worker follows one
//   coordinator at a time, so two coordinators can never both have a majority.
#include <atomic>
#include <condition_variable>
#include <memory>
#include <deque>
#include <map>
#include <mutex>
#include <thread>
#include <random>
#include "http.hpp"
#ifdef _WIN32
#include <io.h>
#include <timeapi.h>
#endif

using namespace lg;

static double g_t0 = now_s();

// Link emulation needs waits of a few milliseconds.  sleep_for() on Windows
// rounds up to the 15.6 ms timer tick, which would slow the emulated link to
// about half its nominal speed; so sleep with 1 ms resolution to ~1.5 ms
// before the deadline and spin (yield) for the rest.
static void wait_until(double deadline) {
    for (;;) {
        double left = deadline - now_s();
        if (left <= 0) return;
        if (left > 0.0015) std::this_thread::sleep_for(std::chrono::microseconds((long long)((left - 0.0015) * 1e6)));
        else std::this_thread::yield();
    }
}
#define CLOG(...) do { fprintf(stderr, "[coord %8.3f] ", now_s() - g_t0); fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); fflush(stderr); } while (0)

struct Task {
    u64 b = 0, e = 0;
    bool done = false;
    int attempts = 0, owner = 0;
    std::vector<int> runners;
    double t_start = 0, dur = 0;
};
struct WorkerC {
    int id = 0; sock_t s = LG_BADSOCK; std::string name, ip; int threads = 0; u64 local_size = 0;
    bool alive = true, suspected = false; double last_seen = 0, joined = 0, t_suspect = -1;
    std::vector<int> inflight;
    u64 tasks_done = 0, bytes_in = 0, bytes_out = 0, lines = 0;
    double compute = 0, send = 0, wait = 0, task_compute = 0;
    MsgHdr rh{}; std::string rx; size_t rgot = 0;  // message that is still arriving
};
struct FailEvent { double t; int worker; std::string name, reason; int requeued; double t_recovered = -1; std::vector<int> tasks; double t_suspect = -1; };

// ------------------------------------------------------- merge + checkpoint
// Accepted results are appended to `log` (in arrival order).  M merge threads
// walk the log; thread j merges shard sections j, j+M, ... of every result
// into the global ShardedAgg, so the threads never touch the same shard and
// need no locks on the aggregate.  A result counts as merged when all M
// threads have processed it.  In WAL mode one more thread appends every
// accepted result to a write-ahead log (checkpoint by logging, not by
// snapshotting the whole aggregate).
struct Item {
    int id = 0;
    u64 lines = 0;
    bool replayed = false;  // came from the WAL on --resume: do not log again
    std::string blob, conv;
    ShardedAgg::Sections secs;
    std::once_flag once;
    std::atomic<int> mleft{0}, refs{0};
};

static u64 checksum64(const char* p, size_t n) {
    u64 h = 0x6A09E667F3BCC909ULL ^ (u64)n;
    size_t i = 0;
    for (; i + 8 <= n; i += 8) { u64 w; memcpy(&w, p + i, 8); h = (h ^ w) * 0x9E3779B97F4A7C15ULL; h ^= h >> 29; }
    for (; i < n; i++) h = (h ^ (u8)p[i]) * 0x100000001B3ULL;
    return mix64(h);
}
static void sync_file(FILE* f) {
    fflush(f);
#ifdef _WIN32
    _commit(_fileno(f));
#else
    fsync(fileno(f));
#endif
}
static void truncate_file(FILE* f, u64 len) {
#ifdef _WIN32
    _chsize_s(_fileno(f), (long long)len);
#else
    if (ftruncate(fileno(f), (off_t)len) != 0) perror("ftruncate");
#endif
}
constexpr u32 WAL_HEAD = 0x48574C47, WAL_REC = 0x5257474C, SNAP_MAGIC = 0x4C47434B;

struct Merger {
    std::mutex mu;
    std::condition_variable cv;
    std::vector<std::shared_ptr<Item>> log;
    bool closing = false, retain = false;  // retain: keep blobs for a standby that joins later
    ShardedAgg global;
    int M = 4;
    std::vector<std::thread> th;
    std::vector<double> busy;
    std::vector<int> merged;
    std::string ck_path, ck_mode = "wal";
    int ck_every = 0;
    u64 size = 0, task_bytes = 0; u32 ntasks = 0;
    double ck_time = 0; int ck_count = 0; u64 wal_bytes = 0; int wal_syncs = 0;
    FILE* wal = nullptr;
    std::thread walth;

    void start() {
        busy.assign((size_t)M, 0.0);
        for (int j = 0; j < M; j++) th.emplace_back([this, j] { run(j); });
        if (wal) walth = std::thread([this] { wal_run(); });
    }
    void push(int id, std::string&& blob, bool replayed = false, u64 lines = 0) {
        auto it = std::make_shared<Item>();
        it->id = id; it->lines = lines; it->replayed = replayed; it->blob = std::move(blob);
        it->mleft = M; it->refs = M + (wal ? 1 : 0) + (retain ? 1 : 0);
        std::lock_guard<std::mutex> g(mu);
        log.push_back(std::move(it));
        cv.notify_all();
    }
    void finish() {
        { std::lock_guard<std::mutex> g(mu); closing = true; cv.notify_all(); }
        for (auto& t : th) t.join();
        if (walth.joinable()) walth.join();
    }
    std::shared_ptr<Item> next(size_t& cur) {
        std::unique_lock<std::mutex> g(mu);
        cv.wait(g, [&] { return closing || cur < log.size(); });
        if (cur >= log.size()) return nullptr;
        return log[cur++];
    }
    static void release(Item& it) {
        if (--it.refs == 0) { std::string().swap(it.blob); std::string().swap(it.conv); }
    }
    void run(int j) {
        size_t cur = 0;
        while (auto it = next(cur)) {
            double t0 = now_s();
            std::call_once(it->once, [&] {
                if (!ShardedAgg::split_sections(it->blob.data(), it->blob.size(), it->secs)) {  // raw / compact result
                    ShardedAgg::to_sharded(it->blob.data(), it->blob.size(), it->conv);
                    ShardedAgg::split_sections(it->conv.data(), it->conv.size(), it->secs);
                }
            });
            for (int s = j; s < SHARDS; s += M) global.merge_section(s, it->secs[(size_t)s].first, it->secs[(size_t)s].second);
            busy[(size_t)j] += now_s() - t0;
            if (--it->mleft == 0) {
                size_t nm;
                { std::lock_guard<std::mutex> g(mu); merged.push_back(it->id); nm = merged.size(); }
                if (ck_mode == "snapshot" && !ck_path.empty() && ck_every > 0 && nm % (size_t)ck_every == 0 && nm < ntasks)
                    write_snapshot();  // M == 1 in snapshot mode, so the aggregate is quiescent here
            }
            release(*it);
        }
    }
    // WAL record: magic, task id, length, result blob, checksum.  fflush after
    // every record (survives a coordinator process crash); fsync every
    // --checkpoint-every records (survives power loss).
    void wal_run() {
        size_t cur = 0;
        int since = 0;
        while (auto it = next(cur)) {
            if (!it->replayed) {
                double t0 = now_s();
                Writer h;
                h.put(WAL_REC).put((u32)it->id).put((u64)it->blob.size());
                u64 cs = checksum64(it->blob.data(), it->blob.size());
                fwrite(h.s.data(), 1, h.s.size(), wal);
                fwrite(it->blob.data(), 1, it->blob.size(), wal);
                fwrite(&cs, sizeof cs, 1, wal);
                fflush(wal);
                wal_bytes += h.s.size() + it->blob.size() + sizeof cs;
                ck_count++;
                if (ck_every > 0 && ++since >= ck_every) { sync_file(wal); wal_syncs++; since = 0; }
                ck_time += now_s() - t0;
            }
            release(*it);
        }
        double t0 = now_s();
        sync_file(wal);
        fclose(wal);
        wal = nullptr;
        ck_time += now_s() - t0;
    }
    // Old method (kept for comparison): serialise the whole aggregate.
    void write_snapshot() {
        double t0 = now_s();
        std::string blob;
        ShardEncoder enc;
        enc.encode(global.sh.data(), global.sh.size(), 1, blob);
        Writer w;
        w.put(SNAP_MAGIC).put(size).put(task_bytes).put(ntasks).put((u32)merged.size());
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
        CLOG("snapshot checkpoint %d written: %zu/%u tasks merged, %.1f MB, %.3f s", ck_count, merged.size(), ntasks,
             (w.s.size() + blob.size()) / 1e6, now_s() - t0);
    }
};

// ------------------------------------------------------- hot standby
// Primary side: one thread per standby walks the same result log as the merge
// threads and forwards every accepted result; idle periods carry heartbeats.
struct Replicator {
    sock_t s = LG_BADSOCK; std::string ip; int port = 0;
    std::thread th; std::atomic<bool> lost{false}, done{false};
    std::atomic<int> workers{0}; std::atomic<size_t> sent{0}; std::atomic<u64> bytes{0};
    void start(Merger& m, const std::string& meta) {
        th = std::thread([this, &m, meta] {
            size_t cur = 0;
            bool ok = send_msg(s, M_REPL_META, meta);
            while (ok) {
                std::shared_ptr<Item> it;
                {
                    std::unique_lock<std::mutex> g(m.mu);
                    m.cv.wait_for(g, std::chrono::milliseconds(200), [&] { return cur < m.log.size() || done; });
                    if (cur < m.log.size()) it = m.log[cur++];
                }
                if (it) {
                    Writer w;
                    w.put((u32)it->id).put(it->lines);
                    w.s += it->blob;
                    ok = send_msg(s, M_REPL_RESULT, w.s);
                    if (ok) { sent++; bytes += w.s.size(); }
                } else if (done) { send_msg(s, M_REPL_DONE, std::string()); break; }
                else { Writer w; w.put((u32)workers.load()); ok = send_msg(s, M_HEARTBEAT, w.s); }
            }
            if (!ok) lost = true;
            LG_CLOSESOCK(s);
        });
    }
    void finish(Merger& m) {
        { std::lock_guard<std::mutex> g(m.mu); done = true; m.cv.notify_all(); }
        if (th.joinable()) th.join();
    }
};

static std::string read_all(const std::string& path) {
    std::string all;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return all;
    char buf[1 << 16];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) all.append(buf, n);
    fclose(f);
    return all;
}

static bool load_snapshot(const std::string& path, Merger& m, std::vector<Task>& tasks) {
    std::string all = read_all(path);
    if (all.empty()) return false;
    PReader r(all);
    if (r.get<u32>() != SNAP_MAGIC) throw std::runtime_error("bad checkpoint");
    u64 size = r.get<u64>(), tb = r.get<u64>();
    u32 nt = r.get<u32>(), nm = r.get<u32>();
    if (size != m.size || tb != m.task_bytes || nt != m.ntasks) throw std::runtime_error("checkpoint does not match this job");
    for (u32 i = 0; i < nm; i++) { u32 id = r.get<u32>(); tasks[id].done = true; m.merged.push_back((int)id); }
    u64 bl = r.get<u64>();
    m.global.merge_blob(all.data() + r.p, (size_t)bl);
    return true;
}

// Opens the WAL for appending.  With resume: replays every complete record
// (torn or corrupt tail records are dropped and the file is cut there), marks
// those tasks done and queues their results for merging.  Returns #replayed.
static size_t open_wal(Merger& m, std::vector<Task>& tasks, bool resume) {
    std::vector<std::pair<int, std::string>> recs;
    u64 valid_end = 0;
    if (resume) {
        std::string all = read_all(m.ck_path);
        PReader r(all);
        try {
            if (all.size() >= 24 && r.get<u32>() == WAL_HEAD) {
                u64 size = r.get<u64>(), tb = r.get<u64>();
                u32 nt = r.get<u32>();
                if (size != m.size || tb != m.task_bytes || nt != m.ntasks) throw std::runtime_error("WAL does not match this job");
                valid_end = r.p;
                for (;;) {
                    if (all.size() - r.p < 16) break;
                    if (r.get<u32>() != WAL_REC) break;
                    u32 id = r.get<u32>();
                    u64 len = r.get<u64>();
                    if (all.size() - r.p < len + 8 || id >= nt) break;
                    const char* blob = all.data() + r.p;
                    u64 cs;
                    memcpy(&cs, blob + len, 8);
                    if (cs != checksum64(blob, (size_t)len)) break;
                    r.p += (size_t)len + 8;
                    valid_end = r.p;
                    if (!tasks[id].done) { tasks[id].done = true; recs.emplace_back((int)id, std::string(blob, (size_t)len)); }
                }
            }
        } catch (std::runtime_error& e) {
            if (std::string(e.what()).find("WAL does not match") != std::string::npos) throw;
        }
    }
    if (valid_end) {
        m.wal = fopen(m.ck_path.c_str(), "r+b");
        if (!m.wal) throw std::runtime_error("cannot reopen WAL");
        truncate_file(m.wal, valid_end);
        fseek(m.wal, 0, SEEK_END);
    } else {
        m.wal = fopen(m.ck_path.c_str(), "wb");
        if (!m.wal) throw std::runtime_error("cannot create WAL");
        Writer h;
        h.put(WAL_HEAD).put(m.size).put(m.task_bytes).put(m.ntasks);
        fwrite(h.s.data(), 1, h.s.size(), m.wal);
        fflush(m.wal);
    }
    for (auto& [id, blob] : recs) m.push(id, std::move(blob), true);
    return recs.size();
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
#ifdef _WIN32
    if (ingress_mbps > 0) timeBeginPeriod(1);  // 1 ms sleep resolution for wait_until()
#endif
    u64 size = file_size(data);

    std::vector<Task> tasks;
    for (u64 b = 0; b < size; b += task_bytes) { Task t; t.b = b; t.e = std::min(size, b + task_bytes); tasks.push_back(t); }
    double suspect_after = a.dbl("--suspect-after", 1.0);  // 0 = off
    Merger m;
    m.size = size; m.task_bytes = task_bytes; m.ntasks = (u32)tasks.size();
    m.ck_path = a.get("--checkpoint", ""); m.ck_every = (int)a.num("--checkpoint-every", 0);
    m.ck_mode = a.get("--checkpoint-mode", "wal");
    if (m.ck_mode != "wal" && m.ck_mode != "snapshot") { CLOG("unknown --checkpoint-mode"); return 1; }
    m.M = std::max(1, (int)a.num("--merge-threads", 4));
    if (!m.ck_path.empty() && m.ck_mode == "snapshot") m.M = 1;  // snapshot needs a quiescent aggregate
    size_t done_count = 0;
    double t_resume = 0;
    bool resume = a.has("--resume") && !m.ck_path.empty();
    try {
        double r0 = now_s();
        if (!m.ck_path.empty() && m.ck_mode == "wal") {
            size_t n = open_wal(m, tasks, resume);
            if (resume) CLOG("resumed from WAL: %zu/%zu task results replayed", n, tasks.size());
        } else if (resume && load_snapshot(m.ck_path, m, tasks)) {
            CLOG("resumed from snapshot: %zu/%zu tasks already merged", m.merged.size(), tasks.size());
        }
        for (auto& t : tasks) done_count += t.done;
        t_resume = now_s() - r0;
    } catch (std::exception& e) { CLOG("checkpoint error: %s", e.what()); return 1; }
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
    u64 dup_results = 0, spec_launched = 0, reassigned = 0, suspects = 0, orphan_reissued = 0;
    double t_first_suspect = -1;
    std::vector<double> durations;
    bool started = false;
    double t_start = 0;
    m.start();

    std::string allow = a.get("--allow", ""); const std::string crash_worker = a.get("--crash-worker", "");
    const size_t crash_after = (size_t)a.num("--crash-after-results", 10);
    const long long die_after = a.num("--die-after-results", -1);
    bool crash_sent = false;
    // ---- high availability + dashboard state
    const std::string standby_of = a.get("--standby-of", "");
    const bool ha = a.has("--ha") || !standby_of.empty();
    double failover_after = a.dbl("--failover-after", 1.5);
    bool is_standby = !standby_of.empty(), primary_lost = false, was_standby = is_standby;
    u32 epoch = 1; u64 job = 0; int known_workers = expect, quorum = 0;
    double t_primary_lost = 0, t_takeover = -1; size_t replicated = 0; u64 repl_lines = 0;
    { std::random_device rd; job = ((u64)rd() << 32) ^ rd() ^ (u64)(now_s() * 1e6); }
    std::vector<std::unique_ptr<Replicator>> reps;
    double t_probe = 0, t_coord_hb = 0;
    Dashboard dash;
    int http = (int)a.num("--http", 0);
    if (http && dash.start(a.get("--http-bind", "127.0.0.1"), http)) CLOG("dashboard: http://localhost:%d/", http);
    else if (http) CLOG("dashboard: cannot listen on port %d", http);
    auto rel = [&] { return started ? now_s() - t_start : 0.0; };
    std::string phase = "waiting";
    double t_end = -1; std::string report_hash;
    Trace trace; trace.on = dash.on();
    double s_dist = NOT_YET, s_merge = NOT_YET, s_done = NOT_YET, t_first = NOT_YET;   // ends of the steps
    auto snapshot = [&] {
        std::string o = "{\"title\":" + jstr("Failed-login analysis of " + data) + ",\"job\":\"" + std::to_string(job) + "\",\"phase\":\"" + phase + "\",\"unit\":\"tasks\"";
        if (ha) o += std::string(",\"role\":\"") + (is_standby ? "standby" : was_standby ? "new primary" : "primary") + "\",\"epoch\":" + jint(epoch);
        u64 ln = repl_lines;
        for (auto& w : W) ln += w.lines;
        if (!report_hash.empty()) o += ",\"report_hash\":\"" + report_hash + "\",\"t_takeover\":" + jnum(t_takeover) + ",\"replicated\":" + jint(replicated);
        o += ",\"elapsed\":" + jnum(t_end >= 0 ? t_end : rel()) + ",\"done\":" + jint(done_count) + ",\"total\":" + jint(tasks.size()) + ",\"lines\":" + jint(ln);
        std::string st, ow;
        for (auto& t : tasks) {
            st += t.done ? 'd' : t.runners.empty() ? '.' : 'r';
            ow += (ow.empty() ? "" : ",") + std::to_string(t.done ? std::max(0, t.owner) : t.runners.empty() ? 0 : t.runners.back());
        }
        o += ",\"tstate\":\"" + st + "\",\"towner\":[" + ow + "],\"nodes\":[";
        for (size_t i = 0; i < W.size(); i++) {
            auto& w = W[i];
            o += std::string(i ? "," : "") + "{\"name\":" + jstr(w.name) + ",\"state\":\"" + (!w.alive ? "dead" : w.suspected ? "suspected" : t_end >= 0 ? "finished" : "alive") +
                 "\",\"threads\":" + jint((u64)w.threads) + ",\"done\":" + jint(w.tasks_done) + ",\"busy\":" + jint(w.inflight.size()) + ",\"lines\":" + jint(w.lines) +
                 ",\"info\":" + jstr("received " + std::to_string(w.bytes_in / 1000000) + " MB") + ",\"in\":" + jint(w.bytes_in) + ",\"out\":" + jint(w.bytes_out) + ",\"heard\":" + jnum(w.alive ? now_s() - w.last_seen : -1) + "}";
        }
        o += "],\"input\":{\"bytes\":" + jint(size) + ",\"task_bytes\":" + jint(task_bytes) + ",\"files\":[" + jstr(data) + "]}";
        size_t merged; { std::lock_guard<std::mutex> g(m.mu); merged = m.merged.size(); }
        int al = 0, th = 0; u64 in = 0; for (auto& w : W) { in += w.bytes_in; al++; th += w.threads; }
        size_t sent = 0; u64 rb = 0; for (auto& rp : reps) { sent += rp->sent; rb += rp->bytes; }
        if (ha && !was_standby) o += ",\"replica\":{\"on\":" + std::string(reps.empty() ? "false" : "true") + ",\"sent\":" + jint(sent) + ",\"bytes\":" + jint(rb) + "}";
        o += ",\"merged\":" + jint(merged) + ",\"steps\":[";
        if (was_standby) o += step_json("Standby takes over", started ? -t_takeover : NOT_YET, started ? 0 : NOT_YET, started ? "new primary, epoch " + std::to_string(epoch) + ", " + std::to_string(replicated) + " results were already copied" : "following the primary, " + std::to_string(replicated) + " results copied") + ",";
        o += step_json("Nodes join", (was_standby ? t_primary_lost : g_t0) - (started ? t_start : now_s()), started ? 0 : NOT_YET, std::to_string(al) + " of " + std::to_string(expect) + " nodes, " + std::to_string(th) + " threads") + ",";
        o += step_json("Read and count", started ? 0 : NOT_YET, s_dist, std::to_string(done_count) + " of " + std::to_string(tasks.size()) + " tasks") + ",";
        o += step_json("Merge partial results", t_first, s_merge, std::to_string(merged) + " of " + std::to_string(tasks.size()) + " merged by " + std::to_string(m.M) + " threads, " + std::to_string(in / 1000000) + " MB received") + ",";
        o += step_json("Rules and report", s_merge, s_done, report_hash.empty() ? "brute force and password spraying" : "fingerprint " + report_hash) + "]" + trace.json();
        return o + "," + dash.tail() + "}";
    };
    m.retain = ha;
    auto promote_ready = [&] { int c = 0; for (auto& w : W) c += w.alive; return c >= quorum; };

    // Standby side: follow the primary until it finishes or falls silent.
    if (is_standby) {
        auto ad = parse_addrs(standby_of);
        if (ad.empty()) { CLOG("--standby-of needs host:port"); return 1; }
        sock_t ps = LG_BADSOCK;
        for (double t = now_s(); ps == LG_BADSOCK && now_s() - t < 60;) {
            ps = tcp_connect(ad[0].first, ad[0].second);
            if (ps == LG_BADSOCK) std::this_thread::sleep_for(std::chrono::milliseconds(300));
        }
        if (ps == LG_BADSOCK) { CLOG("no primary at %s", standby_of.c_str()); return 1; }
        Writer h; h.put((u32)port);
        send_msg(ps, M_REPL_HELLO, h.s);
        set_recv_timeout(ps, (int)(failover_after * 1000));
        phase = "standby";
        CLOG("standby: following primary %s (failover after %.1f s of silence)", standby_of.c_str(), failover_after);
        std::mutex wm; bool stop = false, finished = false;
        std::thread refuse([&] {  // workers that ask too early are sent back to the primary
            while (!stop) {
                fd_set rd; FD_ZERO(&rd); FD_SET(ls, &rd);
                timeval tv{0, 20000};
                if (select((int)ls + 1, &rd, nullptr, nullptr, &tv) <= 0) continue;
                std::lock_guard<std::mutex> g(wm);
                if (stop) break;  // leave the connection for the main loop
                sock_t c = accept(ls, nullptr, nullptr);
                if (c == LG_BADSOCK) continue;
                set_recv_timeout(c, 1000);
                u32 ty; std::string pl;
                if (recv_msg(c, ty, pl)) send_msg(c, M_NOTLEADER, std::string());
                LG_CLOSESOCK(c);
            }
        });
        bool meta = false, bad = false;
        for (;;) {
            u32 ty; std::string pl;
            if (!recv_msg(ps, ty, pl)) break;
            PReader r(pl);
            if (ty == M_REPL_META) {
                u64 sz = r.get<u64>(), tb = r.get<u64>(); u32 nt = r.get<u32>(); job = r.get<u64>(); epoch = r.get<u32>(); known_workers = (int)r.get<u32>();
                if (allow.empty() && r.p < pl.size()) allow = r.str();  // the standby keeps to the primary's list of nodes
                if (sz != size || tb != task_bytes || nt != tasks.size()) { CLOG("standby: my --data or --task-mb differs from the primary's"); bad = true; break; }
                meta = true;
            } else if (ty == M_HEARTBEAT) { u32 n = r.get<u32>(); if (n) known_workers = (int)n; }
            else if (ty == M_REPL_RESULT) {
                u32 id = r.get<u32>(); u64 ln = r.get<u64>();
                if (id < tasks.size() && !tasks[id].done) {
                    tasks[id].done = true; tasks[id].owner = -1; done_count++; replicated++; repl_lines += ln;
                    m.push((int)id, pl.substr(r.p), false, ln);
                }
            } else if (ty == M_REPL_DONE) { finished = true; break; }
            if (dash.due()) dash.publish(snapshot());
        }
        { std::lock_guard<std::mutex> g(wm); stop = true; }
        refuse.join();
        LG_CLOSESOCK(ps);
        if (bad || !meta || finished) {
            CLOG(finished ? "standby: primary finished the job, nothing to do" : "standby: no usable primary");
            m.finish(); LG_CLOSESOCK(ls);
            return finished ? 0 : 1;
        }
        primary_lost = true; t_primary_lost = now_s(); epoch++;
        quorum = known_workers / 2 + 1;
        CLOG("standby: PRIMARY LOST with %zu/%zu results replicated; waiting for a majority (%d of %d workers)", replicated, tasks.size(), quorum, known_workers);
        dash.event(0, "bad", "Primary coordinator lost, " + std::to_string(replicated) + " results already replicated");
        phase = "election";
    }

    auto alive_count = [&] { int c = 0; for (auto& w : W) c += w.alive; return c; };
    auto mark_dead = [&](WorkerC& w, const char* reason) {
        if (!w.alive) return;
        w.alive = false;
        LG_CLOSESOCK(w.s);
        trace.lose(w.id, rel());
        FailEvent fe{now_s() - t_start, w.id, w.name, reason, 0, -1, {}, w.suspected ? w.t_suspect : -1};
        for (int id : w.inflight) {
            Task& t = tasks[(size_t)id];
            t.runners.erase(std::remove(t.runners.begin(), t.runners.end(), w.id), t.runners.end());
            if (t.done) continue;
            fe.tasks.push_back(id);  // recovered when all of these are done
            if (t.runners.empty()) { fe.requeued++; reassigned++; }
        }
        if (fe.tasks.empty()) fe.t_recovered = fe.t;  // already re-executed after the suspicion
        w.inflight.clear();
        w.suspected = false;
        CLOG("FAILURE DETECTED: worker %d (%s) %s; %d in-flight task(s) re-queued; %d worker(s) alive", w.id, w.name.c_str(),
             reason, fe.requeued, alive_count());
        dash.event(rel(), "bad", w.name + " lost (" + reason + "), " + std::to_string(fe.requeued) + " tasks go to other nodes");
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
            wait_until(egress_free_at);
        }
        t_send += now_s() - s0;
        if (!ok) { mark_dead(w, "send failed"); return; }
        w.bytes_out += p.s.size() + sizeof(MsgHdr);
        if (t.runners.empty()) t.t_start = now_s();
        t.runners.push_back(w.id);
        t.attempts++;
        w.inflight.push_back(id);
        trace.open(id, w.id, rel());
    };

    size_t next_pending_hint = 0;
    bool waiting_logged = false;
    while (done_count < tasks.size() || (is_standby && !started)) {
        if (dash.due()) dash.publish(snapshot());
        if (ha) {
            for (auto& rp : reps) {
                rp->workers = alive_count();
                if (rp->lost && rp->port > 0 && alive_count() == 0 && now_s() - t_probe > 1) {  // am I the stale one?
                    t_probe = now_s();
                    sock_t p = tcp_connect(rp->ip, rp->port);
                    if (p == LG_BADSOCK) continue;
                    set_recv_timeout(p, 1000);
                    u32 ty; std::string pl;
                    send_msg(p, M_PROBE, std::string());
                    if (recv_msg(p, ty, pl) && ty == M_WELCOME) {
                        PReader r(pl);
                        if (r.get<u64>() == job && r.get<u32>() > epoch) { CLOG("STEPPING DOWN: the standby leads this job now"); lg::quit_now(5); }
                    }
                    LG_CLOSESOCK(p);
                }
            }
            if (now_s() - t_coord_hb > 0.25) {  // workers watch the coordinator as well
                t_coord_hb = now_s();
                for (auto& w : W) if (w.alive && !send_msg(w.s, M_HEARTBEAT, std::string())) mark_dead(w, "send failed");
            }
            if (primary_lost && !started && now_s() - t_primary_lost > a.dbl("--quorum-wait", 30)) {
                CLOG("standby: no majority of workers, not taking over"); lg::quit_now(6);
            }
        }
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
                const bool got = recv_msg(cs, type, pl);
                Writer wel; wel.put(job).put(epoch);
                if (got && type == M_REPL_HELLO && ha) {
                    PReader pr(pl);
                    std::unique_ptr<Replicator> rp(new Replicator);
                    rp->s = cs; rp->port = (int)pr.get<u32>(); rp->ip = peer_ip(cs); rp->workers = alive_count();
                    Writer meta;
                    meta.put(size).put(task_bytes).put((u32)tasks.size()).put(job).put(epoch).put((u32)expect).str(allow);
                    rp->start(m, meta.s);
                    CLOG("standby coordinator joined from %s:%d", rp->ip.c_str(), rp->port);
                    dash.event(rel(), "good", "Standby coordinator joined");
                    reps.push_back(std::move(rp));
                } else if (got && type == M_PROBE) {
                    if (started) send_msg(cs, M_WELCOME, wel.s);
                    LG_CLOSESOCK(cs);
                } else if (got && type == M_HELLO) {
                    PReader pr(pl);
                    WorkerC w;
                    w.id = (int)W.size(); w.s = cs; w.name = pr.str(); w.threads = (int)pr.get<u32>(); w.local_size = pr.get<u64>();
                    w.last_seen = w.joined = now;
                    w.ip = peer_ip(cs);
                    if (!name_allowed(allow, w.name)) { send_msg(cs, M_NOTLEADER, std::string()); LG_CLOSESOCK(cs); }
                    else if (!ship && w.local_size != size) {
                        CLOG("rejecting %s: local replica is %llu bytes, expected %llu", w.name.c_str(), (unsigned long long)w.local_size, (unsigned long long)size);
                        LG_CLOSESOCK(cs);
                    } else {
                        send_msg(cs, M_WELCOME, wel.s);
                        W.push_back(w);
                        dash.event(rel(), "good", w.name + " joined with " + std::to_string(w.threads) + " threads");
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
                const int got = recv_part(w.s, w.rh, w.rx, w.rgot);  // never waits: a slow link must not stop the others
                if (got < 0) { mark_dead(w, "connection lost"); continue; }
                if (got == 0) { w.last_seen = now_s(); t_recv += w.last_seen - r0; continue; }
                type = w.rh.type; pl.swap(w.rx); w.rx.clear(); w.rgot = 0;
                if (ingress_mbps > 0) {  // the bytes occupy the link for len/bandwidth seconds
                    double start = std::max(r0, link_free_at);
                    link_free_at = start + (double)(pl.size() + sizeof(MsgHdr)) / (ingress_mbps * 1e6);
                    wait_until(link_free_at);
                }
                double r1 = now_s();
                w.last_seen = r1;
                w.bytes_in += pl.size() + sizeof(MsgHdr);
                if (type == M_STALE) { CLOG("STEPPING DOWN: a worker reports a newer coordinator"); lg::quit_now(5); }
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
                if (dash.on()) { trace.close(id, w.id, r1 - t_start, comp, 0, t.done ? 'u' : 'd', lines); if (t_first <= NOT_YET) t_first = r1 - t_start; }
                if (t.done) { dup_results++; continue; }
                t.done = true; t.owner = w.id;
                t.dur = r1 - t.t_start;
                durations.push_back(t.dur);
                w.tasks_done++; w.lines += lines; w.task_compute += comp;
                done_count++;
                for (auto& fe : fails)
                    if (fe.t_recovered < 0 && std::find(fe.tasks.begin(), fe.tasks.end(), id) != fe.tasks.end()) {
                        bool all = true;
                        for (int x : fe.tasks) all = all && tasks[(size_t)x].done;
                        if (all) { fe.t_recovered = r1 - t_start; CLOG("recovery complete for failure of %s (%.3f s after detection)", fe.name.c_str(), fe.t_recovered - fe.t);
                            dash.event(rel(), "good", "All work of " + fe.name + " has been redone by other nodes"); }
                    }
                m.push(id, pl.substr(pr.p), false, lines);
            }
        }
        now = now_s();
        bool any_suspected = false;
        for (auto& w : W) {
            if (!w.alive) continue;
            double silent = now - w.last_seen;
            if (silent > hb_timeout) { mark_dead(w, "heartbeat timeout"); continue; }
            if (suspect_after > 0 && silent > suspect_after) {
                if (!w.suspected) {
                    w.suspected = true; w.t_suspect = started ? now - t_start : 0; suspects++;
                    if (t_first_suspect < 0) t_first_suspect = w.t_suspect;
                    dash.event(rel(), "bad", w.name + " is silent, its tasks are being re-executed");
                    CLOG("worker %d (%s) SUSPECTED: silent for %.2f s; its %zu in-flight task(s) will be re-executed", w.id,
                         w.name.c_str(), silent, w.inflight.size());
                }
            } else if (w.suspected) {
                w.suspected = false;
                CLOG("worker %d (%s) is responsive again", w.id, w.name.c_str());
            }
            any_suspected = any_suspected || w.suspected;
        }
        if (!started) {
            if (primary_lost) {
                if (!promote_ready()) continue;
                is_standby = false; t_takeover = now_s() - t_primary_lost;
                CLOG("TAKEOVER: now primary (epoch %u) %.3f s after the primary was lost, %zu tasks left", epoch, t_takeover, tasks.size() - done_count);
                dash.event(0, "good", "Standby took over as primary, " + std::to_string(tasks.size() - done_count) + " tasks left");
            } else if (alive_count() < expect || (a.has("--wait-standby") && reps.empty())) continue;
            started = true; phase = "running";
            t_start = now_s();
            CLOG("%d worker(s) connected - job started", alive_count());
        }
        if (die_after >= 0 && started && (long long)done_count >= die_after) { CLOG("FAULT INJECTION: coordinator crash after %zu results", done_count); lg::quit_now(3); }
        if (!crash_worker.empty() && !crash_sent && done_count >= crash_after)
            for (auto& w : W) if (w.alive && w.name == crash_worker) { crash_sent = true; CLOG("ordering %s to crash", w.name.c_str()); send_msg(w.s, M_CRASH, std::string()); }
        // ---- scheduling: fill every alive worker up to `inflight` tasks
        auto orphaned = [&](const Task& t) {  // every runner of the task is suspected
            if (t.done || t.runners.empty()) return false;
            for (int r : t.runners) if (!W[(size_t)r].suspected) return false;
            return true;
        };
        for (auto& w : W) {
            while (w.alive && !w.suspected && (int)w.inflight.size() < inflight) {
                int pick = -1;
                if (any_suspected)
                    for (size_t i = 0; i < tasks.size(); i++)
                        if (orphaned(tasks[i])) {
                            pick = (int)i; orphan_reissued++;
                            CLOG("re-executing task %d of a suspected worker on %s", pick, w.name.c_str());
                            send_task(w, pick);
                            break;
                        }
                if (pick >= 0) continue;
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
    phase = "merging"; s_dist = t_dist;
    if (dash.on()) dash.publish(snapshot());
    m.finish();
    double t_after_merge = now_s() - t_start; s_merge = t_after_merge;
    for (auto& w : W) if (w.alive) { send_msg(w.s, M_SHUTDOWN, std::string()); LG_CLOSESOCK(w.s); }
    double f0 = now_s();
    FinalTimes ft;
    std::string rep = build_report(m.global, &ft);
    write_file(outp, rep);
    { char hb[32]; snprintf(hb, sizeof hb, "%016llx", (unsigned long long)fnv1a(rep.data(), rep.size())); report_hash = hb; }
    for (auto& rp : reps) rp->finish(m);  // only now may the standby stand down
    LG_CLOSESOCK(ls);
    double t_final = now_s() - f0;
    double t_total = now_s() - t_start;
    CLOG("done: %zu tasks, %llu lines, total %.3f s (distributed phase %.3f s, merge-tail %.3f s, finalize %.3f s)",
         tasks.size(), (unsigned long long)m.global.lines(), t_total, t_dist, t_after_merge - t_dist, t_final);

    if (dash.on()) {
        t_end = t_total; phase = "done"; s_done = t_total;
        std::vector<std::string> fl;
        size_t p0 = rep.find("[FLAGGED]"), p1 = rep.find("[TOP_IPS");
        for (size_t i = rep.find('\n', p0) + 1; i < p1;) { size_t j = rep.find('\n', i); fl.push_back(rep.substr(i, j - i)); i = j + 1; }
        for (size_t i = fl.size(); i-- > 0;) {
            std::vector<std::string> c; size_t x = 0;
            for (;;) { size_t y = fl[i].find('|', x); c.push_back(fl[i].substr(x, y - x)); if (y == std::string::npos) break; x = y + 1; }
            if (c.size() >= 10) dash.alert(t_total, c[9] == "SPRAY" ? "Password spraying" : "Brute force", c[8], c[0],
                                           c[1] + " failures, " + c[4] + " usernames, first alert " + c[6]);
        }
        dash.event(t_total, "good", "Report written: " + std::to_string(fl.size()) + " addresses flagged");
        dash.publish(snapshot());
    }

    // ---------------------------------------------------------- JSON stats
    std::string js;
    char b[2048];
    double merge_busy_max = 0, merge_busy_sum = 0;
    for (double x : m.busy) { merge_busy_max = std::max(merge_busy_max, x); merge_busy_sum += x; }
    double sum_comp = 0; u64 bin = 0, bout = 0;
    for (auto& w : W) { sum_comp += w.task_compute; bin += w.bytes_in; bout += w.bytes_out; }
    snprintf(b, sizeof b,
             "{\"prog\":\"dist\",\"workers\":%zu,\"expect\":%d,\"mode\":\"%s\",\"tasks\":%zu,\"task_mb\":%llu,\"inflight\":%d,"
             "\"lines\":%llu,\"t_total\":%.4f,\"t_dist\":%.4f,\"t_merge_tail\":%.4f,\"t_merge_busy\":%.4f,\"t_finalize\":%.4f,"
             "\"t_sort\":%.4f,\"t_coord_send\":%.4f,\"t_coord_recv\":%.4f,\"sum_task_compute\":%.4f,\"bytes_to_workers\":%llu,"
             "\"bytes_from_workers\":%llu,\"failures\":%zu,\"reassigned\":%llu,\"dup_results\":%llu,\"spec_launched\":%llu,"
             "\"checkpoints\":%d,\"t_checkpoint\":%.4f,\"t_resume\":%.4f,\"ingress_mbps\":%.1f,\"merge_threads\":%d,"
             "\"checkpoint_mode\":\"%s\",\"wal_bytes\":%llu,\"wal_syncs\":%d,\"suspects\":%llu,\"orphan_reissued\":%llu,"
             "\"t_merge_cpu\":%.4f,\"t_first_suspect\":%.4f,",
             W.size(), expect, ship ? "ship" : "replicated", tasks.size(), (unsigned long long)(task_bytes >> 20), inflight,
             (unsigned long long)m.global.lines(), t_total, t_dist, t_after_merge - t_dist, merge_busy_max, t_final, ft.sort, t_send,
             t_recv, sum_comp, (unsigned long long)bout, (unsigned long long)bin, fails.size(), (unsigned long long)reassigned,
             (unsigned long long)dup_results, (unsigned long long)spec_launched, m.ck_count, m.ck_time, t_resume, ingress_mbps, m.M,
             m.ck_path.empty() ? "none" : m.ck_mode.c_str(), (unsigned long long)m.wal_bytes, m.wal_syncs,
             (unsigned long long)suspects, (unsigned long long)orphan_reissued, merge_busy_sum, t_first_suspect);
    js = b;
    size_t rs = 0; u64 rb = 0;
    for (auto& rp : reps) { rs += rp->sent; rb += rp->bytes; }
    snprintf(b, sizeof b, "\"report_hash\":\"%s\",\"epoch\":%u,\"ha\":%s,\"took_over\":%s,\"t_takeover\":%.4f,\"replicated_in\":%zu,\"replicated_out\":%zu,\"repl_bytes\":%llu,",
             report_hash.c_str(), epoch, ha ? "true" : "false", was_standby ? "true" : "false", t_takeover, replicated, rs, (unsigned long long)rb);
    js += b;
    js += "\"per_worker\":[";
    for (size_t i = 0; i < W.size(); i++) {
        auto& w = W[i];
        snprintf(b, sizeof b,
                 "%s{\"id\":%d,\"name\":\"%s\",\"threads\":%d,\"alive\":%s,\"ip\":\"%s\",\"tasks\":%llu,\"lines\":%llu,\"compute\":%.4f,"
                 "\"send\":%.4f,\"idle\":%.4f,\"bytes_in\":%llu,\"bytes_out\":%llu}",
                 i ? "," : "", w.id, w.name.c_str(), w.threads, w.alive ? "true" : "false", w.ip.c_str(), (unsigned long long)w.tasks_done,
                 (unsigned long long)w.lines, w.task_compute, w.send, w.wait, (unsigned long long)w.bytes_in,
                 (unsigned long long)w.bytes_out);
        js += b;
    }
    js += "],\"failure_events\":[";
    for (size_t i = 0; i < fails.size(); i++) {
        auto& f = fails[i];
        snprintf(b, sizeof b, "%s{\"t_detect\":%.4f,\"t_suspect\":%.4f,\"worker\":\"%s\",\"reason\":\"%s\",\"requeued\":%d,\"t_recovered\":%.4f}",
                 i ? "," : "", f.t, f.t_suspect, f.name.c_str(), f.reason.c_str(), f.requeued, f.t_recovered);
        js += b;
    }
    js += "]}";
    printf("%s\n", js.c_str());
    std::string jp = a.get("--json", "");
    if (!jp.empty()) write_file(jp, js + "\n");
    fflush(stdout);
    dash.linger(a.dbl("--http-linger", 0));
    return 0;
}
