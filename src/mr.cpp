// lg_mr: two-stage MapReduce job with a real shuffle between the nodes.
//
//   map     byte range of a log -> counts per (address, minute, class) and
//           distinct (username, hour, address) triples, combined inside the
//           task and split into R partitions by hash(address) / hash(username)
//   shuffle map output stays in the memory of the node that produced it; each
//           reduce task pulls its partition from all nodes, node to node (the
//           coordinator only tells where the pieces are)
//   reduce  sort + combine one partition, run the detection rules of siem.hpp
//
// Fault tolerance: a lost node takes its finished map output with it, so its
// finished map tasks are executed again as well (as long as reduce work is
// left), not only the running ones.
//
//   lg_mr local --data a.log,b.log [--threads 8] --out r.txt       one process (--threads 1 = sequential baseline)
//   lg_mr coord --data a.log,b.log --expect 3 --port 5600 --out r.txt [--reducers 48] [--task-mb 64] [--http 8080]
//   lg_mr node  --coord 192.168.1.10:5600 --data a.log,b.log --threads 8 [--name pc2]
// Common: [--syslog-year 2016 --syslog-first-month 12] [--no-repeats]
// Faults: [--die-after-maps K] [--die-in-reduce] [--hang-after-sec S]
#include <omp.h>
#include <condition_variable>
#include <deque>
#include <memory>
#include "http.hpp"
#include "siem.hpp"
using namespace lg;
using namespace sg;

static double g_t0 = now_s();
static std::string g_who = "mr";
#define LOG(...) do { char lb_[600]; snprintf(lb_, sizeof lb_, __VA_ARGS__); fprintf(stderr, "[%s %8.3f] %s\n", g_who.c_str(), now_s() - g_t0, lb_); fflush(stderr); } while (0)

enum MrMsg : u32 { MM_HELLO = 100, MM_MAP, MM_MAPDONE, MM_REDUCE, MM_REDDONE, MM_REDFAIL, MM_HB, MM_BYE, MM_FETCH, MM_CHUNK, MM_CRASH };

struct Split { u32 file; u64 b, e; };
static std::vector<std::string> split_list(const std::string& s) {
    std::vector<std::string> v;
    for (size_t i = 0; i < s.size();) { size_t j = s.find(',', i); if (j == std::string::npos) j = s.size(); if (j > i) v.push_back(s.substr(i, j - i)); i = j + 1; }
    return v;
}
static std::vector<Split> make_splits(const std::vector<u64>& sizes, u64 task) {
    std::vector<Split> v;
    for (u32 f = 0; f < sizes.size(); f++) for (u64 b = 0; b < sizes[f]; b += task) v.push_back({f, b, std::min(sizes[f], b + task)});
    return v;
}

// ---------------------------------------------------------------------- map
struct Local {  // one per thread
    FlatMap<u32> a{4096};       // ip_key -> count
    FlatMap<UTri> t{4096};      // distinct triples
    FlatMap<std::string> names{256};
    Totals tot;
    void add(const SEvent& ev) {
        tot.count(ev);
        if (ev.cls >= C_NONE) return;
        a[ip_key(ev.ip, ev.minute, ev.cls)] += ev.weight;
        if (ev.cls == C_SSH_FAIL) {
            u64 uh = fnv1a(ev.user, ev.ulen);
            t[utri_key(uh, ev.minute / 60, ev.ip)] = {uh, ev.minute / 60, ev.ip};
            std::string& n = names[uh];
            if (n.empty()) n.assign(ev.user, ev.ulen);
        }
    }
    void reset() { a.clear_keep(); t.clear_keep(); names.clear_keep(); tot = Totals(); }
};
static void scan(const std::string& path, u64 b, u64 e, int threads, const ParseCtx& cx, std::vector<Local>& loc) {
    const u64 block = 4 << 20;
    long long n = (long long)((e - b + block - 1) / block);
#pragma omp parallel num_threads(threads)
    {
        FileSource src(path);
        std::vector<char> buf;
        Local& l = loc[(size_t)omp_get_thread_num()];
#pragma omp for schedule(dynamic, 1)
        for (long long i = 0; i < n; i++) {
            u64 x = b + (u64)i * block;
            for_each_line_in_range(src, x, std::min(e, x + block), buf, [&](const char* s, const char* z) { l.add(parse_any(s, z, cx)); });
        }
    }
}
using AVec = std::vector<std::pair<u64, u32>>;
static void combine(AVec& v) {
    std::sort(v.begin(), v.end());
    size_t o = 0;
    for (size_t i = 0; i < v.size(); i++) { if (o && v[o - 1].first == v[i].first) v[o - 1].second += v[i].second; else v[o++] = v[i]; }
    v.resize(o);
}
struct Part { AVec a; std::vector<UTri> t; };
inline u32 part_of(u64 k, int R) { return (u32)((mix64(k ^ 0x5bd1e995) >> 32) * (u64)R >> 32); }

