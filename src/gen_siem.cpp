// Generator for the multi-source scenario: an sshd log with botnet and slow
// attacks hidden in the normal traffic, a web access log, and the ground truth.
//
//   lg_gensiem --ssh-lines 12000000 --web-lines 12000000 --out-ssh a.log --out-web w.log --truth t.tsv [--threads N]
//
// Line i depends only on the seed and on i / 65536, as in lg_gen, so every PC
// can produce the same files by itself.
#include <omp.h>
#include <cmath>
#include "siem.hpp"
using namespace lg;

namespace {
constexpr u64 CHUNK = 65536;
constexpr double MS = 216;   // time per line in each file
constexpr int FAST = 1500, SLOW = 300, BOTS = 6000, CAMPAIGNS = 40, WEBBRUTE = 40, WEBSCAN = 40, WEBINJ = 60;
const char* USERS[] = {"root", "admin", "test", "oracle", "ubuntu", "postgres", "git", "deploy", "backup", "guest", "pi", "ftp", "mysql", "www-data", "jenkins", "support"};
const char* PAGES[] = {"/", "/index.html", "/products", "/products?id=17", "/cart", "/login", "/css/site.css", "/js/app.js", "/img/logo.png", "/about", "/contact", "/api/items?page=2"};
const char* SCANS[] = {"/wp-admin/", "/phpmyadmin/", "/.env", "/admin.php", "/backup.zip", "/.git/config", "/server-status", "/old/", "/test.php", "/shell.php"};
const char* INJ[] = {"/products?id=1%27+OR+%271%27=%271", "/products?id=1+UNION+SELECT+user,pass+FROM+users", "/download?f=../../../../etc/passwd",
                     "/search?q=%3Cscript%3Ealert(1)%3C/script%3E", "/products?id=1;SELECT+SLEEP(5)"};
struct Rng {
    u64 s;
    explicit Rng(u64 x) : s(mix64(x + 0x9e3779b97f4a7c15ULL)) {}
    u64 next() { s += 0x9e3779b97f4a7c15ULL; return mix64(s); }
    double uni() { return (double)(next() >> 11) * (1.0 / 9007199254740992.0); }
    u64 below(u64 n) { return next() % n; }
};
// address blocks: 10/8 staff, 100/8 web visitors, 23-26 fast, 30 slow, 40-49 bots, 50-52 web attackers
u32 addr(u32 a, u32 k) { u64 h = mix64((u64)a << 32 | k); return a << 24 | (u32)(h & 0xFFFF00) | (k % 250 + 1); }
u32 fast_ip(int k) { return addr(23 + (u32)k % 4, (u32)k); }
u32 web_ip(int kind, int k) { return k % 4 == 0 ? fast_ip(k / 4 + kind * 10) : addr(50 + (u32)kind, (u32)k); }  // every 4th also attacks SSH

const i64 D0 = days_from_civil(2026, 11, 1);
u32 HOURS = 720;
struct Camp { u32 h0, h1; char user[16]; };
Camp camp[CAMPAIGNS];
void init(u64 lines) {
    HOURS = std::max<u32>(48, (u32)((double)lines * MS / 3.6e6));
    for (int i = 0; i < CAMPAIGNS; i++) {
        camp[i].h0 = 24 + (u32)(mix64(777 + (u64)i) % (HOURS - 30));
        camp[i].h1 = camp[i].h0 + 2 + (u32)(i % 3);
        snprintf(camp[i].user, sizeof camp[i].user, "emp%d", 100 + i * 37);
    }
}
void add_time_iso(std::string& o, double ms) {
    u64 sec = (u64)(ms / 1000); int y; unsigned m, d; char b[32];
    civil_from_days(D0 + (i64)(sec / 86400), y, m, d); u32 s = (u32)(sec % 86400);
    snprintf(b, sizeof b, "%04d-%02u-%02uT%02u:%02u:%02uZ", y, m, d, s / 3600, s / 60 % 60, s % 60); o += b;
}
void add_time_web(std::string& o, double ms) {
    static const char* M[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    u64 sec = (u64)(ms / 1000); int y; unsigned m, d; char b[48];
    civil_from_days(D0 + (i64)(sec / 86400), y, m, d); u32 s = (u32)(sec % 86400);
    snprintf(b, sizeof b, "[%02u/%s/%04d:%02u:%02u:%02u +0000]", d, M[m - 1], y, s / 3600, s / 60 % 60, s % 60); o += b;
}
bool active(int k, u32 hour, u32 period, u32 on) { return (hour + (u32)(mix64((u64)k * 31 + 5) % period)) % period < on; }

void ssh_chunk(u64 seed, u64 a, u64 b, std::string& o) {
    Rng r(seed ^ mix64(a + 1));
    o.clear();
    char t[160];
    for (u64 i = a; i < b; i++) {
        double ms = (double)i * MS; u32 hour = (u32)(ms / 3.6e6);
        add_time_iso(o, ms);
        snprintf(t, sizeof t, " srv%02u sshd[%u]: ", 1 + (u32)r.below(16), 1000 + (u32)r.below(60000)); o += t;
        u32 port = 1024 + (u32)r.below(64000);
        double u = r.uni();
        u32 ip = 0; std::string user; bool ok = false, inv = false;
        const Camp* c = nullptr;
        for (auto& x : camp) if (hour >= x.h0 && hour < x.h1 && (c == nullptr || r.below(2))) c = &x;
        if (u < 0.12) {
            ip = addr(10, (u32)r.below(20000));
            snprintf(t, sizeof t, "Connection closed by %s port %u [preauth]\n", ip_to_str(ip).c_str(), port); o += t; continue;
        }
        if (c && u < 0.14) {                                   // botnet: ~330 attempts per hour, each address a few times a day
            ip = addr(40 + (u32)r.below(10), (u32)r.below(BOTS)); user = c->user;
        } else if (u < 0.17) {                                 // slow attackers: 100 active at a time, 5 attempts per hour each
            u32 k = (hour / 72 * 100 + (u32)r.below(100)) % SLOW; ip = addr(30, k); user = USERS[r.below(5)]; inv = user != "root" && user != "admin";
        } else if (u < 0.50) {                                 // fast attackers, campaigns of some hours
            int k = -1;
            for (int q = 0; q < 12 && k < 0; q++) { int z = (int)((double)FAST * std::pow(r.uni(), 2.0)); if (active(z, hour, 96, 5)) k = z; }
            if (k < 0) k = (int)(hour % FAST);
            ip = fast_ip(k); user = USERS[(int)(16 * std::pow(r.uni(), 2.0))]; inv = user != "root" && user != "admin";
            ok = user == "test" && r.uni() < 0.0005;
        } else {                                               // staff
            u32 e = (u32)r.below(5000); ip = addr(10, e * 4 + (u32)r.below(4)); user = "emp" + std::to_string(e); ok = r.uni() > 0.03;
        }
        snprintf(t, sizeof t, "%s%s%s from %s port %u ssh2\n", ok ? "Accepted password for " : "Failed password for ", !ok && inv ? "invalid user " : "", user.c_str(),
                 ip_to_str(ip).c_str(), port);
        o += t;
    }
}
void web_chunk(u64 seed, u64 a, u64 b, std::string& o) {
    Rng r(seed ^ mix64(a + 2) ^ 0xABCDEF);
    o.clear();
    char t[320];
    for (u64 i = a; i < b; i++) {
        double ms = (double)i * MS; u32 hour = (u32)(ms / 3.6e6);
        double u = r.uni(); u32 ip; const char* m = "GET"; std::string path; int st = 200;
        auto pick = [&](int n, u32 period, u32 on) { for (int q = 0; q < 8; q++) { int k = (int)r.below((u64)n); if (active(k, hour, period, on)) return k; } return -1; };
        int k;
        if (u < 0.04 && (k = pick(WEBBRUTE, 40, 6)) >= 0) { ip = web_ip(0, k); m = "POST"; path = "/login"; st = 401; }
        else if (u >= 0.04 && u < 0.24 && (k = pick(WEBSCAN, 40, 4)) >= 0) { ip = web_ip(1, k); path = SCANS[r.below(10)]; st = 404; }
        else if (u >= 0.24 && u < 0.25 && (k = pick(WEBINJ, 60, 6)) >= 0) { ip = web_ip(2, k); path = INJ[r.below(5)]; st = r.below(2) ? 200 : 500; }
        else {
            ip = addr(100, (u32)r.below(100000)); path = PAGES[r.below(12)]; double v = r.uni();
            if (v < 0.02) { path = "/missing/" + std::to_string(r.below(500)); st = 404; }
            else if (v < 0.03) { m = "POST"; path = "/login"; st = 401; }
        }
        o += ip_to_str(ip); o += " - - "; add_time_web(o, ms);
        snprintf(t, sizeof t, " \"%s %s HTTP/1.1\" %d %u \"-\" \"Mozilla/5.0 (X11; Linux x86_64)\"\n", m, path.c_str(), st, 200 + (u32)r.below(30000));
        o += t;
    }
}
template <class F> void produce(const std::string& path, u64 lines, u64 seed, int threads, F f) {
    FILE* fo = fopen(path.c_str(), "wb");
    if (!fo) { fprintf(stderr, "cannot open %s\n", path.c_str()); exit(1); }
    setvbuf(fo, nullptr, _IOFBF, 1 << 24);
    std::vector<std::string> buf((size_t)threads * 4);
    u64 nc = (lines + CHUNK - 1) / CHUNK;
    for (u64 c0 = 0; c0 < nc; c0 += buf.size()) {
        long long k = (long long)std::min<u64>(buf.size(), nc - c0);
#pragma omp parallel for num_threads(threads) schedule(dynamic, 1)
        for (long long j = 0; j < k; j++) { u64 a = (c0 + (u64)j) * CHUNK; f(seed, a, std::min(lines, a + CHUNK), buf[(size_t)j]); }
        for (long long j = 0; j < k; j++) fwrite(buf[(size_t)j].data(), 1, buf[(size_t)j].size(), fo);
    }
    fclose(fo);
}
}  // namespace

int main(int argc, char** argv) {
    Args a(argc, argv);
    u64 sl = (u64)a.num("--ssh-lines", 12000000), wl = (u64)a.num("--web-lines", 12000000), seed = (u64)a.num("--seed", 42);
    int th = (int)a.num("--threads", omp_get_max_threads());
    init(sl ? sl : wl);
    if (sl) produce(a.get("--out-ssh", "siem_ssh.log"), sl, seed, th, ssh_chunk);
    if (wl) produce(a.get("--out-web", "siem_web.log"), wl, seed, th, web_chunk);
    std::string t = a.get("--truth", "");
    if (!t.empty()) {
        std::string o;
        auto row = [&](const char* k, const std::string& s, u32 h0 = 0, u32 h1 = 0) { o += std::string(k) + "\t" + s + "\t" + std::to_string(h0) + "\t" + std::to_string(h1) + "\n"; };
        for (int k = 0; k < FAST; k++) row("fast", ip_to_str(fast_ip(k)));
        for (int k = 0; k < SLOW; k++) if ((u32)(k / 100) * 72 + 24 < HOURS) row("slow", ip_to_str(addr(30, (u32)k)));
        for (int k = 0; k < BOTS; k++) for (u32 n = 40; n < 50; n++) row("bot", ip_to_str(addr(n, (u32)k)));
        for (auto& c : camp) row("botnet", c.user, c.h0, c.h1);
        for (int k = 0; k < WEBBRUTE; k++) row("weblogin", ip_to_str(web_ip(0, k)));
        for (int k = 0; k < WEBSCAN; k++) row("webscan", ip_to_str(web_ip(1, k)));
        for (int k = 0; k < WEBINJ; k++) row("webinject", ip_to_str(web_ip(2, k)));
        write_file(t, o);
    }
    printf("{\"prog\":\"gensiem\",\"ssh_lines\":%llu,\"web_lines\":%llu,\"hours\":%u}\n", (unsigned long long)sl, (unsigned long long)wl, HOURS);
}
