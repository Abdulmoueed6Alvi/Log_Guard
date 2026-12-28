// lg_stream: the detection rules of siem.hpp in real time.
//
//   agent     reads log lines as they arrive (file replay at a chosen rate, or
//             a growing file with --follow), parses them, and sends each event
//             to the detector that owns its key: hash(address) for the address
//             rules, hash(username) for BOTNET.  Shows alerts as they come in.
//   detector  keeps the window state of its partitions and answers every batch
//             with an acknowledgement and the alerts the batch raised
//
// Latency is measured on ONE clock: the agent stamps a line when it arrives
// and again when the acknowledgement or alert for it is back.
//
// Fault tolerance: 64 partitions are spread over the detectors.  A detector
// sends the state of one partition with every --snap-every-th batch; the agent
// keeps that state and every event sent after it.  When a detector dies its
// partitions move to the others, which load the state and replay the events.
// Alerts are identified by (rule, key, minute), so a replayed alert is shown once.
//
//   lg_stream detector --port 5800 [--threads 4] [--die-after-batches K] [--hang-after-batches K]
//   lg_stream agent --detectors ip1:5800,ip2:5800 --data a.log[,b.log] --rate 200000 --out r.txt [--http 8080]
//        [--rate 0 = as fast as possible] [--batch 2000] [--linger-ms 5] [--window 32] [--max-lines N]
//        [--follow [--idle-exit-sec S]] [--syslog-year Y --syslog-first-month M]
#include <omp.h>
#include <condition_variable>
#include <set>
#include <unordered_map>
#include "http.hpp"
#include "siem.hpp"
#ifdef _WIN32
#include <timeapi.h>
#endif
using namespace lg;
using namespace sg;

enum StMsg : u32 { SM_BATCH = 200, SM_ACK, SM_RESTORE, SM_BYE, SM_INIT };
constexpr int PARTS = 64;
static double g_t0 = now_s();
#define LOG(...) do { char lb_[400]; snprintf(lb_, sizeof lb_, __VA_ARGS__); fprintf(stderr, "[stream %8.3f] %s\n", now_s() - g_t0, lb_); fflush(stderr); } while (0)

// kind = Cls for address events, 7 for a username event (key = user hash)
struct Ev { u64 key; u32 minute; u32 ip; u16 weight; u8 kind; u8 part; u32 idx; };
static_assert(sizeof(Ev) == 24, "wire format");
inline u8 part_of(u64 k) { return (u8)(mix64(k ^ 0x77A1) >> 58); }

struct PartState {
    std::unordered_map<u32, IpState> ips;
    std::unordered_map<u64, UserState> users;
    template <class F> void apply(const Ev& e, u32 h0, F emit) {
        if (e.kind == 7) {
            auto f = [&](u32 h, u32 n) { emit(R_BOTNET, h * 60, e.key, n); };
            users[e.key].on(e.minute / 60, e.ip, h0, f);
        } else {
            auto f = [&](int r, u32 m, u64 n) { emit(r, m, (u64)e.ip, n); };
            ips[e.ip].on(e.kind, e.minute, e.weight, f);
        }
    }
    void save(Writer& w) const {
        w.put((u32)ips.size());
        for (auto& [k, v] : ips) w.put(k).put(v);
        w.put((u32)users.size());
        for (auto& [k, v] : users) {
            w.put(k).put(v.cur).put(v.last_alert).put(v.hr).put(v.hc).put((u32)v.ips.size());
            for (u32 x : v.ips) w.put(x);
        }
    }
    void load(PReader& r) {
        ips.clear(); users.clear();
        for (u32 n = r.get<u32>(); n; n--) { u32 k = r.get<u32>(); ips[k] = r.get<IpState>(); }
        for (u32 n = r.get<u32>(); n; n--) {
            UserState& v = users[r.get<u64>()];
            v.cur = r.get<u32>(); v.last_alert = r.get<u32>();
            for (auto& x : v.hr) x = r.get<u32>();
            for (auto& x : v.hc) x = r.get<u32>();
            v.ips.resize(r.get<u32>());
            for (auto& x : v.ips) x = r.get<u32>();
        }
    }
};
struct Hit { u8 rule; u32 minute; u64 key; u64 n; u32 idx; };