// Partition, combine and encode the output of one map task (parallel over partitions).
static void encode_parts(std::vector<Local>& loc, int R, int threads, std::vector<std::string>& out) {
    int T = (int)loc.size();
    std::vector<std::vector<Part>> pp((size_t)T);
#pragma omp parallel for num_threads(threads) schedule(static, 1)
    for (int i = 0; i < T; i++) {
        auto& p = pp[(size_t)i];
        p.resize((size_t)R);
        loc[(size_t)i].a.for_each([&](u64 k, u32 v) { p[part_of(k >> 32, R)].a.emplace_back(k, v); });
        loc[(size_t)i].t.for_each([&](u64, const UTri& v) { p[part_of(v.uh, R)].t.push_back(v); });
    }
    out.assign((size_t)R, std::string());
#pragma omp parallel for num_threads(threads) schedule(dynamic, 1)
    for (int r = 0; r < R; r++) {
        AVec a; std::vector<UTri> t;
        for (auto& p : pp) { auto& x = p[(size_t)r]; a.insert(a.end(), x.a.begin(), x.a.end()); t.insert(t.end(), x.t.begin(), x.t.end()); }
        combine(a);
        std::sort(t.begin(), t.end());
        t.erase(std::unique(t.begin(), t.end()), t.end());
        std::string& o = out[(size_t)r];
        o.reserve(a.size() * 5 + t.size() * 6 + 32);
        Agg::putv(o, a.size());
        u64 last = 0;
        for (auto& [k, v] : a) { Agg::putv(o, k - last); Agg::putv(o, v); last = k; }
        size_t users = 0;
        for (size_t i = 0; i < t.size(); i++) users += !i || t[i].uh != t[i - 1].uh;
        Agg::putv(o, users);
        for (size_t i = 0; i < t.size();) {
            size_t j = i;
            while (j < t.size() && t[j].uh == t[i].uh) j++;
            const std::string* nm = nullptr;
            for (auto& l : loc) if ((nm = l.names.find(t[i].uh))) break;
            Agg::put(o, t[i].uh); Agg::putv(o, nm->size()); o += *nm;
            Agg::putv(o, j - i);
            u32 h = 0;
            for (; i < j; i++) { Agg::putv(o, t[i].hour - h); h = t[i].hour; Agg::put(o, t[i].ip); }
        }
    }
}

// ------------------------------------------------------------------- reduce
struct RedIn { AVec a; std::vector<UTri> t; FlatMap<std::string> names{256}; };
static void decode_part(const char* p, size_t n, RedIn& in) {
    Agg::Reader r{p, p + n};
    u64 na = r.var(), k = 0;
    for (u64 i = 0; i < na; i++) { k += r.var(); u32 c = (u32)r.var(); in.a.emplace_back(k, c); }
    u64 nu = r.var();
    for (u64 i = 0; i < nu; i++) {
        u64 uh = r.get<u64>(), nl = r.var();
        if ((u64)(r.e - r.p) < nl) throw std::runtime_error("bad partition");
        std::string& nm = in.names[uh];
        if (nm.empty()) nm.assign(r.p, (size_t)nl);
        r.p += nl;
        u64 c = r.var(); u32 h = 0;
        for (u64 j = 0; j < c; j++) { h += (u32)r.var(); in.t.push_back({uh, h, r.get<u32>()}); }
    }
}
static std::vector<Alert> reduce(RedIn& in, u32 h0) {
    std::vector<Alert> out;
    combine(in.a);
    std::sort(in.t.begin(), in.t.end());
    in.t.erase(std::unique(in.t.begin(), in.t.end()), in.t.end());
    detect_ips(in.a, out);
    detect_users(in.t, h0, [&](u64 uh) { return *in.names.find(uh); }, out);
    return out;
}
static void put_alerts(Writer& w, const std::vector<Alert>& al) {
    w.put((u32)al.size());
    for (auto& a : al) { w.put(a.rule).put(a.minute).put(a.key).put(a.n); w.str(a.name); }
}
static std::vector<Alert> get_alerts(PReader& r) {
    std::vector<Alert> v(r.get<u32>());
    for (auto& a : v) { a.rule = r.get<u8>(); a.minute = r.get<u32>(); a.key = r.get<u64>(); a.n = r.get<u64>(); a.name = r.str(); }
    return v;
}
static ParseCtx parse_ctx(const Args& a) {
    ParseCtx c;
    c.year = (int)a.num("--syslog-year", 2026); c.first_month = (int)a.num("--syslog-first-month", 1); c.repeats = !a.has("--no-repeats");
    return c;
}

