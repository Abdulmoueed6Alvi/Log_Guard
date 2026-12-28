// LogGuard multi-source detection core, shared by lg_mr (batch, MapReduce) and
// lg_stream (real time).
//
// Input lines, recognised line by line:
//   1. sshd with ISO-8601 time      2026-11-01T00:00:00Z srv07 sshd[1]: Failed password for ...
//   2. sshd in classic syslog form  Dec 10 06:55:46 host sshd[1]: ...      (has no year)
//   3. web access log, combined     1.2.3.4 - - [01/Nov/2026:00:00:00 +0000] "GET / HTTP/1.1" 200 ...
//
// Rules (all time windows use the time written in the log):
//   BRUTE_SSH    one address: >= 20 failed SSH logins in 10 minutes
//   SLOW_SSH     one address: >= 40 failed SSH logins in 24 hours, in >= 8 different hours,
//                before BRUTE_SSH fired (attacker staying under the 10-minute limit)
//   BOTNET       one username: >= 30 different addresses fail in one clock hour and that is more
//                than 3 times the username's own hourly mean over the previous 24 hours
//   WEB_LOGIN    one address: >= 20 answers 401/403 in 10 minutes
//   WEB_SCAN     one address: >= 60 answers 404 in 10 minutes
//   WEB_INJECT   one address: >= 3 requests with an SQL-injection, XSS or path-traversal pattern
//   LOGIN_AFTER  an accepted SSH login from an address after BRUTE_SSH or SLOW_SSH (CRITICAL)
//   MULTI_VECTOR one address with both an SSH rule and a web rule
//
// All rules but BOTNET need the events of one ADDRESS together; BOTNET needs
// the events of one USERNAME together.  A split of the log by position gives
// neither, hence the shuffle in lg_mr and the keyed routing in lg_stream.
#pragma once
#include <functional>
#include "common.hpp"

namespace sg {
typedef uint16_t u16;
using namespace lg;

enum Cls : u8 { C_SSH_FAIL = 0, C_SSH_OK, C_WEB_AUTH, C_WEB_404, C_WEB_INJ, C_NONE, C_MALFORMED };
enum Rule : u8 { R_BRUTE = 0, R_SLOW, R_BOTNET, R_WEBLOGIN, R_WEBSCAN, R_WEBINJ, R_LOGIN, R_MULTI, N_RULES };
inline const char* rule_name(int r) {
    static const char* n[] = {"BRUTE_SSH", "SLOW_SSH", "BOTNET", "WEB_LOGIN", "WEB_SCAN", "WEB_INJECT", "LOGIN_AFTER", "MULTI_VECTOR"};
    return n[r];
}
inline const char* rule_sev(int r) { return r == R_LOGIN ? "CRITICAL" : r == R_SLOW || r == R_WEBSCAN ? "MEDIUM" : "HIGH"; }

struct SEvent {
    u8 cls = C_MALFORMED; bool web = false;
    u16 weight = 1;             // "message repeated N times"
    u32 minute = 0, ip = 0, ulen = 0;
    const char* user = nullptr; // SSH only, points into the line
};

// Classic syslog lines carry no year: months >= first_month belong to `year`,
// earlier months to the next year (the log may run over New Year).
struct ParseCtx { int year = 2026; int first_month = 1; bool repeats = true; };

inline int month_no(const char* p) {
    static const char* M = "JanFebMarAprMayJunJulAugSepOctNovDec";
    for (int i = 0; i < 12; i++) if (!memcmp(p, M + 3 * i, 3)) return i + 1;
    return 0;
}
inline const char* find_lit(const char* p, const char* e, const char* lit, size_t n) {
    while (e - p >= (long long)n) {
        p = (const char*)memchr(p, lit[0], (size_t)(e - p) - n + 1);
        if (!p) return nullptr;
        if (!memcmp(p, lit, n)) return p;
        p++;
    }
    return nullptr;
}
inline const char* rfind_from(const char* s, const char* e) {  // last " from ": a username may contain spaces
    for (const char* p = e - 6; p >= s; p--) if (*p == ' ' && !memcmp(p, " from ", 6)) return p;
    return nullptr;
}

inline void parse_sshd(const char* p, const char* e, const ParseCtx& cx, SEvent& ev) {
    ev.cls = C_NONE;
    if (cx.repeats && starts(p, e, "message repeated ")) {
        const char* q = p + 17;
        u32 n = 0;
        while (q < e && isdig(*q) && n < 60000) n = n * 10 + (u32)(*q++ - '0');
        if (!starts(q, e, " times: [ ")) return;
        ev.weight = (u16)std::max<u32>(1, n);
        p = q + 10;
        if (e > p && e[-1] == ']') e--;
    }
    bool ok = false;
    if (starts(p, e, "Failed password for ")) p += 20;
    else if (starts(p, e, "Accepted password for ")) { p += 22; ok = true; }
    else if (starts(p, e, "Accepted publickey for ")) { p += 23; ok = true; }
    else return;
    if (!ok && starts(p, e, "invalid user ")) p += 13;
    const char* f = rfind_from(p, e);
    if (!f) { ev.cls = C_MALFORMED; return; }
    ev.user = p; ev.ulen = (u32)(f - p);
    const char* q = f + 6;
    if (!parse_ip(q, e, ev.ip)) { ev.cls = C_MALFORMED; return; }
    ev.cls = ok ? C_SSH_OK : C_SSH_FAIL;
}

// Attack patterns, tested on the lower-cased request path (also %-encoded forms).
inline bool looks_injected(const char* s, const char* e) {
    char b[512];
    size_t n = std::min<size_t>((size_t)(e - s), sizeof b - 1);
    bool special = false;
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        special |= c == '%' || c == '\'' || c == '<' || c == '.' || c == '+';
        b[i] = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
    }
    if (!special) return false;
    b[n] = 0;
    static const char* pat[] = {"../", "..%2f", "%2e%2e", "/etc/passwd", "union+select", "union%20select", "'+or+", "%27+or+",
                                "%27%20or%20", "<script", "%3cscript", "sleep(", "information_schema"};
    for (auto p : pat) if (strstr(b, p)) return true;
    return false;
}

