// LogGuard - common definitions shared by all programs.
// Parsing, mergeable aggregates (a commutative monoid), serialisation and
// the final detection/report step.  Every program (sequential, OpenMP,
// distributed) uses the SAME semantics, so their reports must be identical.
#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef LG_PARALLEL_SORT
#include <parallel/algorithm>
#endif

namespace lg {
using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using i64 = std::int64_t;

// ---------------------------------------------------------------- constants
constexpr size_t MAX_LINE = 4096;    // longest accepted log line (bytes)
constexpr u32 WINDOW_MIN = 10;       // sliding detection window (minutes)
constexpr u32 THRESHOLD = 20;        // failures inside window => brute force
constexpr u64 SPRAY_USERS = 200;     // distinct usernames => "SPRAY" tag
constexpr int TOP_K = 20;

// ---------------------------------------------------------------- utilities
inline double now_s() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}
inline u64 mix64(u64 x) {  // murmur3 finaliser
    x ^= x >> 33; x *= 0xff51afd7ed558ccdULL;
    x ^= x >> 33; x *= 0xc4ceb9fe1a85ec53ULL;
    x ^= x >> 33; return x;
}
inline u64 fnv1a(const char* s, size_t n) {
    u64 h = 1469598103934665603ULL;
    for (size_t i = 0; i < n; i++) { h ^= (u8)s[i]; h *= 1099511628211ULL; }
    return h;
}
// Howard Hinnant's civil-date algorithms (proleptic Gregorian).
inline i64 days_from_civil(i64 y, unsigned m, unsigned d) {
    y -= m <= 2;
    const i64 era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (i64)doe - 719468;
}
inline void civil_from_days(i64 z, int& y, unsigned& m, unsigned& d) {
    z += 719468;
    const i64 era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = (unsigned)(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const i64 yy = (i64)yoe + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp < 10 ? mp + 3 : mp - 9;
    y = (int)(yy + (m <= 2));
}
inline std::string minute_to_iso(u32 minute) {
    int y; unsigned m, d;
    civil_from_days(minute / 1440, y, m, d);
    unsigned rem = minute % 1440;
    char b[40];
    snprintf(b, sizeof b, "%04d-%02u-%02uT%02u:%02u", y, m, d, rem / 60, rem % 60);
    return b;
}
inline std::string ip_to_str(u32 ip) {
    char b[20];
    snprintf(b, sizeof b, "%u.%u.%u.%u", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255);
    return b;
}

// ------------------------------------------------- open-addressing hash map
// Linear probing, power-of-two capacity, key ~0 reserved as "empty".
template <class V>
struct FlatMap {
    static constexpr u64 EMPTY = ~0ULL;
    std::vector<u64> keys;
    std::vector<V> vals;
    size_t count = 0, mask = 0;
    explicit FlatMap(size_t cap = 64) { init(cap); }
    void init(size_t cap) {
        size_t c = 16;
        while (c < cap * 2) c <<= 1;
        keys.assign(c, EMPTY);
        vals.assign(c, V{});
        mask = c - 1;
        count = 0;
    }
    // Ensure n keys fit without growing.  Merging table B into a SMALLER table
    // A that uses the same hash function, iterating B in slot order, creates
    // long linear-probing clusters (quadratic behaviour).  Reserving A to at
    // least B's capacity first removes the pathology.
    void reserve(size_t n) { while (n * 10 > keys.size() * 7) grow(); }
    // Empty the map but keep its capacity (reused thread-local maps, no regrowth).
    void clear_keep() {
        if (count)
            for (size_t i = 0; i < keys.size(); i++)
                if (keys[i] != EMPTY) { keys[i] = EMPTY; vals[i] = V{}; }
        count = 0;
    }
    void clear_free() { std::vector<u64>().swap(keys); std::vector<V>().swap(vals); count = 0; init(16); }
    V& operator[](u64 k) {
        if ((count + 1) * 10 > keys.size() * 7) grow();
        size_t i = mix64(k) & mask;
        for (;;) {
            if (keys[i] == k) return vals[i];
            if (keys[i] == EMPTY) { keys[i] = k; count++; return vals[i]; }
            i = (i + 1) & mask;
        }
    }
    const V* find(u64 k) const {
        size_t i = mix64(k) & mask;
        for (;;) {
            if (keys[i] == k) return &vals[i];
            if (keys[i] == EMPTY) return nullptr;
            i = (i + 1) & mask;
        }
    }
    void grow() {
        std::vector<u64> ok; std::vector<V> ov;
        ok.swap(keys); ov.swap(vals);
        size_t c = ok.size() * 2;
        keys.assign(c, EMPTY); vals.assign(c, V{});
        mask = c - 1;
        for (size_t j = 0; j < ok.size(); j++) {
            if (ok[j] == EMPTY) continue;
            size_t i = mix64(ok[j]) & mask;
            while (keys[i] != EMPTY) i = (i + 1) & mask;
            keys[i] = ok[j]; vals[i] = std::move(ov[j]);
        }
    }
    template <class F> void for_each(F f) const {
        for (size_t i = 0; i < keys.size(); i++) if (keys[i] != EMPTY) f(keys[i], vals[i]);
    }
    size_t size() const { return count; }
};

// ------------------------------------------------------------------ parsing
enum Kind : u8 { K_MALFORMED = 0, K_IGNORED, K_FAIL, K_FAIL_INVALID, K_SUCCESS };
struct Event {
    Kind kind = K_MALFORMED;
    u32 minute = 0, ip = 0, ulen = 0;
    const char* user = nullptr;
};
inline bool isdig(char c) { return c >= '0' && c <= '9'; }
inline int d2(const char* p) { return (p[0] - '0') * 10 + (p[1] - '0'); }
template <size_t N>
inline bool starts(const char* p, const char* e, const char (&lit)[N]) {
    return (size_t)(e - p) >= N - 1 && memcmp(p, lit, N - 1) == 0;
}
inline bool parse_ip(const char*& p, const char* e, u32& ip) {
    u32 r = 0;
    for (int k = 0; k < 4; k++) {
        u32 v = 0; int n = 0;
        while (p < e && isdig(*p) && n < 4) { v = v * 10 + (u32)(*p - '0'); p++; n++; }
        if (n == 0 || n > 3 || v > 255) return false;
        r = (r << 8) | v;
        if (k < 3) { if (p >= e || *p != '.') return false; p++; }
    }
    if (p < e && *p != ' ') return false;
    ip = r;
    return true;
}
// Line format (OpenSSH syslog style with ISO-8601 UTC timestamp):
// 2026-11-01T00:00:00Z srv07 sshd[48213]: Failed password for root from 45.12.3.77 port 51022 ssh2
inline Event parse_line(const char* s, const char* e) {
    Event ev;
    if (e - s < 24) return ev;
    if (s[4] != '-' || s[7] != '-' || s[10] != 'T' || s[13] != ':' || s[16] != ':' || s[19] != 'Z') return ev;
    static const int dig[] = {0, 1, 2, 3, 5, 6, 8, 9, 11, 12, 14, 15, 17, 18};
    for (int i : dig) if (!isdig(s[i])) return ev;
    int y = d2(s) * 100 + d2(s + 2), mo = d2(s + 5), d = d2(s + 8), h = d2(s + 11), mi = d2(s + 14);
    if (mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59) return ev;
    ev.minute = (u32)(days_from_civil(y, (unsigned)mo, (unsigned)d) * 1440 + h * 60 + mi);
    const char* q = (const char*)memchr(s + 20, ']', (size_t)(e - (s + 20)));
    if (!q || e - q < 3 || q[1] != ':' || q[2] != ' ') return ev;
    const char* p = q + 3;
    bool inval = false, succ = false;
    if (starts(p, e, "Failed password for invalid user ")) { p += 33; inval = true; }
    else if (starts(p, e, "Failed password for ")) { p += 20; }
    else if (starts(p, e, "Accepted password for ")) { p += 22; succ = true; }
    else if (starts(p, e, "Accepted publickey for ")) { p += 23; succ = true; }
    else { ev.kind = K_IGNORED; return ev; }
    const char* u = p;
    while (p < e && *p != ' ') p++;
    if (p == u || !starts(p, e, " from ")) return ev;  // malformed
    ev.user = u; ev.ulen = (u32)(p - u);
    p += 6;
    if (!parse_ip(p, e, ev.ip)) return ev;
    ev.kind = succ ? K_SUCCESS : (inval ? K_FAIL_INVALID : K_FAIL);
    return ev;
}

// --------------------------------------------------------------- aggregates
struct IpStat {
    u64 fails = 0, invalid = 0, success = 0;
    u32 first_min = 0xFFFFFFFFu, last_min = 0, last_success = 0;  // last_success = minute+1, 0 = never
    u32 pad = 0;
};
struct UserStat { u64 fails = 0, success = 0; std::string name; };
struct HourStat { u64 fails = 0, success = 0; };

inline u64 pair_key(u64 user_hash, u32 ip) {
    u64 k = mix64(user_hash ^ mix64((u64)ip + 0x9e3779b97f4a7c15ULL));
    return k == ~0ULL ? k - 1 : k;
}

// All members are mergeable by addition / min / max / set-union, so the
// merge is associative and commutative: any partition of the input, merged
// in any order, gives exactly the same aggregate as a sequential pass.
// Set LG_MERGE_NO_RESERVE=1 to reproduce the pre-fix merge behaviour (Part 2 evidence).
inline bool merge_no_reserve() {
    static const bool v = [] { const char* e = getenv("LG_MERGE_NO_RESERVE"); return e && *e == '1'; }();
    return v;
}

struct alignas(64) Agg {
    u64 lines = 0, parsed = 0, ignored = 0, malformed = 0, fails = 0, invalid = 0, success = 0;
    FlatMap<IpStat> ip{1024};
    FlatMap<u32> ipmin{1024};    // (ip<<32 | minute) -> failures in that minute
    FlatMap<u32> pairs{1024};    // hash(user, ip)     -> ip   (distinct users per ip)
    FlatMap<UserStat> user{256}; // hash(user)         -> counts + name
    FlatMap<HourStat> hour{64};  // minute/60          -> counts

    void add_event(const Event& ev) {
        lines++;
        if (ev.kind == K_MALFORMED) { malformed++; return; }
        if (ev.kind == K_IGNORED) { ignored++; return; }
        parsed++;
        IpStat& st = ip[ev.ip];
        st.first_min = std::min(st.first_min, ev.minute);
        st.last_min = std::max(st.last_min, ev.minute);
        HourStat& hs = hour[ev.minute / 60];
        u64 uh = fnv1a(ev.user, ev.ulen);
        UserStat& us = user[uh];
        if (us.name.empty()) us.name.assign(ev.user, ev.ulen);
        pairs[pair_key(uh, ev.ip)] = ev.ip;
        if (ev.kind == K_SUCCESS) {
            success++; st.success++; hs.success++; us.success++;
            st.last_success = std::max(st.last_success, ev.minute + 1);
        } else {
            fails++; st.fails++; hs.fails++; us.fails++;
            if (ev.kind == K_FAIL_INVALID) { invalid++; st.invalid++; }
            ipmin[((u64)ev.ip << 32) | ev.minute]++;
        }
    }
    void add_line(const char* s, const char* e) { add_event(parse_line(s, e)); }

    static void merge_ip(IpStat& a, const IpStat& b) {
        a.fails += b.fails; a.invalid += b.invalid; a.success += b.success;
        a.first_min = std::min(a.first_min, b.first_min);
        a.last_min = std::max(a.last_min, b.last_min);
        a.last_success = std::max(a.last_success, b.last_success);
    }
    void merge(const Agg& o) {
        if (!merge_no_reserve()) {
            ip.reserve(ip.size() + o.ip.size()); ipmin.reserve(ipmin.size() + o.ipmin.size());
            pairs.reserve(pairs.size() + o.pairs.size()); user.reserve(user.size() + o.user.size());
        }
        lines += o.lines; parsed += o.parsed; ignored += o.ignored; malformed += o.malformed;
        fails += o.fails; invalid += o.invalid; success += o.success;
        o.ip.for_each([&](u64 k, const IpStat& v) { merge_ip(ip[k], v); });
        o.ipmin.for_each([&](u64 k, u32 v) { ipmin[k] += v; });
        o.pairs.for_each([&](u64 k, u32 v) { pairs[k] = v; });
        o.user.for_each([&](u64 k, const UserStat& v) {
            UserStat& u = user[k]; u.fails += v.fails; u.success += v.success;
            if (u.name.empty()) u.name = v.name;
        });
        o.hour.for_each([&](u64 k, const HourStat& v) { HourStat& h = hour[k]; h.fails += v.fails; h.success += v.success; });
    }
    void free_all() { *this = Agg(); }
    void reset() {
        lines = parsed = ignored = malformed = fails = invalid = success = 0;
        ip.clear_keep(); ipmin.clear_keep(); pairs.clear_keep(); user.clear_keep(); hour.clear_keep();
    }

    // ---------------- binary serialisation (little-endian hosts only) ----
    template <class T> static void put(std::string& o, const T& v) { o.append((const char*)&v, sizeof(T)); }
    void serialize(std::string& o) const {
        o.clear();
        o.reserve(64 + ip.size() * 40 + (ipmin.size() + pairs.size()) * 12 + user.size() * 40 + hour.size() * 24);
        put(o, (u32)0x4C474131);  // "LGA1"
        for (u64 c : {lines, parsed, ignored, malformed, fails, invalid, success}) put(o, c);
        put(o, (u64)ip.size());    ip.for_each([&](u64 k, const IpStat& v) { put(o, k); put(o, v); });
        put(o, (u64)ipmin.size()); ipmin.for_each([&](u64 k, u32 v) { put(o, k); put(o, v); });
        put(o, (u64)pairs.size()); pairs.for_each([&](u64 k, u32 v) { put(o, k); put(o, v); });
        put(o, (u64)user.size());
        user.for_each([&](u64 k, const UserStat& v) {
            put(o, k); put(o, v.fails); put(o, v.success); put(o, (u32)v.name.size()); o.append(v.name);
        });
        put(o, (u64)hour.size()); hour.for_each([&](u64 k, const HourStat& v) { put(o, k); put(o, v); });
    }
    struct Reader {
        const char* p; const char* e;
        template <class T> T get() {
            if ((size_t)(e - p) < sizeof(T)) throw std::runtime_error("truncated aggregate blob");
            T v; memcpy(&v, p, sizeof(T)); p += sizeof(T); return v;
        }
        u64 var() {
            u64 v = 0; int s = 0;
            for (;;) {
                if (p >= e || s > 63) throw std::runtime_error("bad varint");
                u8 b = (u8)*p++;
                v |= (u64)(b & 0x7F) << s;
                if (!(b & 0x80)) return v;
                s += 7;
            }
        }
    };
    static void putv(std::string& o, u64 v) {
        while (v >= 0x80) { o += (char)(u8)(v | 0x80); v >>= 7; }
        o += (char)(u8)v;
    }
    template <class V> static std::vector<std::pair<u64, const V*>> sorted_entries(const FlatMap<V>& m) {
        std::vector<std::pair<u64, const V*>> v;
        v.reserve(m.size());
        m.for_each([&](u64 k, const V& x) { v.emplace_back(k, &x); });
        std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        return v;
    }
    // COMPACT encoding (Part 3 optimisation): entries sorted by key, keys
    // delta-encoded, all integers as LEB128 varints, minutes relative to the
    // smallest minute in the blob.  About 3x smaller than serialize().
    // encode_body() writes one compact body from key-sorted entry lists; it is
    // used for a whole aggregate (LGA2) and for each shard section (LGA3).
    struct UserRef { u64 k, fails, success; const std::string* name; };
    static void encode_body(std::string& o, const u64 (&cnt)[7], const std::vector<std::pair<u64, IpStat>>& ipv,
                            const std::vector<std::pair<u64, u32>>& imv, const std::vector<std::pair<u64, u32>>& pv,
                            const std::vector<UserRef>& usv, const std::vector<std::pair<u64, HourStat>>& hv) {
        for (u64 c : cnt) putv(o, c);
        u32 base = 0xFFFFFFFFu;
        for (auto& e : ipv) base = std::min(base, e.second.first_min);
        if (base == 0xFFFFFFFFu) base = 0;
        putv(o, base);
        putv(o, ipv.size());
        u64 prev = 0;
        for (auto& [k, v] : ipv) {
            putv(o, k - prev); prev = k;
            putv(o, v.fails); putv(o, v.invalid); putv(o, v.success);
            putv(o, v.first_min - base); putv(o, v.last_min - v.first_min);
            putv(o, v.last_success ? v.last_success - base : 0);
        }
        putv(o, imv.size());
        prev = 0;
        for (auto& [k, v] : imv) {
            u64 kk = (k & 0xFFFFFFFF00000000ULL) | (u64)((u32)k - base);
            putv(o, kk - prev); prev = kk; putv(o, v);
        }
        putv(o, pv.size());
        prev = 0;
        for (auto& [k, v] : pv) { putv(o, k - prev); prev = k; putv(o, v); }
        putv(o, usv.size());
        for (auto& u : usv) { put(o, u.k); putv(o, u.fails); putv(o, u.success); putv(o, u.name->size()); o.append(*u.name); }
        putv(o, hv.size());
        prev = 0;
        for (auto& [k, v] : hv) { putv(o, k - prev); prev = k; putv(o, v.fails); putv(o, v.success); }
    }
    template <class V> static std::vector<std::pair<u64, V>> sorted_copy(const FlatMap<V>& m) {
        std::vector<std::pair<u64, V>> v;
        v.reserve(m.size());
        m.for_each([&](u64 k, const V& x) { v.emplace_back(k, x); });
        std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        return v;
    }
    void serialize_compact(std::string& o) const {
        o.clear();
        put(o, (u32)0x4C474132);  // "LGA2"
        u64 cnt[7] = {lines, parsed, ignored, malformed, fails, invalid, success};
        std::vector<UserRef> usv;
        usv.reserve(user.size());
        user.for_each([&](u64 k, const UserStat& v) { usv.push_back({k, v.fails, v.success, &v.name}); });
        encode_body(o, cnt, sorted_copy(ip), sorted_copy(ipmin), sorted_copy(pairs), usv, sorted_copy(hour));
    }
    void merge_compact(Reader& r) {
        lines += r.var(); parsed += r.var(); ignored += r.var(); malformed += r.var();
        fails += r.var(); invalid += r.var(); success += r.var();
        u32 base = (u32)r.var();
        u64 n = r.var(), k = 0;
        ip.reserve(ip.size() + n);
        for (u64 i = 0; i < n; i++) {
            k += r.var();
            IpStat s;
            s.fails = r.var(); s.invalid = r.var(); s.success = r.var();
            s.first_min = base + (u32)r.var(); s.last_min = s.first_min + (u32)r.var();
            u64 ls = r.var(); s.last_success = ls ? base + (u32)ls : 0;
            merge_ip(ip[k], s);
        }
        n = r.var(); k = 0;
        ipmin.reserve(ipmin.size() + n);
        for (u64 i = 0; i < n; i++) {
            k += r.var();
            u64 real = (k & 0xFFFFFFFF00000000ULL) | (u64)((u32)k + base);
            ipmin[real] += (u32)r.var();
        }
        n = r.var(); k = 0;
        pairs.reserve(pairs.size() + n);
        for (u64 i = 0; i < n; i++) { k += r.var(); pairs[k] = (u32)r.var(); }
        n = r.var();
        for (u64 i = 0; i < n; i++) {
            u64 h = r.get<u64>(); u64 f = r.var(); u64 s = r.var(); u64 len = r.var();
            if ((u64)(r.e - r.p) < len) throw std::runtime_error("truncated name");
            UserStat& u = user[h]; u.fails += f; u.success += s;
            if (u.name.empty()) u.name.assign(r.p, (size_t)len);
            r.p += len;
        }
        n = r.var(); k = 0;
        for (u64 i = 0; i < n; i++) { k += r.var(); HourStat& h = hour[k]; h.fails += r.var(); h.success += r.var(); }
        if (r.p != r.e) throw std::runtime_error("trailing bytes in compact blob");
    }
    // Streaming merge of a serialised aggregate (no temporary maps).
    void merge_blob(const char* data, size_t n) {
        Reader r{data, data + n};
        u32 magic = r.get<u32>();
        if (magic == 0x4C474132) { merge_compact(r); return; }
        if (magic == 0x4C474133) {  // sharded: every section is a compact body
            u64 k = r.var();
            for (u64 i = 0; i < k; i++) {
                u64 len = r.var();
                if ((u64)(r.e - r.p) < len) throw std::runtime_error("truncated shard section");
                Reader sr{r.p, r.p + len};
                merge_compact(sr);
                r.p += len;
            }
            if (r.p != r.e) throw std::runtime_error("trailing bytes in sharded blob");
            return;
        }
        if (magic != 0x4C474131) throw std::runtime_error("bad aggregate magic");
        lines += r.get<u64>(); parsed += r.get<u64>(); ignored += r.get<u64>(); malformed += r.get<u64>();
        fails += r.get<u64>(); invalid += r.get<u64>(); success += r.get<u64>();
        u64 n1 = r.get<u64>();
        for (u64 i = 0; i < n1; i++) { u64 k = r.get<u64>(); IpStat v = r.get<IpStat>(); merge_ip(ip[k], v); }
        u64 n2 = r.get<u64>();
        for (u64 i = 0; i < n2; i++) { u64 k = r.get<u64>(); ipmin[k] += r.get<u32>(); }
        u64 n3 = r.get<u64>();
        for (u64 i = 0; i < n3; i++) { u64 k = r.get<u64>(); pairs[k] = r.get<u32>(); }
        u64 n4 = r.get<u64>();
        for (u64 i = 0; i < n4; i++) {
            u64 k = r.get<u64>(); u64 f = r.get<u64>(); u64 s = r.get<u64>(); u32 len = r.get<u32>();
            if ((size_t)(r.e - r.p) < len) throw std::runtime_error("truncated name");
            UserStat& u = user[k]; u.fails += f; u.success += s;
            if (u.name.empty()) u.name.assign(r.p, len);
            r.p += len;
        }
        u64 n5 = r.get<u64>();
        for (u64 i = 0; i < n5; i++) { u64 k = r.get<u64>(); HourStat v = r.get<HourStat>(); HourStat& h = hour[k]; h.fails += v.fails; h.success += v.success; }
        if (r.p != r.e) throw std::runtime_error("trailing bytes in aggregate blob");
    }
};

// ------------------------------------------------------------- sharding
// Part 3: results are hash-partitioned into SHARDS key ranges.  Every map is
// sharded by the IP it belongs to (ip, (ip,minute), (user,ip) pairs) or by its
// own key (users, hours), so all data of one IP lives in one shard.  Shards
// have disjoint keys: they are encoded, merged and finalised independently
// and in parallel (workers, coordinator merge threads, final report).
constexpr int SHARDS = 16;
inline int shard_of(u64 x) { return (int)(mix64(x) >> 60); }
static_assert(SHARDS == 16, "shard_of() uses the top 4 bits");

#ifdef _OPENMP
#define LG_PRAGMA(x) _Pragma(#x)
#else
#define LG_PRAGMA(x)
#endif

template <class V, class F>
inline void sort_combine(std::vector<std::pair<u64, V>>& v, F comb) {
    std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    size_t w = 0;
    for (size_t i = 0; i < v.size(); i++) {
        if (w && v[w - 1].first == v[i].first) comb(v[w - 1].second, v[i].second);
        else if (w != i) v[w++] = v[i];
        else w++;
    }
    v.resize(w);
}

struct ShardBuf {
    std::vector<std::pair<u64, IpStat>> ip;
    std::vector<std::pair<u64, u32>> im, pr;
    std::vector<Agg::UserRef> us;
    std::vector<std::pair<u64, HourStat>> hr;
    void clear() { ip.clear(); im.clear(); pr.clear(); us.clear(); hr.clear(); }
};

// Encodes n aggregates of disjoint inputs (e.g. the thread-local maps of one
// task) as ONE sharded blob "LGA3".  Replaces "tree merge + serial encode":
//   phase 1 (parallel over inputs): scatter entries into per-shard buckets;
//   phase 2 (parallel over shards): concatenate, sort, combine equal keys, encode.
// Buffers are kept between calls, so a long-running worker does not reallocate.
struct ShardEncoder {
    std::vector<std::array<ShardBuf, SHARDS>> parts;
    std::array<ShardBuf, SHARDS> work;
    std::array<std::string, SHARDS> sec;
    // phase 1: parts[i][s] = entries of input i that belong to shard s
    void scatter(const Agg* in, size_t n, int threads) {
        (void)threads;  // used by the OpenMP pragmas only
        if (parts.size() < n) parts.resize(n);
        LG_PRAGMA(omp parallel for num_threads(threads) schedule(dynamic, 1))
        for (long long i = 0; i < (long long)n; i++) {
            auto& P = parts[(size_t)i];
            for (auto& b : P) b.clear();
            const Agg& a = in[(size_t)i];
            a.ip.for_each([&](u64 k, const IpStat& v) { P[shard_of(k)].ip.emplace_back(k, v); });
            a.ipmin.for_each([&](u64 k, u32 v) { P[shard_of(k >> 32)].im.emplace_back(k, v); });
            a.pairs.for_each([&](u64 k, u32 v) { P[shard_of(v)].pr.emplace_back(k, v); });
            a.user.for_each([&](u64 k, const UserStat& v) { P[shard_of(k)].us.push_back({k, v.fails, v.success, &v.name}); });
            a.hour.for_each([&](u64 k, const HourStat& v) { P[shard_of(k)].hr.emplace_back(k, v); });
        }
    }
    void encode(const Agg* in, size_t n, int threads, std::string& out) {
        u64 cnt[7] = {0, 0, 0, 0, 0, 0, 0};
        for (size_t i = 0; i < n; i++) {
            const Agg& a = in[i];
            cnt[0] += a.lines; cnt[1] += a.parsed; cnt[2] += a.ignored; cnt[3] += a.malformed;
            cnt[4] += a.fails; cnt[5] += a.invalid; cnt[6] += a.success;
        }
        scatter(in, n, threads);
        LG_PRAGMA(omp parallel for num_threads(threads) schedule(dynamic, 1))
        for (int s = 0; s < SHARDS; s++) {
            ShardBuf& W = work[(size_t)s];
            W.clear();
            for (size_t i = 0; i < n; i++) {
                const ShardBuf& b = parts[i][(size_t)s];
                W.ip.insert(W.ip.end(), b.ip.begin(), b.ip.end());
                W.im.insert(W.im.end(), b.im.begin(), b.im.end());
                W.pr.insert(W.pr.end(), b.pr.begin(), b.pr.end());
                W.us.insert(W.us.end(), b.us.begin(), b.us.end());
                W.hr.insert(W.hr.end(), b.hr.begin(), b.hr.end());
            }
            sort_combine(W.ip, [](IpStat& x, const IpStat& y) { Agg::merge_ip(x, y); });
            sort_combine(W.im, [](u32& x, u32 y) { x += y; });
            sort_combine(W.pr, [](u32&, u32) {});
            sort_combine(W.hr, [](HourStat& x, const HourStat& y) { x.fails += y.fails; x.success += y.success; });
            std::sort(W.us.begin(), W.us.end(), [](const Agg::UserRef& x, const Agg::UserRef& y) { return x.k < y.k; });
            size_t w = 0;
            for (size_t i = 0; i < W.us.size(); i++) {
                if (w && W.us[w - 1].k == W.us[i].k) {
                    W.us[w - 1].fails += W.us[i].fails; W.us[w - 1].success += W.us[i].success;
                    if (W.us[w - 1].name->empty()) W.us[w - 1].name = W.us[i].name;
                } else W.us[w++] = W.us[i];
            }
            W.us.resize(w);
            const u64 zero[7] = {0, 0, 0, 0, 0, 0, 0};
            sec[(size_t)s].clear();
            Agg::encode_body(sec[(size_t)s], s == 0 ? cnt : zero, W.ip, W.im, W.pr, W.us, W.hr);
        }
        size_t tot = 16;
        for (auto& x : sec) tot += x.size() + 10;
        out.clear();
        out.reserve(tot);
        Agg::put(out, (u32)0x4C474133);  // "LGA3"
        Agg::putv(out, SHARDS);
        for (auto& x : sec) { Agg::putv(out, x.size()); out += x; }
    }
};

// The coordinator's global result: one Agg per shard.
struct ShardedAgg {
    std::vector<Agg> sh;
    ShardedAgg() : sh(SHARDS) {}
    using Sections = std::vector<std::pair<const char*, size_t>>;
    static bool split_sections(const char* d, size_t n, Sections& secs) {
        Agg::Reader r{d, d + n};
        if (r.get<u32>() != 0x4C474133) return false;
        u64 k = r.var();
        if (k != (u64)SHARDS) throw std::runtime_error("shard count mismatch");
        secs.clear();
        for (u64 i = 0; i < k; i++) {
            u64 len = r.var();
            if ((u64)(r.e - r.p) < len) throw std::runtime_error("truncated shard section");
            secs.emplace_back(r.p, (size_t)len);
            r.p += len;
        }
        if (r.p != r.e) throw std::runtime_error("trailing bytes in sharded blob");
        return true;
    }
    // Any format (LGA1/LGA2/LGA3) -> LGA3.
    static void to_sharded(const char* d, size_t n, std::string& out) {
        Agg tmp;
        tmp.merge_blob(d, n);
        ShardEncoder enc;
        enc.encode(&tmp, 1, 1, out);
    }
    void merge_section(int s, const char* p, size_t n) {
        Agg::Reader r{p, p + n};
        sh[(size_t)s].merge_compact(r);
    }
    void merge_blob(const char* d, size_t n) {  // serial helper
        Sections secs;
        std::string conv;
        if (!split_sections(d, n, secs)) { to_sharded(d, n, conv); split_sections(conv.data(), conv.size(), secs); }
        for (int s = 0; s < SHARDS; s++) merge_section(s, secs[(size_t)s].first, secs[(size_t)s].second);
    }
    u64 lines() const { u64 x = 0; for (auto& a : sh) x += a.lines; return x; }
    // Single node (lg_par --agg sharded): fold n thread-local aggregates in
    // parallel, one thread per shard, instead of a pairwise tree merge.
    void absorb(const Agg* in, size_t n, int threads, ShardEncoder& buf) {
        (void)threads;
        Agg& c = sh[0];
        for (size_t i = 0; i < n; i++) {
            const Agg& a = in[i];
            c.lines += a.lines; c.parsed += a.parsed; c.ignored += a.ignored; c.malformed += a.malformed;
            c.fails += a.fails; c.invalid += a.invalid; c.success += a.success;
        }
        buf.scatter(in, n, threads);
        LG_PRAGMA(omp parallel for num_threads(threads) schedule(dynamic, 1))
        for (int s = 0; s < SHARDS; s++) {
            Agg& g = sh[(size_t)s];
            size_t nip = 0, nim = 0, npr = 0, nus = 0;
            for (size_t i = 0; i < n; i++) {
                const ShardBuf& b = buf.parts[i][(size_t)s];
                nip += b.ip.size(); nim += b.im.size(); npr += b.pr.size(); nus += b.us.size();
            }
            g.ip.reserve(g.ip.size() + nip); g.ipmin.reserve(g.ipmin.size() + nim);
            g.pairs.reserve(g.pairs.size() + npr); g.user.reserve(g.user.size() + nus);
            for (size_t i = 0; i < n; i++) {
                const ShardBuf& b = buf.parts[i][(size_t)s];
                for (auto& [k, v] : b.ip) Agg::merge_ip(g.ip[k], v);
                for (auto& [k, v] : b.im) g.ipmin[k] += v;
                for (auto& [k, v] : b.pr) g.pairs[k] = v;
                for (auto& u : b.us) {
                    UserStat& x = g.user[u.k]; x.fails += u.fails; x.success += u.success;
                    if (x.name.empty()) x.name = *u.name;
                }
                for (auto& [k, v] : b.hr) { HourStat& h = g.hour[k]; h.fails += v.fails; h.success += v.success; }
            }
        }
    }
};

// ------------------------------------------------- detection + final report
struct FinalTimes { double sort = 0, detect = 0, format = 0; };

// Final step over n shards with disjoint keys (n = 1 for lg_seq / lg_par).
// Per shard, in parallel: distinct users per IP, sort of (ip, minute) counts,
// sliding-window detection, local top-K.  Then a small global combine.  The
// orderings use total orders, so the report does not depend on n.
inline std::string build_report_shards(const Agg* const* sh, int n, FinalTimes* ft = nullptr) {
    double t0 = now_s();
    struct Flag { u32 ip, alert, peak, first_min, last_success; u64 fails, invalid, success, users; };
    struct TopIp { u32 ip; u64 fails, success, users; };
    struct ShardOut { std::vector<Flag> flags; std::vector<TopIp> top; std::vector<const UserStat*> users; double sort = 0, detect = 0; };
    std::vector<ShardOut> so((size_t)n);
    auto ip_less = [](u64 fx, u32 ix, u64 fy, u32 iy) { return fx != fy ? fx > fy : ix < iy; };
    auto user_less = [](const UserStat* x, const UserStat* y) { return x->fails != y->fails ? x->fails > y->fails : x->name < y->name; };
    auto work = [&](int s) {
        const Agg& a = *sh[s];
        ShardOut& o = so[(size_t)s];
        double a0 = now_s();
        FlatMap<u64> upi(a.ip.size() + 16);  // distinct usernames per IP
        a.pairs.for_each([&](u64, u32 ipv) { upi[ipv]++; });
        auto users_of = [&](u32 ipv) { const u64* p = upi.find(ipv); return p ? *p : 0; };
        std::vector<std::pair<u64, u32>> im;
        im.reserve(a.ipmin.size());
        a.ipmin.for_each([&](u64 k, u32 v) { im.emplace_back(k, v); });
#ifdef LG_PARALLEL_SORT
        if (n == 1) __gnu_parallel::sort(im.begin(), im.end());
        else
#endif
            std::sort(im.begin(), im.end());
        double a1 = now_s();
        size_t i = 0;
        while (i < im.size()) {
            u32 ipv = (u32)(im[i].first >> 32);
            size_t j = i;
            while (j < im.size() && (u32)(im[j].first >> 32) == ipv) j++;
            // sliding window over minutes (m-WINDOW, m]
            u64 sum = 0; size_t lo = i; u32 alert = 0xFFFFFFFFu, peak = 0;
            for (size_t k = i; k < j; k++) {
                u32 m = (u32)im[k].first;
                sum += im[k].second;
                while ((u32)im[lo].first + WINDOW_MIN <= m) { sum -= im[lo].second; lo++; }
                if (sum >= THRESHOLD && alert == 0xFFFFFFFFu) alert = m;
                if (sum > peak) peak = (u32)sum;
            }
            if (alert != 0xFFFFFFFFu) {
                const IpStat* st = a.ip.find(ipv);
                o.flags.push_back({ipv, alert, peak, st->first_min, st->last_success, st->fails, st->invalid, st->success, users_of(ipv)});
            }
            i = j;
        }
        o.top.reserve(a.ip.size());
        a.ip.for_each([&](u64 k, const IpStat& v) { o.top.push_back({(u32)k, v.fails, v.success, 0}); });
        size_t kt = std::min<size_t>((size_t)TOP_K, o.top.size());
        std::partial_sort(o.top.begin(), o.top.begin() + (long)kt, o.top.end(),
                          [&](const TopIp& x, const TopIp& y) { return ip_less(x.fails, x.ip, y.fails, y.ip); });
        o.top.resize(kt);
        for (auto& t : o.top) t.users = users_of(t.ip);
        a.user.for_each([&](u64, const UserStat& v) { o.users.push_back(&v); });
        size_t ku = std::min<size_t>((size_t)TOP_K, o.users.size());
        std::partial_sort(o.users.begin(), o.users.begin() + (long)ku, o.users.end(), user_less);
        o.users.resize(ku);
        o.sort = a1 - a0;
        o.detect = now_s() - a1;
    };
    if (n > 1) {
        LG_PRAGMA(omp parallel for schedule(dynamic, 1))
        for (int s = 0; s < n; s++) work(s);
    } else if (n == 1) work(0);
    double t1 = now_s();

    u64 lines = 0, parsed = 0, ignored = 0, malformed = 0, fails = 0, invalid = 0, success = 0, nip = 0, nuser = 0, npairs = 0;
    std::vector<Flag> flags;
    std::vector<TopIp> top;
    std::vector<const UserStat*> us;
    std::vector<std::pair<u64, HourStat>> hrs;
    for (int s = 0; s < n; s++) {
        const Agg& a = *sh[s];
        lines += a.lines; parsed += a.parsed; ignored += a.ignored; malformed += a.malformed;
        fails += a.fails; invalid += a.invalid; success += a.success;
        nip += a.ip.size(); nuser += a.user.size(); npairs += a.pairs.size();
        flags.insert(flags.end(), so[(size_t)s].flags.begin(), so[(size_t)s].flags.end());
        top.insert(top.end(), so[(size_t)s].top.begin(), so[(size_t)s].top.end());
        us.insert(us.end(), so[(size_t)s].users.begin(), so[(size_t)s].users.end());
        a.hour.for_each([&](u64 k, const HourStat& v) { hrs.emplace_back(k, v); });
    }
    std::sort(flags.begin(), flags.end(), [&](const Flag& x, const Flag& y) { return ip_less(x.fails, x.ip, y.fails, y.ip); });
    std::sort(top.begin(), top.end(), [&](const TopIp& x, const TopIp& y) { return ip_less(x.fails, x.ip, y.fails, y.ip); });
    std::sort(us.begin(), us.end(), user_less);
    std::sort(hrs.begin(), hrs.end(), [](auto& x, auto& y) { return x.first < y.first; });
    auto is_crit = [](const Flag& f) { return f.last_success && f.last_success - 1 >= f.alert; };
    size_t critical = 0;
    for (auto& f : flags) critical += is_crit(f);

    std::string out;
    out.reserve(1 << 20);
    char b[512];
    out += "LOGGUARD-REPORT v1\n";
    snprintf(b, sizeof b, "window_minutes=%u threshold=%u spray_users=%llu\n", WINDOW_MIN, THRESHOLD, (unsigned long long)SPRAY_USERS); out += b;
    snprintf(b, sizeof b, "lines=%llu parsed=%llu ignored=%llu malformed=%llu\n", (unsigned long long)lines, (unsigned long long)parsed, (unsigned long long)ignored, (unsigned long long)malformed); out += b;
    snprintf(b, sizeof b, "failed=%llu failed_invalid_user=%llu accepted=%llu\n", (unsigned long long)fails, (unsigned long long)invalid, (unsigned long long)success); out += b;
    snprintf(b, sizeof b, "distinct_ips=%llu distinct_usernames=%llu ip_user_pairs=%llu\n", (unsigned long long)nip, (unsigned long long)nuser, (unsigned long long)npairs); out += b;
    snprintf(b, sizeof b, "flagged_ips=%llu critical=%llu\n", (unsigned long long)flags.size(), (unsigned long long)critical); out += b;
    out += "[FLAGGED] ip|failed|invalid_user|accepted|distinct_users|first_seen|first_alert|peak_window|severity|tags\n";
    for (auto& f : flags) {
        snprintf(b, sizeof b, "%s|%llu|%llu|%llu|%llu|%s|%s|%u|%s|%s\n", ip_to_str(f.ip).c_str(),
                 (unsigned long long)f.fails, (unsigned long long)f.invalid, (unsigned long long)f.success,
                 (unsigned long long)f.users, minute_to_iso(f.first_min).c_str(), minute_to_iso(f.alert).c_str(), f.peak,
                 is_crit(f) ? "CRITICAL" : "HIGH", f.users >= SPRAY_USERS ? "SPRAY" : "-");
        out += b;
    }
    out += "[TOP_IPS_BY_FAILURES] rank|ip|failed|accepted|distinct_users\n";
    for (int r = 0; r < TOP_K && r < (int)top.size(); r++) {
        snprintf(b, sizeof b, "%d|%s|%llu|%llu|%llu\n", r + 1, ip_to_str(top[(size_t)r].ip).c_str(), (unsigned long long)top[(size_t)r].fails,
                 (unsigned long long)top[(size_t)r].success, (unsigned long long)top[(size_t)r].users);
        out += b;
    }
    out += "[TOP_TARGETED_USERNAMES] rank|username|failed|accepted\n";
    for (int r = 0; r < TOP_K && r < (int)us.size(); r++) {
        snprintf(b, sizeof b, "%d|%s|%llu|%llu\n", r + 1, us[(size_t)r]->name.c_str(), (unsigned long long)us[(size_t)r]->fails, (unsigned long long)us[(size_t)r]->success);
        out += b;
    }
    out += "[HOURLY] hour|failed|accepted\n";
    for (auto& h : hrs) {
        snprintf(b, sizeof b, "%s|%llu|%llu\n", minute_to_iso((u32)(h.first * 60)).substr(0, 13).c_str(),
                 (unsigned long long)h.second.fails, (unsigned long long)h.second.success);
        out += b;
    }
    double t2 = now_s();
    if (ft) {
        if (n == 1) { ft->sort = so[0].sort; ft->detect = so[0].detect; }
        else { ft->sort = t1 - t0; ft->detect = 0; }
        ft->format = t2 - t1;
    }
    return out;
}
inline std::string build_report(const Agg& a, FinalTimes* ft = nullptr) {
    const Agg* p = &a;
    return build_report_shards(&p, 1, ft);
}
inline std::string build_report(const ShardedAgg& g, FinalTimes* ft = nullptr) {
    std::vector<const Agg*> p;
    for (auto& a : g.sh) p.push_back(&a);
    return build_report_shards(p.data(), (int)p.size(), ft);
}

inline void write_file(const std::string& path, const std::string& data) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) throw std::runtime_error("cannot write " + path);
    fwrite(data.data(), 1, data.size(), f);
    fclose(f);
}