// -------------------------------------------------------------------- local
static int run_local(const Args& a) {
    auto files = split_list(a.get("--data", ""));
    int T = (int)a.num("--threads", 1), R = (int)a.num("--reducers", 48);
    ParseCtx cx = parse_ctx(a);
    double t0 = now_s();
    std::vector<Local> loc((size_t)T);
    for (auto& f : files) scan(f, 0, file_size(f), T, cx, loc);
    double t1 = now_s();
    Totals tot;
    for (auto& l : loc) tot.add(l.tot);
    std::vector<Alert> al;
    if (T == 1) {  // plain sequential program: no partitions, no encoding
        RedIn in;
        loc[0].a.for_each([&](u64 k, u32 v) { in.a.emplace_back(k, v); });
        loc[0].t.for_each([&](u64, const UTri& v) { in.t.push_back(v); });
        in.names = std::move(loc[0].names);
        al = reduce(in, tot.first_hour);
    } else {
        std::vector<std::string> parts;
        encode_parts(loc, R, T, parts);
#pragma omp parallel for num_threads(T) schedule(dynamic, 1)
        for (int r = 0; r < R; r++) {
            RedIn in;
            decode_part(parts[(size_t)r].data(), parts[(size_t)r].size(), in);
            auto x = reduce(in, tot.first_hour);
#pragma omp critical
            al.insert(al.end(), x.begin(), x.end());
        }
    }
    size_t na = al.size();
    write_file(a.get("--out", "siem_report.txt"), siem_report(tot, al));
    double t2 = now_s();
    printf("{\"prog\":\"mr_local\",\"threads\":%d,\"lines\":%llu,\"alerts\":%zu,\"t_total\":%.4f,\"t_map\":%.4f,\"t_reduce\":%.4f}\n", T, (unsigned long long)tot.lines, na, t2 - t0, t1 - t0, t2 - t1);
    return 0;
}