inline SEvent parse_any(const char* s, const char* e, const ParseCtx& cx) {
    SEvent ev;
    size_t n = (size_t)(e - s);
    if (n < 24) return ev;
    if (s[4] == '-' && s[7] == '-' && s[10] == 'T') {  // 1. ISO time
        static const int dig[] = {0, 1, 2, 3, 5, 6, 8, 9, 11, 12, 14, 15};
        for (int i : dig) if (!isdig(s[i])) return ev;
        int mo = d2(s + 5), d = d2(s + 8), h = d2(s + 11), mi = d2(s + 14);
        if (mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59) return ev;
        ev.minute = (u32)(days_from_civil(d2(s) * 100 + d2(s + 2), (unsigned)mo, (unsigned)d) * 1440 + h * 60 + mi);
        const char* q = (const char*)memchr(s + 20, ']', n - 20);
        if (!q || e - q < 3 || q[1] != ':') return ev;
        parse_sshd(q + 3, e, cx, ev);
        return ev;
    }
    if (s[0] >= 'A' && s[0] <= 'S' && s[3] == ' ' && s[6] == ' ' && s[9] == ':') {  // 2. syslog time
        int mo = month_no(s);
        if (!mo || !isdig(s[5]) || !isdig(s[7]) || !isdig(s[8]) || !isdig(s[10]) || !isdig(s[11])) return ev;
        int d = (s[4] == ' ' ? 0 : (s[4] - '0') * 10) + (s[5] - '0'), h = d2(s + 7), mi = d2(s + 10);
        if (d < 1 || d > 31 || h > 23 || mi > 59) return ev;
        ev.minute = (u32)(days_from_civil(cx.year + (mo < cx.first_month), (unsigned)mo, (unsigned)d) * 1440 + h * 60 + mi);
        const char* q = find_lit(s + 16, e, "]: ", 3);
        if (!q) { ev.cls = C_NONE; return ev; }
        parse_sshd(q + 3, e, cx, ev);
        return ev;
    }
    // 3. web access log
    const char* p = s;
    if (!parse_ip(p, e, ev.ip)) return ev;
    const char* b = (const char*)memchr(p, '[', (size_t)(e - p));
    if (!b || e - b < 30 || b[3] != '/' || b[7] != '/' || b[12] != ':') return ev;
    int mo = month_no(b + 4);
    if (!mo || !isdig(b[1]) || !isdig(b[2])) return ev;
    for (int i : {8, 9, 10, 11, 13, 14, 16, 17}) if (!isdig(b[i])) return ev;
    ev.minute = (u32)(days_from_civil(d2(b + 8) * 100 + d2(b + 10), (unsigned)mo, (unsigned)d2(b + 1)) * 1440 + d2(b + 13) * 60 + d2(b + 16));
    const char* r0 = (const char*)memchr(b + 20, '"', (size_t)(e - b - 20));
    if (!r0) return ev;
    const char* r1 = find_lit(r0 + 1, e, "\" ", 2);
    if (!r1 || e - r1 < 5 || !isdig(r1[2]) || !isdig(r1[3]) || !isdig(r1[4])) return ev;
    int st = (r1[2] - '0') * 100 + d2(r1 + 3);
    ev.web = true;
    ev.cls = looks_injected(r0 + 1, r1) ? C_WEB_INJ : (st == 401 || st == 403) ? C_WEB_AUTH : st == 404 ? C_WEB_404 : C_NONE;
    return ev;
}