// ----------------------------------------------------------------- detector
static int run_detector(const Args& a) {
    int T = (int)a.num("--threads", 4), port = (int)a.num("--port", 5800);
    long long die = a.num("--die-after-batches", -1), hang = a.num("--hang-after-batches", -1);
    sock_t ls = tcp_listen(a.get("--bind", "0.0.0.0"), port);
    if (ls == LG_BADSOCK) { LOG("cannot listen on %d", port); return 1; }
    LOG("detector ready on port %d, %d threads", port, T);
    do {
        sock_t s = accept(ls, nullptr, nullptr);
        if (s == LG_BADSOCK) continue;
        set_nodelay(s);
        std::vector<PartState> st(PARTS);
        std::vector<std::vector<Hit>> hits(PARTS);
        std::vector<std::vector<u32>> by(PARTS);
        u32 ty, h0 = 0; std::string pl; long long nb = 0; u64 total = 0;
        auto process = [&](const Ev* ev, size_t n) {
            for (auto& v : by) v.clear();
            for (size_t i = 0; i < n; i++) by[ev[i].part].push_back((u32)i);
            auto one = [&](int p) {
                for (u32 i : by[(size_t)p]) st[(size_t)p].apply(ev[i], h0, [&](int r, u32 m, u64 k, u64 c) { hits[(size_t)p].push_back({(u8)r, m, k, c, ev[i].idx}); });
            };
            if (n < 1500 || T == 1) for (int p = 0; p < PARTS; p++) one(p);   // a thread team costs more than it gains
            else {
#pragma omp parallel for num_threads(T) schedule(dynamic, 2)
                for (int p = 0; p < PARTS; p++) one(p);
            }
            total += n;
        };
        auto put_hits = [&](Writer& w) {
            u32 c = 0; for (auto& h : hits) c += (u32)h.size();
            w.put(c);
            for (auto& h : hits) { for (auto& x : h) w.put(x); h.clear(); }
        };
        while (recv_msg(s, ty, pl)) {
            PReader r(pl);
            if (ty == SM_INIT) h0 = r.get<u32>();
            else if (ty == SM_BATCH) {
                u64 seq = r.get<u64>(); int snap = (int)r.get<u32>();
                if (die >= 0 && nb >= die) { LOG("FAULT: crash after %lld batches", nb); lg::quit_now(3); }
                while (hang >= 0 && nb >= hang) std::this_thread::sleep_for(std::chrono::seconds(1));
                process((const Ev*)(pl.data() + r.p), (pl.size() - r.p) / sizeof(Ev));
                Writer w; w.put(seq); put_hits(w); w.put((u32)snap);
                if (snap < PARTS) st[(size_t)snap].save(w);
                if (!send_msg(s, SM_ACK, w.s)) break;
                nb++;
            } else if (ty == SM_RESTORE) {   // state of a lost detector + the events since
                u64 seq = r.get<u64>(); u32 p = r.get<u32>(); bool has = r.get<u8>() != 0;
                if (has) st[p].load(r); else st[p] = PartState();
                process((const Ev*)(pl.data() + r.p), (pl.size() - r.p) / sizeof(Ev));
                Writer w; w.put(seq); put_hits(w); w.put((u32)PARTS);
                if (!send_msg(s, SM_ACK, w.s)) break;
            } else if (ty == SM_BYE) break;
        }
        LG_CLOSESOCK(s);
        LOG("session closed, %llu events", (unsigned long long)total);
    } while (a.has("--serve"));
    return 0;
}