// --------------------------------------------------------------------- node
struct Store {  // map output of this node: out[m][r]
    std::mutex mu;
    std::vector<std::shared_ptr<std::vector<std::string>>> out;
};
static int run_node(const Args& a) {
    auto files = split_list(a.get("--data", ""));
    auto ad = parse_addrs(a.get("--coord", "127.0.0.1:5600"));
    int T = (int)a.num("--threads", omp_get_max_threads());
    std::string name = a.get("--name", "node");
    g_who = name;
    ParseCtx cx = parse_ctx(a);
    long long die_maps = a.num("--die-after-maps", -1);
    double hang_sec = a.dbl("--hang-after-sec", -1);
    bool die_red = a.has("--die-in-reduce");
    // shuffle server: other nodes pull partitions from here
    int dport = 0; sock_t ds = LG_BADSOCK;
    for (int p = (int)a.num("--data-port", 5700); p < 5700 + 400 && ds == LG_BADSOCK; p++) {
#ifdef _WIN32  // SO_REUSEADDR on Windows would let two nodes share a port: probe first
        net_init();
        sock_t q = ::socket(AF_INET, SOCK_STREAM, 0); int one = 1;
        setsockopt(q, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char*)&one, sizeof one);
        sockaddr_in sa{}; sa.sin_family = AF_INET; sa.sin_port = htons((unsigned short)p); sa.sin_addr.s_addr = htonl(INADDR_ANY);
        if (::bind(q, (sockaddr*)&sa, sizeof sa) != 0 || ::listen(q, 64) != 0) { LG_CLOSESOCK(q); continue; }
        ds = q;
#else
        ds = tcp_listen(a.get("--data-bind", "0.0.0.0"), p);
#endif
        dport = p;
    }
    if (ds == LG_BADSOCK) { LOG("no free data port"); return 1; }
    Store st;
    std::atomic<bool> hang{false}, stop{false};
    std::atomic<u64> served{0};
    std::thread([&] {
        for (;;) {
            sock_t c = accept(ds, nullptr, nullptr);
            if (c == LG_BADSOCK) { if (stop) return; continue; }
            std::thread([&, c] {
                u32 ty; std::string pl;
                set_nodelay(c);
                if (recv_msg(c, ty, pl) && ty == MM_FETCH) {
                    PReader r(pl);
                    u32 red = r.get<u32>(), n = r.get<u32>();
                    Writer w; bool ok = true;
                    for (u32 i = 0; i < n && ok; i++) {
                        u32 m = r.get<u32>();
                        std::shared_ptr<std::vector<std::string>> p;
                        { std::lock_guard<std::mutex> g(st.mu); if (m < st.out.size()) p = st.out[m]; }
                        if (!p || red >= p->size()) ok = false; else w.str((*p)[red]);
                    }
                    while (hang) std::this_thread::sleep_for(std::chrono::milliseconds(200));
                    if (ok) { send_msg(c, MM_CHUNK, w.s); served += w.s.size(); }
                }
                LG_CLOSESOCK(c);
            }).detach();
        }
    }).detach();

    sock_t s = LG_BADSOCK;
    for (double t = now_s(); s == LG_BADSOCK && now_s() - t < 60;) { s = tcp_connect(ad.at(0).first, ad.at(0).second); if (s == LG_BADSOCK) std::this_thread::sleep_for(std::chrono::milliseconds(200)); }
    if (s == LG_BADSOCK) { LOG("cannot reach the coordinator"); return 2; }
    std::mutex smu;
    auto say = [&](u32 ty, const std::string& p) { std::lock_guard<std::mutex> g(smu); return send_msg(s, ty, p); };
    { Writer w; w.str(name).put((u32)T).put((u32)dport).put((u32)files.size()); for (auto& f : files) w.put(file_size(f)); say(MM_HELLO, w.s); }
    LOG("connected, %d threads, shuffle port %d", T, dport);
    std::thread([&] { while (!stop) { std::this_thread::sleep_for(std::chrono::milliseconds(250)); if (!hang && !stop) say(MM_HB, ""); } }).detach();

    std::mutex qmu; std::condition_variable qcv;
    std::deque<std::string> maps, reds;
    // one map task at a time, all threads inside it
    std::thread mapper([&] {
        std::vector<Local> loc((size_t)T);
        long long done = 0;
        for (;;) {
            std::string pl;
            { std::unique_lock<std::mutex> g(qmu); qcv.wait(g, [&] { return stop || !maps.empty(); }); if (stop) return; pl = std::move(maps.front()); maps.pop_front(); }
            if (done == 0 && hang_sec >= 0) std::thread([&] { std::this_thread::sleep_for(std::chrono::milliseconds((long long)(hang_sec * 1000))); LOG("FAULT: node frozen"); hang = true; }).detach();
            if (die_maps >= 0 && done >= die_maps) { LOG("FAULT: crash after %lld map tasks", done); lg::quit_now(3); }
            PReader r(pl);
            u32 m = r.get<u32>(), f = r.get<u32>(); u64 b = r.get<u64>(), e = r.get<u64>(); u32 R = r.get<u32>();
            double t0 = now_s();
            for (auto& l : loc) l.reset();
            auto out = std::make_shared<std::vector<std::string>>();
            try { scan(files.at(f), b, e, T, cx, loc); } catch (std::exception& x) { LOG("map %u: %s", m, x.what()); lg::quit_now(4); }
            encode_parts(loc, (int)R, T, *out);
            Totals tt; u64 bytes = 0;
            for (auto& l : loc) tt.add(l.tot);
            for (auto& x : *out) bytes += x.size();
            { std::lock_guard<std::mutex> g(st.mu); if (st.out.size() <= m) st.out.resize(m + 1); st.out[m] = out; }
            while (hang) std::this_thread::sleep_for(std::chrono::seconds(1));
            Writer w; w.put(m).put(tt).put(bytes).put(now_s() - t0);
            say(MM_MAPDONE, w.s);
            done++;
        }
    });
    // T reduce slots, one thread each
    std::vector<std::thread> rt;
    for (int i = 0; i < T; i++) rt.emplace_back([&] {
        for (;;) {
            std::string pl;
            { std::unique_lock<std::mutex> g(qmu); qcv.wait(g, [&] { return stop || !reds.empty(); }); if (stop) return; pl = std::move(reds.front()); reds.pop_front(); }
            if (die_red) { LOG("FAULT: crash in the reduce phase"); lg::quit_now(3); }
            PReader r(pl);
            u32 red = r.get<u32>(), h0 = r.get<u32>(), np = r.get<u32>();
            RedIn in; double t0 = now_s(), tf = 0; u64 remote = 0, localb = 0; int bad = -1;
            for (u32 k = 0; k < np && bad < 0; k++) {
                u32 nid = r.get<u32>(); std::string ip = r.str(); int port = (int)r.get<u32>(); bool self = r.get<u8>() != 0;
                u32 n = r.get<u32>(); std::vector<u32> ms(n);
                for (auto& m : ms) m = r.get<u32>();
                if (self) {
                    for (u32 m : ms) {
                        std::shared_ptr<std::vector<std::string>> p;
                        { std::lock_guard<std::mutex> g(st.mu); p = st.out.at(m); }
                        decode_part((*p)[red].data(), (*p)[red].size(), in); localb += (*p)[red].size();
                    }
                    continue;
                }
                double f0 = now_s();
                sock_t c = tcp_connect_fast(ip, port, 400);
                u32 ty = 0; std::string ans; Writer q;
                q.put(red).put(n);
                for (u32 m : ms) q.put(m);
                bool ok = c != LG_BADSOCK;
                if (ok) { set_recv_timeout(c, 2000); ok = send_msg(c, MM_FETCH, q.s) && recv_msg(c, ty, ans) && ty == MM_CHUNK; LG_CLOSESOCK(c); }
                tf += now_s() - f0;
                if (!ok) { bad = (int)nid; break; }
                remote += ans.size();
                Agg::Reader x{ans.data(), ans.data() + ans.size()};
                for (u32 j = 0; j < n; j++) { u32 l = x.get<u32>(); decode_part(x.p, l, in); x.p += l; }
            }
            Writer w; w.put(red);
            if (bad >= 0) { w.put((u32)bad); say(MM_REDFAIL, w.s); continue; }
            auto al = reduce(in, h0);
            while (hang) std::this_thread::sleep_for(std::chrono::seconds(1));
            w.put(remote).put(localb).put(tf).put(now_s() - t0);
            put_alerts(w, al);
            say(MM_REDDONE, w.s);
        }
    });
    u32 ty; std::string pl; bool bye = false;
    while (recv_msg(s, ty, pl)) {
        if (ty == MM_BYE) { bye = true; break; }
        if (ty == MM_CRASH) { if (a.has("--allow-test-crash")) { LOG("FAULT: crash ordered by the coordinator"); lg::quit_now(3); } continue; }
        std::lock_guard<std::mutex> g(qmu);
        if (ty == MM_MAP) maps.push_back(pl); else if (ty == MM_REDUCE) reds.push_back(pl);
        qcv.notify_all();
    }
    LOG(bye ? "job finished, %.1f MB served to other nodes" : "connection to the coordinator lost (%.1f MB served)", (double)served / 1e6);
    lg::quit_now(bye ? 0 : 2);
}