// ------------------------------------------------------------ detector state
struct Alert { u8 rule = 0; u32 minute = 0; u64 key = 0; u64 n = 0; std::string name; };

// Fed with (class, minute, count) in time order.  The batch job feeds counts
// per minute, the stream feeds single events; the rules look at whole minutes
// only, so both raise the same alerts with the same minute.
struct IpState {
    struct Win {
        u32 m[10] = {}, c[10] = {};
        u32 add(u32 minute, u32 n) {
            u32 i = minute % 10;
            if (m[i] != minute) { m[i] = minute; c[i] = 0; }
            c[i] += n;
            u32 s = 0;
            for (int k = 0; k < 10; k++) if (m[k] + 10 > minute) s += c[k];
            return s;
        }
    };
    Win ssh, auth, nf;
    u32 hr[24] = {}, hc[24] = {};
    u32 first[N_RULES] = {};      // minute of the alert, 0 = not raised
    u32 last_ok = 0;
    u32 inj = 0;
    u64 fails = 0, oks = 0, web = 0;

    template <class F> void raise(int r, u32 minute, u64 n, F& emit) {
        if (first[r]) return;
        first[r] = minute;
        emit(r, minute, n);
        if (r <= R_SLOW && last_ok == minute) raise(R_LOGIN, minute, oks, emit);
        bool s = first[R_BRUTE] || first[R_SLOW], w = first[R_WEBLOGIN] || first[R_WEBSCAN] || first[R_WEBINJ];
        if (s && w) raise(R_MULTI, minute, fails + web, emit);
    }
    template <class F> void on(u8 cls, u32 minute, u32 n, F& emit) {
        switch (cls) {
        case C_SSH_FAIL: {
            fails += n;
            u32 s = ssh.add(minute, n);
            if (s >= 20) raise(R_BRUTE, minute, s, emit);
            if (!first[R_SLOW] && !(first[R_BRUTE] && first[R_BRUTE] < minute)) {
                u32 h = minute / 60, i = h % 24;
                if (hr[i] != h) { hr[i] = h; hc[i] = 0; }
                hc[i] += n;
                u32 sum = 0, hours = 0;
                for (int k = 0; k < 24; k++) if (hr[k] + 24 > h && hc[k]) { sum += hc[k]; hours++; }
                if (sum >= 40 && hours >= 8) raise(R_SLOW, minute, sum, emit);
            }
            break;
        }
        case C_SSH_OK:
            oks += n; last_ok = minute;
            if (first[R_BRUTE] || first[R_SLOW]) raise(R_LOGIN, minute, oks, emit);
            break;
        case C_WEB_AUTH: { web += n; u32 s = auth.add(minute, n); if (s >= 20) raise(R_WEBLOGIN, minute, s, emit); break; }
        case C_WEB_404: { web += n; u32 s = nf.add(minute, n); if (s >= 60) raise(R_WEBSCAN, minute, s, emit); break; }
        case C_WEB_INJ: web += n; inj += n; if (inj >= 3) raise(R_WEBINJ, minute, inj, emit); break;
        default: break;
        }
    }
};

// Fed with (hour, address) in hour order.  h0 = first hour of the whole log.
struct UserState {
    u32 cur = 0, last_alert = 0;
    u32 hr[25] = {}, hc[25] = {};
    std::vector<u32> ips;  // different addresses in the current hour, sorted
    template <class F> void on(u32 hour, u32 ip, u32 h0, F& emit) {
        if (hour < cur) hour = cur;
        if (hour != cur) { cur = hour; ips.clear(); }
        auto it = std::lower_bound(ips.begin(), ips.end(), ip);
        if (it != ips.end() && *it == ip) return;
        ips.insert(it, ip);
        u32 d = (u32)ips.size(), i = hour % 25;
        hr[i] = hour; hc[i] = d;
        if (d < 30 || hour <= h0 || (last_alert && hour < last_alert + 24)) return;
        u32 hist = std::min<u32>(24, hour - h0);
        u64 sum = 0;
        for (int k = 0; k < 25; k++) if (hr[k] != hour && hr[k] + 24 >= hour) sum += hc[k];
        if ((u64)d * hist > 3 * sum) { last_alert = hour; emit(hour, d); }
    }
};