// -------------------------------------------------------------------- agent
static std::vector<std::string> split_names(const std::string& s) { std::vector<std::string> v; for (size_t i = 0; i < s.size();) { size_t j = s.find(',', i); if (j == std::string::npos) j = s.size(); v.push_back(s.substr(i, j - i)); i = j + 1; } return v; }
struct Det { sock_t s = LG_BADSOCK; std::string name; bool alive = true; u64 events = 0, alerts = 0, bytes = 0, acks = 0; std::thread rx; double last_ack = 0; int pending = 0; int next_snap = 0; };
// dt: arrival time of each line after t_first.  owe: detectors that still have
// to answer (bit mask).  deps: batches whose lost part this replay stands in for.
struct Batch { double t_first = 0; std::vector<float> dt; u64 owe = 0; int restores[64] = {}; int waits = 0; bool timed = true; std::vector<u64> deps; };
struct PartLog { std::string state; bool has = false; std::vector<Ev> ev; std::vector<std::pair<u64, size_t>> marks; };

static double pct(std::vector<float>& v, double p) {
    if (v.empty()) return 0;
    size_t i = std::min(v.size() - 1, (size_t)(p * (double)v.size()));
    std::nth_element(v.begin(), v.begin() + (long long)i, v.end());
    return v[i];
}

// Lines of several files merged by the minute in the line, or one growing file.
struct LineFeed {
    struct F { FILE* f; std::vector<char> buf; size_t p = 0, n = 0; bool eof = false; u32 key = 0; std::string cur; SEvent ev; bool have = false; };
    std::vector<F> fs; bool follow; ParseCtx cx;
    LineFeed(const std::vector<std::string>& names, bool fo, const ParseCtx& c) : follow(fo), cx(c) {
        for (auto& x : names) { F f; f.f = fopen(x.c_str(), "rb"); if (!f.f) throw std::runtime_error("cannot open " + x); f.buf.resize(1 << 22); fs.push_back(std::move(f)); }
    }
    // next line of file f into (s, e); false at the end of the data
    bool line(F& f, const char*& s, const char*& e) {
        for (;;) {
            char* b = f.buf.data();
            char* nl = f.p < f.n ? (char*)memchr(b + f.p, '\n', f.n - f.p) : nullptr;
            if (nl || (f.eof && f.p < f.n && !follow)) {
                s = b + f.p; e = nl ? nl : b + f.n; f.p = nl ? (size_t)(nl - b) + 1 : f.n;
                if (e > s && e[-1] == '\r') e--;
                if (e == s) continue;
                return true;
            }
            if (f.eof && !follow) return false;
            memmove(b, b + f.p, f.n - f.p); f.n -= f.p; f.p = 0;
            clearerr(f.f);
            size_t g = fread(b + f.n, 1, f.buf.size() - f.n, f.f);
            f.n += g;
            if (!g) { f.eof = true; if (follow) return false; }
        }
    }
    bool next(SEvent& ev, std::string& user) {  // file with the smallest minute first
        F* best = nullptr;
        for (auto& f : fs) {
            if (!f.have) {
                const char *s, *e;
                if (!line(f, s, e)) continue;
                f.ev = parse_any(s, e, cx); f.have = true;
                if (f.ev.user && f.ev.cls == C_SSH_FAIL) f.cur.assign(f.ev.user, f.ev.ulen);
                if (f.ev.minute) f.key = f.ev.minute;
            }
            if (!best || f.key < best->key) best = &f;
        }
        if (!best) return false;
        ev = best->ev; best->have = false;
        if (ev.cls == C_SSH_FAIL) user.swap(best->cur);
        return true;
    }
};