// -------------------------------------------------------------- coordinator
struct Node {
    sock_t s; std::string name, ip; int threads, dport; bool alive = true; double seen;
    std::vector<int> maps, reds; u64 lines = 0, mdone = 0, rdone = 0, shuf = 0;
};
struct Job { char st = '.'; int node = -1; };
static int run_coord(const Args& a) {
    g_who = "coord";
    auto files = split_list(a.get("--data", ""));
    int expect = (int)a.num("--expect", 3), R = (int)a.num("--reducers", 48);
    double hb = a.dbl("--hb-timeout", 2.0);
    std::vector<u64> sizes; u64 total = 0;
    for (auto& f : files) { sizes.push_back(file_size(f)); total += sizes.back(); }
    auto sp = make_splits(sizes, (u64)a.num("--task-mb", 64) << 20);
    std::vector<Job> M(sp.size()), Q((size_t)R);
    std::vector<Totals> mt(sp.size());
    std::vector<std::vector<Alert>> res((size_t)R);
    std::vector<Node> N;
    Dashboard dash;
    int http = (int)a.num("--http", 0);
    if (http) LOG(dash.start(a.get("--http-bind", "127.0.0.1"), http) ? "dashboard: http://localhost:%d/" : "dashboard port %d is busy", http);
    sock_t ls = tcp_listen(a.get("--bind", "0.0.0.0"), (int)a.num("--port", 5600));
    if (ls == LG_BADSOCK) { LOG("cannot listen"); return 1; }
    LOG("%zu file(s), %.1f MB, %zu map tasks, %d reduce tasks", files.size(), total / 1e6, sp.size(), R);
    bool started = false; double t0 = 0, t_map = 0, t_end = -1;
    size_t md = 0, rd = 0; u64 remote = 0, localb = 0, remaps = 0, redfails = 0, mapout = 0; int losses = 0;
    const std::string crash_node = a.get("--crash-node", ""); bool crash_sent = false;
    double sum_fetch = 0; std::string phase = "waiting"; const double t_prog = now_s();
    Trace trace; trace.on = dash.on(); double s_map = NOT_YET, s_red0 = NOT_YET, s_fetch = NOT_YET, s_red = NOT_YET, s_done = NOT_YET;
    std::string job = std::to_string((u64)(now_s() * 1e6));
    auto rel = [&] { return started ? now_s() - t0 : 0; };
    auto snap = [&] {
        u64 ln = 0; for (size_t m = 0; m < M.size(); m++) if (M[m].st == 'd') ln += mt[m].lines;  // repeated work counts once
        std::string o = "{\"title\":" + jstr("Multi-source detection (MapReduce)") + ",\"job\":\"" + job + "\",\"phase\":\"" + phase + "\",\"unit\":\"map and reduce tasks\",\"elapsed\":" +
            jnum(t_end >= 0 ? t_end : rel()) + ",\"done\":" + jint(md + rd) + ",\"total\":" + jint(M.size() + Q.size()) + ",\"lines\":" + jint(ln);
        std::string ts, ow;
        for (auto* v : {&M, &Q}) for (auto& j : *v) { ts += j.st; ow += (ow.empty() ? "" : ",") + std::to_string(std::max(0, j.node)); }
        o += ",\"tstate\":\"" + ts + "\",\"towner\":[" + ow + "],\"nodes\":[";
        for (size_t i = 0; i < N.size(); i++) {
            auto& n = N[i];
            o += std::string(i ? "," : "") + "{\"name\":" + jstr(n.name) + ",\"state\":\"" + (!n.alive ? "dead" : t_end >= 0 ? "finished" : "alive") + "\",\"threads\":" + jint((u64)n.threads) + ",\"done\":" +
                 jint(n.mdone + n.rdone) + ",\"busy\":" + jint(n.maps.size() + n.reds.size()) + ",\"lines\":" + jint(n.lines) + ",\"info\":" +
                 jstr(std::to_string(n.mdone) + " map, " + std::to_string(n.rdone) + " reduce, pulled " + std::to_string(n.shuf / 1000000) + " MB from other nodes") + ",\"in\":" + jint(n.shuf) + ",\"heard\":" + jnum(n.alive && t_end < 0 ? now_s() - n.seen : -1) + "}";
        }
        o += "],\"n_map\":" + jint(M.size()) + ",\"input\":{\"bytes\":" + jint(total) + ",\"files\":[";
        for (size_t i = 0; i < files.size(); i++) o += (i ? "," : "") + jstr(files[i]);
        o += "],\"ranges\":[";
        if (sp.size() <= 600) for (size_t i = 0; i < sp.size(); i++) o += (i ? ",[" : "[") + std::to_string(sp[i].file) + "," + jint(sp[i].b) + "," + jint(sp[i].e) + "]";
        int al = 0, th = 0; for (auto& n : N) { al++; th += n.threads; }
        const bool mapped = md == M.size();
        o += "]},\"moved\":" + jint(remote) + ",\"kept\":" + jint(localb) + ",\"steps\":[" + step_json("Nodes join", t_prog - (started ? t0 : now_s()), started ? 0 : NOT_YET, std::to_string(al) + " of " + std::to_string(expect) + " nodes, " + std::to_string(th) + " threads") + "," +
             step_json("Map: read and count", started ? 0 : NOT_YET, mapped ? s_map : NOT_YET, std::to_string(md) + " of " + std::to_string(M.size()) + " map tasks" + (remaps ? ", " + std::to_string(remaps) + " repeated" : "")) + "," +
             step_json("Shuffle: exchange by key", s_red0, s_red > NOT_YET ? s_fetch : NOT_YET, std::to_string(remote / 1000000) + " MB between nodes, " + std::to_string(localb / 1000000) + " MB stayed local") + "," +
             step_json("Reduce: apply the rules", s_red0, s_red, std::to_string(rd) + " of " + std::to_string(Q.size()) + " reduce tasks") + "," +
             step_json("Sort and write report", s_red, s_done, t_end >= 0 ? "report complete" : "one sorted report") + "]" + trace.json();
        return o + "," + dash.tail() + "}";
    };
    auto drop = [&](size_t i, const char* why) {
        Node& n = N[i];
        if (!n.alive) return;
        n.alive = false; LG_CLOSESOCK(n.s); losses++; trace.lose((int)i, rel(), (int)M.size());
        int redo = 0, run = 0;
        for (auto& j : M) if (j.node == (int)i && j.st != '.') { if (j.st == 'd') { redo++; md--; remaps++; } else run++; j = Job(); }
        for (auto& j : Q) if (j.node == (int)i && j.st == 'r') { j = Job(); run++; }
        n.maps.clear(); n.reds.clear();
        if (md < M.size()) phase = "map";
        LOG("NODE LOST: %s (%s); %d running task(s) and %d finished map task(s) must run again", n.name.c_str(), why, run, redo);
        dash.event(rel(), "bad", n.name + " lost (" + why + "), " + std::to_string(redo) + " finished map tasks must be redone");
    };
    while (rd < Q.size()) {
        if (dash.due()) dash.publish(snap());
        fd_set f; FD_ZERO(&f); FD_SET(ls, &f); sock_t mx = ls;
        for (auto& n : N) if (n.alive) { FD_SET(n.s, &f); mx = std::max(mx, n.s); }
        timeval tv{0, 50000};
        int k = select((int)mx + 1, &f, nullptr, nullptr, &tv);
        if (k > 0 && FD_ISSET(ls, &f)) {
            sock_t c = accept(ls, nullptr, nullptr); u32 ty; std::string pl;
            set_nodelay(c); set_recv_timeout(c, 5000);
            if (recv_msg(c, ty, pl) && ty == MM_HELLO) {
                PReader r(pl); Node n; n.s = c; n.name = r.str(); n.threads = (int)r.get<u32>(); n.dport = (int)r.get<u32>(); n.ip = peer_ip(c); n.seen = now_s();
                std::vector<u64> sz(r.get<u32>());
                for (auto& x : sz) x = r.get<u64>();
                if (!name_allowed(a.get("--allow", ""), n.name)) LG_CLOSESOCK(c);
                else if (sz != sizes) { LOG("%s rejected: its copy of the logs has a different size", n.name.c_str()); LG_CLOSESOCK(c); }
                else { N.push_back(n); LOG("%s joined from %s", n.name.c_str(), n.ip.c_str()); dash.event(rel(), "good", n.name + " joined"); }
            } else LG_CLOSESOCK(c);
        }
        for (size_t i = 0; k > 0 && i < N.size(); i++) {
            Node& n = N[i];
            if (!n.alive || !FD_ISSET(n.s, &f)) continue;
            u32 ty; std::string pl;
            if (!recv_msg(n.s, ty, pl)) { drop(i, "connection lost"); continue; }
            n.seen = now_s();
            PReader r(pl);
            if (ty == MM_MAPDONE) {
                u32 m = r.get<u32>(); Totals t = r.get<Totals>();
                n.maps.erase(std::remove(n.maps.begin(), n.maps.end(), (int)m), n.maps.end());
                u64 obytes = r.get<u64>(); trace.close((int)m, (int)i, rel(), r.get<double>(), 0, M[m].st == 'd' || M[m].node != (int)i ? 'u' : 'd', t.lines);
                if (M[m].st == 'd' || M[m].node != (int)i) continue;
                M[m].st = 'd'; md++; mt[m] = t; mapout += obytes; n.mdone++; n.lines += t.lines;
                if (md == M.size()) { phase = "shuffle, reduce"; if (!t_map) t_map = rel(); s_map = rel(); LOG("map phase complete"); }
            } else if (ty == MM_REDDONE) {
                u32 q = r.get<u32>(); u64 rb = r.get<u64>(), lb = r.get<u64>(); double tf = r.get<double>(), tw = r.get<double>();
                trace.close((int)(M.size() + q), (int)i, rel(), tw, tf, Q[q].st == 'd' ? 'u' : 'd', 0); s_fetch = std::max(s_fetch, rel() - tw + tf);
                n.reds.erase(std::remove(n.reds.begin(), n.reds.end(), (int)q), n.reds.end());
                if (Q[q].st == 'd') continue;
                Q[q].st = 'd'; Q[q].node = (int)i; rd++; n.rdone++; remote += rb; localb += lb; sum_fetch += tf; n.shuf += rb;
                res[q] = get_alerts(r);
                if (dash.on()) for (auto& x : res[q]) dash.alert(rel(), rule_name(x.rule), rule_sev(x.rule), alert_subject(x), std::to_string(x.n) + (x.rule == R_BOTNET ? " addresses, from " : " events, from ") + minute_to_iso(x.minute), x.rule != R_BRUTE || res[q].size() < 40);
            } else if (ty == MM_REDFAIL) {
                u32 q = r.get<u32>(), p = r.get<u32>(); redfails++;
                n.reds.erase(std::remove(n.reds.begin(), n.reds.end(), (int)q), n.reds.end());
                trace.close((int)(M.size() + q), (int)i, rel(), -1, 0, 'x', 0);
                if (Q[q].st == 'r' && Q[q].node == (int)i) Q[q] = Job();
                if (redfails < 4) LOG("reduce %u on %s could not fetch from %s", q, n.name.c_str(), N[p].name.c_str());
            }
        }
        for (size_t i = 0; i < N.size(); i++) if (N[i].alive && now_s() - N[i].seen > hb) drop(i, "no heartbeat");
        int alive = 0; for (auto& n : N) alive += n.alive;
        if (!started) { if (alive < expect) continue; started = true; t0 = now_s(); phase = "map"; LOG("job started on %d node(s)", alive); }
        if (!crash_sent && !crash_node.empty() && md >= (size_t)a.num("--crash-after-maps", 10))
            for (auto& n : N) if (n.alive && n.name == crash_node) { crash_sent = true; LOG("ordering %s to crash", n.name.c_str()); send_msg(n.s, MM_CRASH, ""); }
        // ---- assign
        size_t nm = 0;
        for (size_t round = 0; md < M.size() && round < 2; round++)
            for (size_t i = 0; i < N.size(); i++) {
                Node& n = N[i];
                if (!n.alive || n.maps.size() > round) continue;
                while (nm < M.size() && M[nm].st != '.') nm++;
                if (nm == M.size()) break;
                Writer w; w.put((u32)nm).put(sp[nm].file).put(sp[nm].b).put(sp[nm].e).put((u32)R);
                if (!send_msg(n.s, MM_MAP, w.s)) { drop(i, "send failed"); continue; }
                M[nm].st = 'r'; M[nm].node = (int)i; n.maps.push_back((int)nm); trace.open((int)nm, (int)i, rel());
            }
        if (md == M.size()) {
            u32 h0 = 0xFFFFFFFFu; for (auto& t : mt) h0 = std::min(h0, t.first_hour);
            std::vector<std::vector<u32>> by(N.size());
            for (u32 m = 0; m < M.size(); m++) by[(size_t)M[m].node].push_back(m);
            size_t nq = 0; bool any = true;
            while (any && md == M.size()) {  // round robin, so that every node gets reduce work
                any = false;
                for (size_t i = 0; i < N.size() && md == M.size(); i++) {
                    Node& n = N[i];
                    if (!n.alive || (int)n.reds.size() >= n.threads) continue;
                    bool silent = false; for (auto& x : N) silent |= x.alive && now_s() - x.seen > 0.8;
                    if (silent) break;  // wait: a node may be dying with its map output
                    while (nq < Q.size() && Q[nq].st != '.') nq++;
                    if (nq == Q.size()) break;
                    Writer w; u32 np = 0; for (auto& v : by) np += !v.empty();
                    w.put((u32)nq).put(h0).put(np);
                    for (size_t p = 0; p < N.size(); p++) if (!by[p].empty()) { w.put((u32)p).str(N[p].ip).put((u32)N[p].dport).put((u8)(p == i)).put((u32)by[p].size()); for (u32 m : by[p]) w.put(m); }
                    if (!send_msg(n.s, MM_REDUCE, w.s)) { drop(i, "send failed"); break; }
                    Q[nq].st = 'r'; Q[nq].node = (int)i; n.reds.push_back((int)nq); any = true; trace.open((int)(M.size() + nq), (int)i, rel()); if (s_red0 <= NOT_YET) s_red0 = rel();
                }
            }
        }
    }
    s_red = rel();
    Totals tot; for (auto& t : mt) tot.add(t);
    std::vector<Alert> al; for (auto& v : res) al.insert(al.end(), v.begin(), v.end());
    std::string rep = siem_report(tot, al);
    write_file(a.get("--out", "siem_report.txt"), rep);
    double tt = now_s() - t0;
    for (auto& n : N) if (n.alive) { send_msg(n.s, MM_BYE, ""); }
    LOG("done: %llu lines, %zu alerts, %.3f s (map %.3f s), %.1f MB moved between nodes", (unsigned long long)tot.lines, al.size(), tt, t_map, remote / 1e6);
    t_end = tt; phase = "done"; s_done = tt;
    dash.event(tt, "good", "Report written: " + std::to_string(al.size()) + " alerts");
    dash.publish(snap());
    std::string js = "{\"prog\":\"mr\",\"nodes\":" + jint(N.size()) + ",\"lines\":" + jint(tot.lines) + ",\"alerts\":" + jint(al.size()) + ",\"maps\":" + jint(M.size()) + ",\"reducers\":" + jint((u64)R) +
        ",\"t_total\":" + jnum(tt) + ",\"t_map\":" + jnum(t_map) + ",\"t_reduce\":" + jnum(tt - t_map) + ",\"shuffle_remote\":" + jint(remote) + ",\"shuffle_local\":" + jint(localb) + ",\"map_output\":" + jint(mapout) +
        ",\"input_bytes\":" + jint(total) + ",\"losses\":" + jint((u64)losses) + ",\"maps_redone\":" + jint(remaps) + ",\"fetch_failures\":" + jint(redfails) + ",\"sum_fetch\":" + jnum(sum_fetch) + "}";
    printf("%s\n", js.c_str()); fflush(stdout);
    if (!a.get("--json", "").empty()) write_file(a.get("--json", ""), js + "\n");
    dash.linger(a.dbl("--http-linger", 0));
    return 0;
}

int main(int argc, char** argv) {
    Args a(argc, argv);
    std::string role = argc > 1 ? argv[1] : "";
    try {
        if (role == "local") return run_local(a);
        if (role == "coord") return run_coord(a);
        if (role == "node") return run_node(a);
    } catch (std::exception& e) { fprintf(stderr, "error: %s\n", e.what()); return 1; }
    fprintf(stderr, "usage: lg_mr local|coord|node --data a.log[,b.log] ... (see the top of src/mr.cpp)\n");
    return 1;
}
