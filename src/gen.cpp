// LogGuard synthetic SSH authentication log generator.
//
// Deterministic: line i depends only on (seed, chunk of i), so the output is
// byte-identical for any thread count and a smaller dataset is a PREFIX of a
// larger one (useful for weak scaling).  Every node can regenerate the same
// replica locally instead of copying 1+ GB over the LAN.
//
// Usage: lg_gen --lines 12000000 --out data/auth_12M.log [--seed 42] [--threads 8]
#include <omp.h>
#include <cmath>
#include "common.hpp"

using namespace lg;

namespace {
constexpr u64 CHUNK = 65536;            // lines per deterministic RNG stream
constexpr u64 MS_PER_LINE = 216;        // ~4.6 lines/s: 12M lines ~ 30 days
constexpr int N_ATTACKERS = 5000;
constexpr int N_BENIGN = 20000;
constexpr int N_EMPLOYEES = 5000;
constexpr double P_NOISE = 0.12, P_MALFORMED = 0.0001, P_ATTACK = 0.40;
constexpr double ZIPF_S = 1.1;

struct Rng {  // xoshiro256**
    u64 s[4];
    explicit Rng(u64 seed) { for (int i = 0; i < 4; i++) { seed += 0x9e3779b97f4a7c15ULL; s[i] = mix64(seed); } }
    static u64 rotl(u64 x, int k) { return (x << k) | (x >> (64 - k)); }
    u64 next() {
        u64 r = rotl(s[1] * 5, 7) * 9, t = s[1] << 17;
        s[2] ^= s[0]; s[3] ^= s[1]; s[1] ^= s[2]; s[0] ^= s[3]; s[2] ^= t; s[3] = rotl(s[3], 45);
        return r;
    }
    double uni() { return (next() >> 11) * (1.0 / 9007199254740992.0); }
    u64 below(u64 n) { return next() % n; }
};

const char* DICT[] = {"root", "admin", "test", "user", "guest", "oracle", "postgres", "ubuntu", "pi", "ftp",
                      "mysql", "git", "deploy", "jenkins", "hadoop", "support", "info", "administrator", "nagios",
                      "tomcat", "www-data", "ec2-user", "centos", "debian", "dev", "developer", "backup", "server",
                      "operator", "sales", "web", "apache", "nginx", "docker", "ansible", "elastic", "kafka",
                      "redis", "minecraft", "steam", "teamspeak", "vagrant", "student", "demo", "public", "temp",
                      "monitor", "zabbix", "postfix", "mail", "service", "system", "manager", "office", "client",
                      "sysadmin", "webmaster", "uploader", "ts3", "user1", "test1", "admin1", "a", "1234", "share"};
constexpr int N_DICT = sizeof(DICT) / sizeof(DICT[0]);
const char* WEAK[] = {"admin", "test", "guest", "pi", "demo"};  // accounts an attacker can break into

std::vector<double> zipf_cdf;
void init_zipf() {
    zipf_cdf.resize(N_ATTACKERS);
    double s = 0;
    for (int k = 0; k < N_ATTACKERS; k++) { s += 1.0 / pow(k + 1.0, ZIPF_S); zipf_cdf[k] = s; }
    for (auto& x : zipf_cdf) x /= s;
}
int zipf_rank(double u) { return (int)(std::lower_bound(zipf_cdf.begin(), zipf_cdf.end(), u) - zipf_cdf.begin()); }

u32 attacker_ip(int r) {  // public-looking, stable per rank
    u64 h = mix64(0xA77ACCull * 1315423911ull + (u64)r);
    u32 a = 23 + (u32)(h % 200);
    if (a == 127 || a == 10 || a == 172 || a == 192) a++;
    return (a << 24) | (u32)((h >> 8) & 0xFFFFFF) | 1u;
}
u32 benign_ip(int k) { return (10u << 24) | ((u32)(k / 250 + 1) << 16) | ((u32)(k % 250 + 1) << 8) | (u32)(mix64(k) % 250 + 1); }

// Campaign model: attacker r is active for a duty fraction of a private period.
bool attacker_active(int r, u32 minute) {
    u64 h = mix64((u64)r * 7919 + 17);
    u32 period = 360 + (u32)(h % (72 * 60));           // 6..78 hours
    u32 duty = period * (25 + (u32)((h >> 20) % 36)) / 100;  // 25..60 %
    u32 phase = (u32)((h >> 40) % period);
    return (minute + phase) % period < duty;
}

inline char* put_u(char* p, u64 v) {
    char t[24]; int n = 0;
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n) *p++ = t[--n];
    return p;
}
inline char* put_s(char* p, const char* s) { while (*s) *p++ = *s++; return p; }
inline char* put_2(char* p, unsigned v) { *p++ = (char)('0' + v / 10); *p++ = (char)('0' + v % 10); return p; }
inline char* put_ip(char* p, u32 ip) {
    p = put_u(p, ip >> 24); *p++ = '.'; p = put_u(p, (ip >> 16) & 255); *p++ = '.';
    p = put_u(p, (ip >> 8) & 255); *p++ = '.'; return put_u(p, ip & 255);
}
const i64 START_DAYS = days_from_civil(2026, 11, 1);