// ------------------------------------------------------- range-based input
#ifdef _WIN32
#define LG_FSEEK _fseeki64
#define LG_FTELL _ftelli64
#else
#define LG_FSEEK fseeko
#define LG_FTELL ftello
#endif

inline u64 file_size(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("cannot open " + path);
    LG_FSEEK(f, 0, SEEK_END);
    u64 n = (u64)LG_FTELL(f);
    fclose(f);
    return n;
}

// A byte source.  FileSource is used per thread (own FILE*), MemSource holds
// a shipped byte range and is read-only (thread-safe).
struct Source {
    virtual ~Source() {}
    virtual u64 size() const = 0;
    virtual void read(u64 off, size_t len, std::vector<char>& out) = 0;
};
struct FileSource : Source {
    FILE* f = nullptr; u64 n = 0;
    explicit FileSource(const std::string& path) {
        f = fopen(path.c_str(), "rb");
        if (!f) throw std::runtime_error("cannot open " + path);
        LG_FSEEK(f, 0, SEEK_END); n = (u64)LG_FTELL(f);
    }
    ~FileSource() override { if (f) fclose(f); }
    u64 size() const override { return n; }
    void read(u64 off, size_t len, std::vector<char>& out) override {
        out.resize(len);
        LG_FSEEK(f, (i64)off, SEEK_SET);
        size_t got = fread(out.data(), 1, len, f);
        out.resize(got);
    }
};
struct MemSource : Source {
    const char* base; u64 base_off, len, total;  // bytes [base_off, base_off+len) of a file of size total
    MemSource(const char* b, u64 off, u64 l, u64 t) : base(b), base_off(off), len(l), total(t) {}
    u64 size() const override { return total; }
    void read(u64 off, size_t n, std::vector<char>& out) override {
        if (off < base_off) throw std::runtime_error("MemSource: read before shipped range");
        u64 end = std::min<u64>(off + n, base_off + len);
        out.assign(base + (off - base_off), base + (end - base_off));
    }
};