// ------------------------------------------------------------------- report
struct Totals {
    u64 lines = 0, ssh_fail = 0, ssh_ok = 0, web = 0, other = 0, malformed = 0;
    u32 first_hour = 0xFFFFFFFFu;
    void add(const Totals& o) {
        lines += o.lines; ssh_fail += o.ssh_fail; ssh_ok += o.ssh_ok; web += o.web; other += o.other; malformed += o.malformed;
        first_hour = std::min(first_hour, o.first_hour);
    }
    void count(const SEvent& ev) {
        lines++;
        if (ev.cls == C_MALFORMED) { malformed++; return; }
        first_hour = std::min(first_hour, ev.minute / 60);
        if (ev.cls == C_SSH_FAIL) ssh_fail += ev.weight;
        else if (ev.cls == C_SSH_OK) ssh_ok += ev.weight;
        else if (ev.web) web++;
        else other++;
    }
};
inline std::string alert_subject(const Alert& a) { return a.rule == R_BOTNET ? a.name : ip_to_str((u32)a.key); }
inline std::string alert_key(const Alert& a) { return std::string(rule_name(a.rule)) + "|" + alert_subject(a) + "|" + minute_to_iso(a.minute); }

inline std::string siem_report(const Totals& t, std::vector<Alert>& al) {
    std::sort(al.begin(), al.end(), [](const Alert& x, const Alert& y) {
        if (x.rule != y.rule) return x.rule < y.rule;
        if (x.name != y.name) return x.name < y.name;
        return x.key != y.key ? x.key < y.key : x.minute < y.minute;
    });
    u64 c[N_RULES] = {};
    for (auto& a : al) c[a.rule]++;
    char b[256];
    std::string o = "LOGGUARD-SIEM v1\n";
    snprintf(b, sizeof b, "lines=%llu ssh_failed=%llu ssh_accepted=%llu web_requests=%llu other=%llu malformed=%llu\n", (unsigned long long)t.lines,
             (unsigned long long)t.ssh_fail, (unsigned long long)t.ssh_ok, (unsigned long long)t.web, (unsigned long long)t.other, (unsigned long long)t.malformed);
    o += b;
    o += "alerts";
    for (int r = 0; r < N_RULES; r++) o += std::string(" ") + rule_name(r) + "=" + std::to_string(c[r]);
    o += "\n[ALERTS] rule|subject|first_alert|severity|count\n";
    for (auto& a : al) o += alert_key(a) + "|" + rule_sev(a.rule) + "|" + std::to_string(a.n) + "\n";
    return o;
}

// (user, hour, address) triple used by the BOTNET rule
struct UTri { u64 uh; u32 hour, ip; bool operator<(const UTri& o) const { return uh != o.uh ? uh < o.uh : hour != o.hour ? hour < o.hour : ip < o.ip; } bool operator==(const UTri& o) const { return uh == o.uh && hour == o.hour && ip == o.ip; } };
inline u64 utri_key(u64 uh, u32 hour, u32 ip) { u64 k = mix64(uh ^ mix64(((u64)hour << 32 | ip) + 0x9e3779b97f4a7c15ULL)); return k == ~0ULL ? k - 1 : k; }
inline u64 ip_key(u32 ip, u32 minute, u8 cls) { return (u64)ip << 32 | (u64)minute << 3 | cls; }

// Detection over sorted, combined data of one partition.
inline void detect_ips(const std::vector<std::pair<u64, u32>>& a, std::vector<Alert>& out) {
    for (size_t i = 0; i < a.size();) {
        u32 ip = (u32)(a[i].first >> 32);
        IpState st;
        auto emit = [&](int r, u32 m, u64 n) { out.push_back({(u8)r, m, ip, n, ""}); };
        for (; i < a.size() && (u32)(a[i].first >> 32) == ip; i++) {
            u32 lo = (u32)a[i].first;
            st.on((u8)(lo & 7), lo >> 3, a[i].second, emit);
        }
    }
}
template <class NameOf>
inline void detect_users(const std::vector<UTri>& u, u32 h0, NameOf name_of, std::vector<Alert>& out) {
    for (size_t i = 0; i < u.size();) {
        u64 uh = u[i].uh;
        UserState st;
        // number of different addresses in the alert hour = size of its run
        auto emit = [&](u32 h, u32) {
            UTri lo{uh, h, 0}, hi{uh, h + 1, 0};
            u64 n = (u64)(std::lower_bound(u.begin(), u.end(), hi) - std::lower_bound(u.begin(), u.end(), lo));
            out.push_back({R_BOTNET, h * 60, uh, n, name_of(uh)});
        };
        for (; i < u.size() && u[i].uh == uh; i++) st.on(u[i].hour, u[i].ip, h0, emit);
    }
}
}  // namespace sg