static int run_agent(const Args& a) {
#ifdef _WIN32
    timeBeginPeriod(1);
#endif
    std::vector<std::string> files;
    { std::string s = a.get("--data", ""); for (size_t i = 0; i < s.size();) { size_t j = s.find(',', i); if (j == std::string::npos) j = s.size(); files.push_back(s.substr(i, j - i)); i = j + 1; } }
    double rate = a.dbl("--rate", 100000), linger = a.dbl("--linger-ms", 5) / 1000;
    size_t bmax = (size_t)a.num("--batch", 2000);
    int window = (int)a.num("--window", 32), snap_every = (int)a.num("--snap-every", 4);
    double ack_to = a.dbl("--ack-timeout", 1.5), idle_exit = a.dbl("--idle-exit-sec", 0);
    u64 maxl = (u64)a.num("--max-lines", 0);
    bool follow = a.has("--follow");
    if (follow) rate = 0;
    ParseCtx cx; cx.year = (int)a.num("--syslog-year", 2026); cx.first_month = (int)a.num("--syslog-first-month", 1);
    LineFeed feed(files, follow, cx);
    std::vector<Det> D;
    for (auto& [h, p] : parse_addrs(a.get("--detectors", ""))) {
        Det d; d.name = h + ":" + std::to_string(p);
        for (double t = now_s(); d.s == LG_BADSOCK && now_s() - t < 20;) { d.s = tcp_connect_fast(h, p, 1000); if (d.s == LG_BADSOCK) std::this_thread::sleep_for(std::chrono::milliseconds(200)); }
        if (d.s == LG_BADSOCK) { LOG("no detector at %s", d.name.c_str()); return 1; }
        set_send_timeout(d.s, (int)(ack_to * 1000));
        D.push_back(std::move(d));
    }
    { auto nm = split_names(a.get("--names", "")); for (size_t i = 0; i < nm.size() && i < D.size(); i++) D[i].name = nm[i]; }
    if (D.empty()) { LOG("--detectors needs host:port"); return 1; }
    int own[PARTS];
    for (int p = 0; p < PARTS; p++) own[p] = p % (int)D.size();

    std::mutex mu; std::condition_variable cv;
    std::unordered_map<u64, Batch> open;
    std::vector<PartLog> plog(PARTS);
    std::set<std::tuple<u8, u64, u32>> seen;
    std::vector<Alert> alerts;
    std::unordered_map<u64, std::string> names;
    std::vector<float> lat, alat;
    std::vector<int> dead_q;   // detectors reported lost by their receiver thread
    u64 dup = 0, moved = 0, replayed = 0; double t_fail = -1, t_recovered = -1; u64 recover_seq = 0; double worst = 0; int losses = 0;
    double t0 = 0; Totals tot;
    Dashboard dash;
    int http = (int)a.num("--http", 0);
    if (http) LOG(dash.start(a.get("--http-bind", "127.0.0.1"), http) ? "dashboard: http://localhost:%d/" : "dashboard port %d is busy", http);

    std::function<void(u64, double)> finish_batch = [&](u64 q, double now) {  // mu is held
        auto it = open.find(q);
        if (it == open.end() || it->second.owe || it->second.waits) return;
        Batch b = std::move(it->second);
        open.erase(it);
        if (b.timed) {
            for (size_t i = 0; i < b.dt.size(); i += 16) lat.push_back((float)(now - b.t_first - b.dt[i]));
            worst = std::max(worst, now - b.t_first);
        }
        if (recover_seq == q) { t_recovered = now; recover_seq = 0; }
        for (u64 d : b.deps) { auto x = open.find(d); if (x != open.end()) { x->second.waits--; finish_batch(d, now); } }
    };
    auto rx = [&](int di) {
        u32 ty; std::string pl;
        while (recv_msg(D[(size_t)di].s, ty, pl)) {
            if (ty != SM_ACK) continue;
            double now = now_s();
            PReader r(pl);
            std::lock_guard<std::mutex> g(mu);
            Det& d = D[(size_t)di];
            if (!d.alive) return;
            u64 seq = r.get<u64>(); u32 n = r.get<u32>();
            d.last_ack = now; d.pending--; d.acks++;
            auto it = open.find(seq);
            for (u32 i = 0; i < n; i++) {
                Hit h = r.get<Hit>();
                if (!seen.insert({h.rule, h.key, h.minute}).second) { dup++; continue; }
                Alert al{h.rule, h.minute, h.key, h.n, ""};
                if (h.rule == R_BOTNET) al.name = names.at(h.key);
                if (it != open.end() && it->second.timed) alat.push_back((float)(now - it->second.t_first - (it->second.dt.empty() ? 0 : it->second.dt[std::min((size_t)h.idx, it->second.dt.size() - 1)])));
                d.alerts++;
                if (dash.on()) dash.alert(now - t0, rule_name(h.rule), rule_sev(h.rule), alert_subject(al), std::to_string(h.n) + (h.rule == R_BOTNET ? " addresses, log time " : " events, log time ") + minute_to_iso(h.minute));
                alerts.push_back(std::move(al));
            }
            u32 sp = r.get<u32>();
            if (sp < PARTS) {  // newer state of one partition: forget the events it covers
                PartLog& p = plog[sp];
                p.state = pl.substr(r.p); p.has = true;
                size_t cut = 0; size_t k = 0;
                while (k < p.marks.size() && p.marks[k].first <= seq) cut = p.marks[k++].second;
                p.ev.erase(p.ev.begin(), p.ev.begin() + (long long)cut);
                p.marks.erase(p.marks.begin(), p.marks.begin() + (long long)k);
                for (auto& m : p.marks) m.second -= cut;
            }
            if (it != open.end()) { if (--it->second.restores[di] <= 0) it->second.owe &= ~(1ULL << di); finish_batch(seq, now); }
            cv.notify_all();
        }
        std::lock_guard<std::mutex> g(mu);
        dead_q.push_back(di); cv.notify_all();
    };

    SEvent ev; std::string user;
    // first event: gives the first hour, needed by the BOTNET baseline
    double tw = now_s();
    while (!feed.next(ev, user)) { if (!follow || (idle_exit > 0 && now_s() - tw > idle_exit)) { LOG("no input"); return 1; } std::this_thread::sleep_for(std::chrono::milliseconds(20)); }
    u32 h0 = ev.minute / 60;
    { Writer w; w.put(h0); for (auto& d : D) send_msg(d.s, SM_INIT, w.s); }
    for (int i = 0; i < (int)D.size(); i++) { D[(size_t)i].last_ack = now_s(); D[(size_t)i].rx = std::thread(rx, i); }
    LOG("streaming to %zu detector(s), %s", D.size(), rate > 0 ? (std::to_string((long long)rate) + " lines/s").c_str() : "no rate limit");
    t0 = now_s();
    u64 seq = 0, lines = 0; bool have = true, over = false; u64 nev = 0;
    std::string phase = "streaming"; double s_read = NOT_YET, s_done = NOT_YET; const double t_prog = tw;
    auto snap = [&] {
        std::string o = "{\"title\":" + jstr("Real-time detection (stream)") + ",\"job\":\"s\",\"phase\":\"" + phase + "\",\"unit\":\"partitions\",\"elapsed\":" + jnum(now_s() - t0) +
            ",\"done\":0,\"total\":0,\"lines\":" + jint(lines);
        std::string ts, ow;
        for (int p = 0; p < PARTS; p++) { ts += 'd'; ow += (p ? "," : "") + std::to_string(own[p]); }
        o += ",\"tstate\":\"" + ts + "\",\"towner\":[" + ow + "],\"nodes\":[";
        for (size_t i = 0; i < D.size(); i++) {
            int np = 0; for (int p : own) np += p == (int)i;
            o += std::string(i ? "," : "") + "{\"name\":" + jstr(D[i].name) + ",\"state\":\"" + (D[i].alive ? "alive" : "dead") + "\",\"threads\":0,\"done\":" + jint(D[i].alerts) + ",\"busy\":" + jint((u64)std::max(0, D[i].pending)) +
                 ",\"lines\":" + jint(D[i].events) + ",\"info\":" + jstr(std::to_string(np) + " of 64 partitions; work done = alerts raised, in progress = open batches") + ",\"out\":" + jint(D[i].bytes) + ",\"answers\":" + jint(D[i].acks) + ",\"heard\":" + jnum(D[i].alive && D[i].pending > 0 ? now_s() - D[i].last_ack : -1) + "}";
        }
        std::vector<float> r(lat.end() - (long long)std::min<size_t>(lat.size(), 600), lat.end()); double p5 = 0;   // delay of the newest lines (one of 16 is measured)
        if (!r.empty()) { std::nth_element(r.begin(), r.begin() + (long long)(r.size() / 2), r.end()); p5 = r[r.size() / 2]; }
        int al = 0; for (auto& d : D) al += d.alive;
        o += "],\"delay_ms\":" + jnum(p5 * 1e3) + ",\"worst_ms\":" + jnum(worst * 1e3) + ",\"rate\":" + jnum(rate) + ",\"batches\":" + jint(seq) + ",\"open\":" + jint(open.size()) + ",\"events_sent\":" + jint(nev) + ",\"moved_parts\":" + jint(moved) + ",\"replayed\":" + jint(replayed) + ",\"steps\":[" +
             step_json("Connect detectors", t_prog - t0, 0, std::to_string(D.size()) + " detectors connected, " + std::to_string(al) + " still alive") + "," +
             step_json("Read and route lines", 0, s_read, jint(lines) + " lines, " + jint(nev) + " events to 64 partitions") + "," +
             step_json("Detect in memory", 0, s_done, jint(seq) + " batches sent, " + std::to_string(open.size()) + " open") + "," +
             step_json("Alert and report", alerts.empty() ? NOT_YET : 0, s_done, jint(alerts.size()) + " alerts") + "]";
        return o + "," + dash.tail() + "}";
    };
    auto fail = [&](std::unique_lock<std::mutex>& g, int di, const char* why) {  // mu is held
        Det& d = D[(size_t)di];
        if (!d.alive) return;
        d.alive = false; losses++; sock_abort(d.s); LG_CLOSESOCK(d.s); d.s = LG_BADSOCK;  // closing also wakes its receiver
        double tf = now_s(); if (t_fail < 0) t_fail = tf;
        std::vector<int> live;
        for (int i = 0; i < (int)D.size(); i++) if (D[(size_t)i].alive) live.push_back(i);
        if (live.empty()) { LOG("no detector left"); lg::quit_now(2); }
        // batches waiting for the lost node: its part is replayed below
        int np = 0; size_t ne = 0;
        std::vector<std::pair<int, std::string>> send;
        u64 rs = ++seq; Batch rb; rb.timed = false;
        for (int p = 0; p < PARTS; p++) if (own[p] == di) {
            own[p] = live[(size_t)(np++) % live.size()];
            Writer w; w.put(rs).put((u32)p).put((u8)plog[(size_t)p].has);
            if (plog[(size_t)p].has) w.s += plog[(size_t)p].state;
            w.s.append((const char*)plog[(size_t)p].ev.data(), plog[(size_t)p].ev.size() * sizeof(Ev));
            ne += plog[(size_t)p].ev.size();
            send.emplace_back(own[p], std::move(w.s)); rb.owe |= 1ULL << own[p]; rb.restores[own[p]]++;
        }
        moved += (u64)np; replayed += ne; recover_seq = rs;
        // the lost node never answers; the replay stands in for its share of the open batches
        for (auto& [q, b] : open) if (b.owe >> di & 1) { b.owe &= ~(1ULL << di); b.waits++; rb.deps.push_back(q); }
        open[rs] = std::move(rb);
        LOG("DETECTOR LOST: %s (%s); %d partitions move, %zu events replayed", d.name.c_str(), why, np, ne);
        dash.event(tf - t0, "bad", d.name + " lost (" + why + "), " + std::to_string(np) + " partitions move, " + std::to_string(ne) + " events replayed");
        for (auto& [q, w] : send) D[(size_t)q].pending++;
        g.unlock();
        for (auto& [q, w] : send) send_msg(D[(size_t)q].s, SM_RESTORE, w);
        g.lock();
    };
    std::vector<std::vector<Ev>> out(D.size());
    double last_data = now_s();
    while (have || !over) {
        // ---- collect one batch: at most bmax lines or `linger` seconds
        Batch b; u64 s = 0;
        for (auto& v : out) v.clear();
        double first = 0; std::vector<Ev> evs;
        while (b.dt.size() < bmax) {
            if (!have) {
                have = feed.next(ev, user);
                if (!have) {
                    if (!follow) { over = true; break; }
                    if (!b.dt.empty() && now_s() - first > linger) break;
                    if (idle_exit > 0 && now_s() - last_data > idle_exit) { over = true; break; }
                    if (b.dt.empty() && dash.due()) { std::lock_guard<std::mutex> g(mu); dash.publish(snap()); }
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    continue;
                }
                last_data = now_s();
            }
            double arr;
            if (rate > 0) {  // the line "arrives" at its scheduled time
                arr = t0 + (double)lines / rate;
                double n = now_s();
                if (arr > n) {
                    if (!b.dt.empty() && arr - first > linger) break;
                    if (arr - n > 0.002) std::this_thread::sleep_for(std::chrono::milliseconds(1)); else std::this_thread::yield();
                    continue;
                }
            } else arr = now_s();
            if (b.dt.empty()) { first = arr; b.t_first = arr; }
            else if (arr - first > linger && rate > 0) break;
            u32 idx = (u32)b.dt.size();
            b.dt.push_back((float)(arr - first));
            lines++; have = false; tot.count(ev);
            if (ev.cls < C_NONE) {
                evs.push_back({ev.ip, ev.minute, ev.ip, ev.weight, ev.cls, part_of(ev.ip), idx});
                if (ev.cls == C_SSH_FAIL) {
                    u64 uh = fnv1a(user.data(), user.size());
                    evs.push_back({uh, ev.minute, ev.ip, 1, 7, part_of(uh), idx});
                    if (!names.count(uh)) { std::lock_guard<std::mutex> g(mu); names[uh] = user; }
                }
            }
            if (maxl && lines >= maxl) { over = true; break; }
        }
        if (over) have = false;
        if (b.dt.empty()) break;
        // ---- hand it to the detectors
        std::unique_lock<std::mutex> g(mu);
        for (;;) {
            while (!dead_q.empty()) { int d = dead_q.back(); dead_q.pop_back(); fail(g, d, "connection lost"); }
            int full = -1;
            for (int i = 0; i < (int)D.size(); i++) if (D[(size_t)i].alive && D[(size_t)i].pending >= window) full = i;
            for (int i = 0; i < (int)D.size(); i++) if (D[(size_t)i].alive && D[(size_t)i].pending > 0 && now_s() - D[(size_t)i].last_ack > ack_to) { fail(g, i, "no answer"); full = 0; }
            if (full < 0) break;
            cv.wait_for(g, std::chrono::milliseconds(20));
        }
        s = ++seq; nev += evs.size();
        for (auto& e : evs) { out[(size_t)own[e.part]].push_back(e); plog[e.part].ev.push_back(e); }
        for (auto& p : plog) if (p.marks.empty() ? !p.ev.empty() : p.marks.back().second != p.ev.size()) p.marks.emplace_back(s, p.ev.size());
        std::vector<std::pair<int, std::string>> send;
        for (int i = 0; i < (int)D.size(); i++) {
            Det& d = D[(size_t)i];
            if (!d.alive || out[(size_t)i].empty()) continue;
            u32 sn = PARTS;
            if (snap_every > 0 && (s + (u64)i) % (u64)snap_every == 0)
                for (int k = 0; k < PARTS; k++) { int p = (d.next_snap + k) % PARTS; if (own[p] == i) { sn = (u32)p; d.next_snap = p + 1; break; } }
            Writer w; w.put(s).put(sn);
            w.s.append((const char*)out[(size_t)i].data(), out[(size_t)i].size() * sizeof(Ev));
            if (d.pending == 0) d.last_ack = now_s();
            d.pending++; d.events += out[(size_t)i].size(); d.bytes += w.s.size(); b.owe |= 1ULL << i;
            send.emplace_back(i, std::move(w.s));
        }
        if (b.owe) open[s] = std::move(b);
        if (dash.due()) dash.publish(snap());
        g.unlock();
        for (auto& [i, w] : send) send_msg(D[(size_t)i].s, SM_BATCH, w);  // a failed send shows up as a closed connection
    }
    s_read = now_s() - t0;
    {   // ---- drain
        std::unique_lock<std::mutex> g(mu);
        for (;;) {
            while (!dead_q.empty()) { int d = dead_q.back(); dead_q.pop_back(); fail(g, d, "connection lost"); }
            int p = 0;
            for (int i = 0; i < (int)D.size(); i++) if (D[(size_t)i].alive) { p += D[(size_t)i].pending; if (D[(size_t)i].pending > 0 && now_s() - D[(size_t)i].last_ack > ack_to) fail(g, i, "no answer"); }
            if (p == 0) break;
            cv.wait_for(g, std::chrono::milliseconds(20));
        }
    }
    double tt = now_s() - t0;
    phase = "done"; s_done = tt;
    { std::lock_guard<std::mutex> g(mu); dash.event(tt, "good", "Stream finished: " + std::to_string(alerts.size()) + " alerts"); if (dash.on()) dash.publish(snap()); }
    for (auto& d : D) { if (d.alive) send_msg(d.s, SM_BYE, ""); }
    for (auto& d : D) { d.rx.join(); if (d.s != LG_BADSOCK) LG_CLOSESOCK(d.s); }
    size_t na = alerts.size();
    write_file(a.get("--out", "stream_report.txt"), siem_report(tot, alerts));
    double p50 = pct(lat, .5), p95 = pct(lat, .95), p99 = pct(lat, .99), a50 = pct(alat, .5), a99 = pct(alat, .99);
    std::string js = "{\"prog\":\"stream\",\"detectors\":" + jint(D.size()) + ",\"lines\":" + jint(lines) + ",\"events\":" + jint(nev) + ",\"alerts\":" + jint(na) + ",\"rate_asked\":" + jnum(rate) +
        ",\"t_total\":" + jnum(tt) + ",\"lines_per_s\":" + jnum((double)lines / tt) + ",\"lat_p50_ms\":" + jnum(p50 * 1e3) + ",\"lat_p95_ms\":" + jnum(p95 * 1e3) + ",\"lat_p99_ms\":" + jnum(p99 * 1e3) +
        ",\"lat_max_ms\":" + jnum(worst * 1e3) + ",\"alert_p50_ms\":" + jnum(a50 * 1e3) + ",\"alert_p99_ms\":" + jnum(a99 * 1e3) + ",\"losses\":" + jint((u64)losses) + ",\"partitions_moved\":" + jint(moved) +
        ",\"events_replayed\":" + jint(replayed) + ",\"duplicate_alerts\":" + jint(dup) + ",\"t_recover_ms\":" + jnum(t_recovered > 0 ? (t_recovered - t_fail) * 1e3 : -1) + "}";
    printf("%s\n", js.c_str()); fflush(stdout);
    if (!a.get("--json", "").empty()) write_file(a.get("--json", ""), js + "\n");
    dash.linger(a.dbl("--http-linger", 0));
    return 0;
}

int main(int argc, char** argv) {
    Args a(argc, argv);
    std::string role = argc > 1 ? argv[1] : "";
    try {
        if (role == "detector") return run_detector(a);
        if (role == "agent") return run_agent(a);
    } catch (std::exception& e) { fprintf(stderr, "error: %s\n", e.what()); return 1; }
    fprintf(stderr, "usage: lg_stream detector|agent ... (see the top of src/stream.cpp)\n");
    return 1;
}