// Process every line whose FIRST byte lies in [begin, end).  A line that
// starts before `end` is read to completion even if it crosses `end`; the
// partial line at `begin` belongs to the previous range.  Calls f(s, e).
template <class F>
inline void for_each_line_in_range(Source& src, u64 begin, u64 end, std::vector<char>& buf, F f) {
    u64 total = src.size();
    if (begin >= end || begin >= total) return;
    u64 rs = begin ? begin - 1 : 0;
    u64 re = std::min<u64>(total, end + MAX_LINE);
    src.read(rs, (size_t)(re - rs), buf);
    size_t n = buf.size(), i = 0;
    if (begin > 0) {  // skip the tail of the line owned by the previous range
        while (i < n && buf[i] != '\n') i++;
        i++;
    }
    while (i < n && rs + i < end) {
        const char* s = buf.data() + i;
        const char* nl = (const char*)memchr(s, '\n', n - i);
        if (!nl) {
            if (rs + n < total) throw std::runtime_error("line longer than MAX_LINE");
            nl = buf.data() + n;
        }
        const char* e = nl;
        if (e > s && e[-1] == '\r') e--;
        if (e > s) f(s, e);
        i = (size_t)(nl - buf.data()) + 1;
    }
}

// ----------------------------------------------------------- arg parsing
struct Args {
    std::vector<std::string> v;
    Args(int argc, char** argv) { for (int i = 1; i < argc; i++) v.push_back(argv[i]); }
    bool has(const std::string& k) const { return std::find(v.begin(), v.end(), k) != v.end(); }
    std::string get(const std::string& k, const std::string& def) const {
        for (size_t i = 0; i + 1 < v.size(); i++) if (v[i] == k) return v[i + 1];
        return def;
    }
    long long num(const std::string& k, long long def) const { auto s = get(k, ""); return s.empty() ? def : atoll(s.c_str()); }
    double dbl(const std::string& k, double def) const { auto s = get(k, ""); return s.empty() ? def : atof(s.c_str()); }
};
}  // namespace lg