void gen_chunk(u64 seed, u64 c, u64 first, u64 last, std::string& out) {
    Rng rng(seed ^ mix64(c * 0x9E3779B97F4A7C15ULL + 12345));
    out.clear();
    out.reserve((last - first) * 125);
    char line[512];
    for (u64 i = first; i < last; i++) {
        u64 ms = i * MS_PER_LINE;
        u64 sec = ms / 1000;
        i64 days = START_DAYS + (i64)(sec / 86400);
        unsigned sod = (unsigned)(sec % 86400);
        int y; unsigned mo, d;
        civil_from_days(days, y, mo, d);
        u32 minute = (u32)(days * 1440 + sod / 60);
        char* p = line;
        p = put_u(p, (u64)y); *p++ = '-'; p = put_2(p, mo); *p++ = '-'; p = put_2(p, d); *p++ = 'T';
        p = put_2(p, sod / 3600); *p++ = ':'; p = put_2(p, (sod / 60) % 60); *p++ = ':'; p = put_2(p, sod % 60);
        *p++ = 'Z'; *p++ = ' ';
        double u = rng.uni();
        if (u < P_MALFORMED) {  // truncated/garbled line (robustness)
            p = put_s(p, "srv?? sshd[");
            out.append(line, (size_t)(p - line)); out += '\n';
            continue;
        }
        p = put_s(p, "srv"); p = put_2(p, (unsigned)(1 + rng.below(16)));
        p = put_s(p, " sshd["); p = put_u(p, 1000 + rng.below(64000)); p = put_s(p, "]: ");
        u32 port = 1024 + (u32)rng.below(64511);
        // choose the actor
        int rank = -1;
        if (rng.uni() < P_ATTACK) {
            for (int t = 0; t < 4 && rank < 0; t++) { int r = zipf_rank(rng.uni()); if (attacker_active(r, minute)) rank = r; }
        }
        int emp = (int)rng.below(N_EMPLOYEES);
        u32 ip = rank >= 0 ? attacker_ip(rank) : benign_ip((int)((emp * 4 + rng.below(4)) % N_BENIGN));
        char ubuf[64];
        if (u < P_MALFORMED + P_NOISE) {  // irrelevant sshd lines
            double v = rng.uni();
            if (v < 0.45) { p = put_s(p, "Connection closed by "); p = put_ip(p, ip); p = put_s(p, " port "); p = put_u(p, port); p = put_s(p, " [preauth]"); }
            else if (v < 0.8) { p = put_s(p, "Received disconnect from "); p = put_ip(p, ip); p = put_s(p, " port "); p = put_u(p, port); p = put_s(p, ":11: Bye Bye [preauth]"); }
            else { p = put_s(p, "pam_unix(sshd:session): session opened for user emp"); p = put_u(p, (u64)emp); p = put_s(p, "(uid=1000) by (uid=0)"); }
        } else if (rank >= 0) {
            const char* user; bool valid;
            if (rank % 7 == 3) {  // password-spraying bot: many usernames
                char* q = ubuf; q = put_s(q, DICT[rng.below(N_DICT)]); q = put_u(q, rng.below(200)); *q = 0;
                user = ubuf; valid = false;
            } else {
                int w = (int)(N_DICT * pow(rng.uni(), 2.5));  // favour the head of the dictionary
                user = DICT[w]; valid = w <= 1;               // only root/admin exist on the servers
            }
            bool weak = false;
            for (const char* x : WEAK) if (!strcmp(x, user)) weak = true;
            if (weak && rng.uni() < 0.0003) { p = put_s(p, "Accepted password for "); p = put_s(p, user); }
            else { p = put_s(p, valid ? "Failed password for " : "Failed password for invalid user "); p = put_s(p, user); }
            p = put_s(p, " from "); p = put_ip(p, ip); p = put_s(p, " port "); p = put_u(p, port); p = put_s(p, " ssh2");
        } else {
            char* q = ubuf; q = put_s(q, "emp"); q = put_u(q, (u64)emp); *q = 0;
            double v = rng.uni();
            if (v < 0.03) p = put_s(p, "Failed password for ");
            else if (v < 0.55) p = put_s(p, "Accepted publickey for ");
            else p = put_s(p, "Accepted password for ");
            p = put_s(p, ubuf); p = put_s(p, " from "); p = put_ip(p, ip); p = put_s(p, " port "); p = put_u(p, port); p = put_s(p, " ssh2");
        }
        out.append(line, (size_t)(p - line));
        out += '\n';
    }
}
}  // namespace

int main(int argc, char** argv) {
    Args a(argc, argv);
    u64 lines = (u64)a.num("--lines", 12000000);
    std::string outp = a.get("--out", "auth.log");
    u64 seed = (u64)a.num("--seed", 42);
    int threads = (int)a.num("--threads", omp_get_max_threads());
    init_zipf();
    FILE* f = fopen(outp.c_str(), "wb");
    if (!f) { fprintf(stderr, "cannot open %s\n", outp.c_str()); return 1; }
    setvbuf(f, nullptr, _IOFBF, 1 << 24);
    double t0 = now_s();
    u64 nchunks = (lines + CHUNK - 1) / CHUNK, bytes = 0;
    const u64 batch = (u64)threads * 4;
    std::vector<std::string> bufs(batch);
    for (u64 c0 = 0; c0 < nchunks; c0 += batch) {
        u64 c1 = std::min(nchunks, c0 + batch);
#pragma omp parallel for num_threads(threads) schedule(dynamic, 1)
        for (long long c = (long long)c0; c < (long long)c1; c++)
            gen_chunk(seed, (u64)c, (u64)c * CHUNK, std::min(lines, (u64)(c + 1) * CHUNK), bufs[(size_t)(c - (long long)c0)]);
        for (u64 c = c0; c < c1; c++) { fwrite(bufs[c - c0].data(), 1, bufs[c - c0].size(), f); bytes += bufs[c - c0].size(); }
    }
    fclose(f);
    printf("{\"prog\":\"gen\",\"lines\":%llu,\"bytes\":%llu,\"seed\":%llu,\"threads\":%d,\"t_total\":%.3f}\n",
           (unsigned long long)lines, (unsigned long long)bytes, (unsigned long long)seed, threads, now_s() - t0);
    return 0;
}
