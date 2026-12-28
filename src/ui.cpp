// lg_ui: control panel for LogGuard in the browser (Windows).
//
//   lg_ui [--port 8070] [--data-dir data] [--auth-lines 24000000] [--siem-lines 12000000] [--no-browser] [--port-shift 0]
//
// It starts and supervises the other LogGuard programs of this PC, runs jobs,
// checks every report against the sequential program and keeps the results.
// Security: it listens on 127.0.0.1 only, accepts changes only from its own
// page (Host check + X-LogGuard header, which another web site cannot send),
// and builds every command itself from checked values.
#ifndef _WIN32
#include <cstdio>
int main() { fprintf(stderr, "lg_ui runs on Windows only; use the command line programs here\n"); return 1; }
#else
#include "http.hpp"
#include <iphlpapi.h>
#include <psapi.h>
#include <shellapi.h>
#include <ctime>
#include <functional>
#include <map>
#if __has_include("panel_html.inc")
#include "panel_html.inc"
#else
static const char* const PANEL_HTML[] = {"<h1>panel not embedded</h1>", nullptr};
#endif
using namespace lg;
using std::string;
typedef std::vector<string> Strs;

// ------------------------------------------------------------ small helpers
static const string DIRP = "panel/", LOGS = "panel/logs/";
static string g_data = "data";
static u64 g_auth_lines, g_siem_lines;
static int g_shift = 0;   // moves every port, so that two panels can run on one PC (used by the tests)
static string P(int port) { return std::to_string(port + g_shift); }
static string auth() { return g_data + "/auth.log"; }
static string siem() { return g_data + "/siem_ssh.log," + g_data + "/siem_web.log"; }
static u64 fsize(const string& p) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExA(p.c_str(), GetFileExInfoStandard, &d)) return 0;
    return ((u64)d.nFileSizeHigh << 32) | d.nFileSizeLow;
}
static string slurp(const string& p, size_t tail = 0) {
    string s; FILE* f = fopen(p.c_str(), "rb");
    if (!f) return s;
    if (tail) { _fseeki64(f, 0, SEEK_END); long long n = _ftelli64(f); _fseeki64(f, n > (long long)tail ? n - (long long)tail : 0, SEEK_SET); }
    char b[1 << 16]; size_t n;
    while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
    fclose(f);
    return s;
}
static void spill(const string& p, const string& s, const char* mode = "wb") { FILE* f = fopen(p.c_str(), mode); if (f) { fwrite(s.data(), 1, s.size(), f); fclose(f); } }
static double jget(const string& js, const string& key, double def = 0) {
    size_t i = js.find("\"" + key + "\":");
    return i == string::npos ? def : atof(js.c_str() + i + key.size() + 3);
}
static string jgets(const string& js, const string& key) {
    string k = "\"" + key + "\":\""; size_t i = js.find(k);
    if (i == string::npos) return "";
    i += k.size(); return js.substr(i, js.find('"', i) - i);
}
static bool valid_ip(const string& s) { in_addr a; return !s.empty() && s.size() < 16 && inet_pton(AF_INET, s.c_str(), &a) == 1; }
static string last_line(const string& s) {
    size_t e = s.find_last_not_of("\r\n"); if (e == string::npos) return "";
    size_t b = s.find_last_of("\r\n", e); return s.substr(b == string::npos ? 0 : b + 1, e - (b == string::npos ? 0 : b + 1) + 1);
}
// the first three fields of each alert identify it (rule, subject, first minute)
static Strs alert_keys(const string& rep) {
    Strs v; size_t i = 0;
    while (i < rep.size()) {
        size_t e = rep.find('\n', i); if (e == string::npos) e = rep.size();
        string l = rep.substr(i, e - i); i = e + 1;
        size_t a = l.find('|'), b = a == string::npos ? a : l.find('|', a + 1);
        if (b == string::npos || a == 0 || b + 1 >= l.size() || !isdigit((unsigned char)l[b + 1])) continue;
        bool up = true; for (size_t k = 0; k < a; k++) up = up && (isupper((unsigned char)l[k]) || l[k] == '_');
        if (up) { size_t c = l.find('|', b + 1); v.push_back(l.substr(0, c)); }
    }
    std::sort(v.begin(), v.end());
    return v;
}

// ---------------------------------------------------------------- processes
struct Proc {
    HANDLE h = nullptr; DWORD code = 0;
    bool running() {
        if (!h) return false;
        if (WaitForSingleObject(h, 0) == WAIT_TIMEOUT) return true;
        GetExitCodeProcess(h, &code); CloseHandle(h); h = nullptr; return false;
    }
    void kill() { if (h) { TerminateProcess(h, 9); WaitForSingleObject(h, 3000); GetExitCodeProcess(h, &code); CloseHandle(h); h = nullptr; } }
};
static bool spawn(Proc& p, const string& exe, const Strs& args, const string& log) {
    string cmd = "bin\\" + exe + ".exe";
    if (exe == "netsh") { char d[MAX_PATH]; GetSystemDirectoryA(d, MAX_PATH); cmd = string(d) + "\\netsh.exe"; }
    string app = cmd; cmd = "\"" + cmd + "\"";
    for (auto& x : args) cmd += " \"" + x + "\"";   // values are checked: no quotes, no trailing backslash
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    auto open = [&](const string& f) { return CreateFileA(f.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); };
    HANDLE o = open(LOGS + log + ".out"), e = open(LOGS + log + ".log");
    STARTUPINFOA si{}; si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = o; si.hStdError = e;
    PROCESS_INFORMATION pi{}; std::vector<char> c(cmd.begin(), cmd.end()); c.push_back(0);
    BOOL ok = CreateProcessA(app.c_str(), c.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(o); CloseHandle(e);
    if (!ok) return false;
    CloseHandle(pi.hThread); p.h = pi.hProcess; return true;
}
static int run_wait(const string& exe, const Strs& args, const string& log) {
    Proc p; if (!spawn(p, exe, args, log)) return -1;
    while (p.running()) Sleep(50);
    return (int)p.code;
}

// -------------------------------------------------------------------- state
struct Prog { string name, exe; Proc p; double t_spawn = -10; int starts = 0; };
struct Node { bool want = false; std::vector<Prog> progs; };
struct Row { string when, kind, cluster; int nodes = 0; double t = 0, lines = 0, alerts = 0; int correct = -1, losses = 0; double base = 0; string note; };
struct Job { string kind, id, note, cmd; int nodes = 0, crash = 0; double rate = 0, t0 = 0, t1 = 0; bool running = false, stop = false, slow = false; };
struct Check { string state, how, a, b; double na = 0, nb = 0, ms = 0; bool ok = false; };   // report of the job (a) against the correct answer (b)
struct Step { string name, file; double expect = 0, t0 = 0, t1 = 0; };
static std::mutex G;
static bool lan = false, slow_now = false, have_ref = false, fw_open = false;
static int me = 1; static string ips[4]; static bool online[4];
static Node node[4]; static Job job; static Proc jobp; static string status_json, prep, prep_err; static bool prep_busy = false;
static Check chk; static std::vector<Step> psteps; static double cpu_pct = 0, ram_used = 0, ram_all = 0;
static double t_seq = 0, t_siem = 0; static std::vector<Row> rows;
static string ip_of(int i) { return lan ? ips[i] : "127.0.0.1"; }
static int hw() { return (int)std::max(1u, std::thread::hardware_concurrency()); }
static int node_threads() { return lan ? hw() : std::max(2, std::min(8, hw() / 3)); }
static bool have_data() { return fsize(auth()) && fsize(g_data + "/siem_ssh.log") && fsize(g_data + "/siem_web.log"); }

static void save_cfg() {
    spill(DIRP + "config.txt", string("lan=") + (lan ? "1" : "0") + "\nme=" + std::to_string(me) + "\nip1=" + ips[1] + "\nip2=" + ips[2] + "\nip3=" + ips[3] + "\n");
}
static void load_cfg() {
    string s = slurp(DIRP + "config.txt");
    auto g = [&](const string& k) { size_t i = s.find(k + "="); if (i == string::npos) return string(); i += k.size() + 1; return s.substr(i, s.find('\n', i) - i); };
    lan = g("lan") == "1"; me = std::max(1, std::min(3, atoi(g("me").c_str())));
    for (int i = 1; i <= 3; i++) { string v = g("ip" + std::to_string(i)); ips[i] = valid_ip(v) ? v : ""; }
}
static string data_id() { return std::to_string(fsize(auth())) + "," + std::to_string(fsize(g_data + "/siem_ssh.log")) + "," + std::to_string(fsize(g_data + "/siem_web.log")); }
static void load_ref() {
    string s = slurp(DIRP + "baseline.txt"); double a = 0, b = 0; char id[200] = "";
    have_ref = sscanf(s.c_str(), "%lf %lf %199s", &a, &b, id) == 3 && have_data() && data_id() == id && fsize(DIRP + "ref_batch.txt") && fsize(DIRP + "ref_siem.txt");
    t_seq = have_ref ? a : 0; t_siem = have_ref ? b : 0;
}

static Strs prog_args(const string& name, int i) {
    const string th = std::to_string(node_threads()), nm = "PC" + std::to_string(i), one = ip_of(1), two = valid_ip(ip_of(2)) ? ip_of(2) : one;
    Strs a;
    if (name == "worker") { a = {"--coord", one + ":" + P(5555), "--data", auth(), "--threads", th, "--name", nm, "--serve", "--allow-test-crash"}; if (slow_now) { a.push_back("--slow"); a.push_back("18"); } }
    else if (name == "ha") a = {"--coord", one + ":" + P(5565) + "," + two + ":" + P(5566), "--data", auth(), "--threads", th, "--name", nm, "--serve"};
    else if (name == "mr") { a = {"node", "--coord", one + ":" + P(5600), "--data", siem(), "--threads", th, "--name", nm, "--allow-test-crash"}; if (!lan) { a.push_back("--data-bind"); a.push_back("127.0.0.1"); } }
    else if (name == "detector") a = {"detector", "--port", P(5800 + i), "--threads", "4", "--serve", "--bind", lan ? "0.0.0.0" : "127.0.0.1"};
    else a = {"--data", auth(), "--port", P(5566), "--expect", "3", "--standby-of", one + ":" + P(5565), "--out", DIRP + "standby_report.txt", "--http", P(8091), "--http-linger", "6", "--http-bind", lan ? "0.0.0.0" : "127.0.0.1", "--bind", lan ? "0.0.0.0" : "127.0.0.1"};
    return a;
}
static void node_on(int i) {
    node[i].want = true;
    if (!node[i].progs.empty()) return;
    auto add = [&](const char* n, const char* e) { Prog p; p.name = n; p.exe = e; node[i].progs.push_back(p); };
    add("worker", "lg_worker"); add("ha", "lg_worker"); add("mr", "lg_mr"); add("detector", "lg_stream");
    if (i == 2) add("standby", "lg_coord");
}
static void node_off(int i) { node[i].want = false; for (auto& p : node[i].progs) p.p.kill(); node[i].progs.clear(); }
static void nodes_off() { for (int i = 1; i <= 3; i++) node_off(i); }

static void supervise() {
    for (;; Sleep(150)) {
        std::lock_guard<std::mutex> l(G);
        for (int i = 1; i <= 3; i++) if (node[i].want) for (auto& p : node[i].progs) {
            if (p.p.running()) continue;
            if (job.running && job.crash == i && p.starts) continue;   // a crashed node stays down until the job ends
            if (now_s() - p.t_spawn < 0.5) continue;
            p.t_spawn = now_s(); p.starts++;
            spawn(p.p, p.exe, prog_args(p.name, i), "pc" + std::to_string(i) + "_" + p.name);
        }
    }
}
static string http_get(const string& ip, int port, const string& path) {
    sock_t s = tcp_connect(ip, port); if (s == LG_BADSOCK) return "";
    set_recv_timeout(s, 1500); set_send_timeout(s, 1500);
    string q = "GET " + path + " HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n", r; char b[8192]; int n;
    if (send_all(s, q.data(), q.size())) while ((n = (int)::recv(s, b, sizeof b, 0)) > 0) r.append(b, (size_t)n);
    LG_CLOSESOCK(s);
    size_t i = r.find("\r\n\r\n"); return i == string::npos ? "" : r.substr(i + 4);
}
static bool port_open(const string& ip, int port, int ms) {
    sock_t s = ::socket(AF_INET, SOCK_STREAM, 0); u_long nb = 1; ioctlsocket(s, FIONBIO, &nb);
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons((u_short)port); inet_pton(AF_INET, ip.c_str(), &a.sin_addr);
    ::connect(s, (sockaddr*)&a, sizeof a);
    fd_set w; FD_ZERO(&w); FD_SET(s, &w); timeval tv{ms / 1000, (ms % 1000) * 1000};
    bool ok = select(0, nullptr, &w, nullptr, &tv) > 0; LG_CLOSESOCK(s); return ok;
}
static void probe() {
    for (int k = 0;; k++, Sleep(2500)) {
        string ip[4]; bool go;
        { std::lock_guard<std::mutex> l(G); go = lan && !job.running; for (int i = 1; i <= 3; i++) ip[i] = i == me ? "" : ips[i]; }
        if (go) for (int i = 1; i <= 3; i++) if (!ip[i].empty()) { bool on = port_open(ip[i], 5800 + i + g_shift, 900); std::lock_guard<std::mutex> l(G); if (ips[i] == ip[i]) online[i] = on; }
        if (k % 3 == 0) { bool f = run_wait("netsh", {"advfirewall", "firewall", "show", "rule", "name=LogGuard lab"}, "firewall") == 0; std::lock_guard<std::mutex> l(G); fw_open = f; }
    }
}

// load of this PC, once per second
static void sysmon() {
    auto u = [](const FILETIME& f) { return ((u64)f.dwHighDateTime << 32) | f.dwLowDateTime; }; u64 i0 = 0, a0 = 0;
    for (;; Sleep(1000)) {
        FILETIME i, k, us; MEMORYSTATUSEX m{}; m.dwLength = sizeof m;
        if (!GetSystemTimes(&i, &k, &us) || !GlobalMemoryStatusEx(&m)) continue;
        u64 all = u(k) + u(us), idle = u(i);   // kernel time contains idle time
        std::lock_guard<std::mutex> l(G);
        if (a0 && all > a0) cpu_pct = 100.0 * (1 - (double)(idle - i0) / (double)(all - a0));
        a0 = all; i0 = idle; ram_all = (double)m.ullTotalPhys; ram_used = (double)(m.ullTotalPhys - m.ullAvailPhys);
    }
}

// --------------------------------------------------------------------- data
static void prepare(bool create) {
    auto stage = [](const string& s, size_t k) { std::lock_guard<std::mutex> l(G); prep = s; double n = now_s(); if (k && k <= psteps.size()) psteps[k - 1].t1 = n; if (k < psteps.size()) psteps[k].t0 = n; };
    {
        std::lock_guard<std::mutex> l(G); psteps.clear();
        if (create) { psteps.push_back({"Create the SSH log of failed logins", "auth.log", (double)g_auth_lines * 107}); psteps.push_back({"Create the SSH and web logs for all rules", "siem_ssh.log,siem_web.log", (double)g_siem_lines * 226}); }
        psteps.push_back({"Work out the correct answer for the failed logins, one thread", "", 0}); psteps.push_back({"Work out the correct answer for all rules, one thread", "", 0});
    }
    const size_t k0 = create ? 2 : 0;
    auto fail = [](const string& s) { std::lock_guard<std::mutex> l(G); prep_err = s; prep_busy = false; prep = ""; };
    if (create) {
        CreateDirectoryA(g_data.c_str(), nullptr); DeleteFileA((DIRP + "baseline.txt").c_str());
        stage("Creating the SSH log (1 of 4)", 0);
        if (run_wait("lg_gen", {"--lines", std::to_string(g_auth_lines), "--out", auth()}, "data_auth")) return fail("The SSH log could not be created. Is there enough free disk space?");
        stage("Creating the SSH and web logs for all rules (2 of 4)", 1);
        if (run_wait("lg_gensiem", {"--ssh-lines", std::to_string(g_siem_lines), "--web-lines", std::to_string(g_siem_lines), "--out-ssh", g_data + "/siem_ssh.log", "--out-web", g_data + "/siem_web.log", "--truth", g_data + "/truth.tsv"}, "data_siem")) return fail("The SSH and web logs could not be created. Is there enough free disk space?");
    }
    stage("Correct answer for the failed-login job, one thread (3 of 4)", k0);
    if (run_wait("lg_seq", {"--data", auth(), "--out", DIRP + "ref_batch.txt"}, "ref_batch")) return fail("The sequential program failed. See Logs, ref_batch.");
    stage("Correct answer for all rules, one thread (4 of 4)", k0 + 1);
    if (run_wait("lg_mr", {"local", "--data", siem(), "--threads", "1", "--out", DIRP + "ref_siem.txt"}, "ref_siem")) return fail("The sequential program failed. See Logs, ref_siem.");
    char b[300]; snprintf(b, sizeof b, "%.4f %.4f %s\n", jget(slurp(LOGS + "ref_batch.out"), "t_total"), jget(slurp(LOGS + "ref_siem.out"), "t_total"), data_id().c_str());
    spill(DIRP + "baseline.txt", b);
    std::lock_guard<std::mutex> l(G); load_ref(); prep = ""; prep_busy = false; psteps.back().t1 = now_s();
}
static string start_prepare(bool create) {   // G is held
    if (prep_busy) return "The data is already being prepared.";
    if (job.running) return "A job is running. Stop it first.";
    if (create) {
        ULARGE_INTEGER fr{}; GetDiskFreeSpaceExA(".", &fr, nullptr, nullptr);
        double need = (double)g_auth_lines * 107 + (double)g_siem_lines * 226 - (double)(fsize(auth()) + fsize(g_data + "/siem_ssh.log") + fsize(g_data + "/siem_web.log"));
        if ((double)fr.QuadPart < need + 1e9) return "Not enough free disk space: about " + std::to_string((int)(need / 1e9) + 1) + " GB are needed.";
        nodes_off(); have_ref = false;
    }
    prep_busy = true; prep_err = ""; prep = "Starting"; std::thread(prepare, create).detach(); return "";
}

// --------------------------------------------------------------------- jobs
static string clock_now() { time_t t = time(nullptr); tm b; localtime_s(&b, &t); char s[40]; strftime(s, sizeof s, "%Y-%m-%d %H:%M:%S", &b); return s; }
static void add_row(const Row& r) {
    if (!fsize(DIRP + "results.csv")) spill(DIRP + "results.csv", "time,job,cluster,nodes,seconds,lines,alerts,correct,nodes_lost,sequential_seconds,note\n");
    char b[600]; snprintf(b, sizeof b, "%s,%s,%s,%d,%.4f,%.0f,%.0f,%s,%d,%.4f,%s\n", r.when.c_str(), r.kind.c_str(), r.cluster.c_str(), r.nodes, r.t, r.lines, r.alerts, r.correct < 0 ? "-" : r.correct ? "yes" : "no", r.losses, r.base, r.note.c_str());
    spill(DIRP + "results.csv", b, "ab"); rows.push_back(r);
}
static void load_rows() {
    string s = slurp(DIRP + "results.csv"); size_t i = s.find('\n');
    while (i != string::npos && i + 1 < s.size()) {
        size_t e = s.find('\n', i + 1); string l = s.substr(i + 1, e == string::npos ? e : e - i - 1); i = e;
        Strs f; size_t p = 0; for (int k = 0; k < 10; k++) { size_t c = l.find(',', p); if (c == string::npos) break; f.push_back(l.substr(p, c - p)); p = c + 1; }
        if (f.size() < 10) continue;
        Row r; r.when = f[0]; r.kind = f[1]; r.cluster = f[2]; r.nodes = atoi(f[3].c_str()); r.t = atof(f[4].c_str()); r.lines = atof(f[5].c_str()); r.alerts = atof(f[6].c_str());
        r.correct = f[7] == "yes" ? 1 : f[7] == "no" ? 0 : -1; r.losses = atoi(f[8].c_str()); r.base = atof(f[9].c_str()); r.note = l.substr(p); rows.push_back(r);
    }
}
static void job_thread(Job j) {
    const string out = DIRP + "report_" + j.kind + ".txt"; string st, err; int src_port = 8090 + g_shift; string src = "127.0.0.1"; bool died = false, killed = false; double t_dead = 0;
    for (;; Sleep(120)) {
        string s = http_get(src, src_port, "/api/status");
        bool run; { std::lock_guard<std::mutex> l(G);
            if (s.find("\"title\"") != string::npos && !(died && jget(s, "elapsed") <= 0 && jgets(s, "phase") != "done")) { st = s; status_json = s; }
            if (job.stop) { jobp.kill(); if (j.kind == "failover") for (int i = 1; i <= 3; i++) for (auto& p : node[i].progs) if (p.name == "standby" || p.name == "ha") p.p.kill(); break; }
            run = jobp.running();
            // the stream has no crash command: the local node itself is switched off
            if (j.kind == "stream" && j.crash && !killed && jget(st, "elapsed") > 8) { killed = true; for (auto& p : node[j.crash].progs) p.p.kill(); }
        }
        if (run) continue;
        if (j.kind != "failover") break;
        if (!died) { if (jobp.code != 3) { err = "The primary coordinator ended too early. See Logs, job."; break; } died = true; t_dead = now_s(); src = j.kind == "failover" ? ip_of(2) : src; src_port = 8091 + g_shift; continue; }
        if (jgets(s, "phase") == "done" && !jgets(s, "report_hash").empty()) break;
        if (now_s() - t_dead > 60) { err = "The standby did not finish the job within 60 s. See Logs, pc2_standby."; break; }
    }
    Row r; r.when = clock_now(); r.kind = j.kind; r.cluster = lan ? "network" : "one PC"; r.nodes = j.nodes;
    const string js = last_line(slurp(LOGS + "job.out"));
    if (err.empty() && j.kind != "failover" && (jobp.code != 0 || js.empty())) err = "The job program ended with an error. See Logs, job.";
    std::unique_lock<std::mutex> l(G); bool stopped = job.stop; double b1 = t_seq, b2 = t_siem; l.unlock();
    if (!stopped && err.empty()) {
        r.t = j.kind == "failover" ? jget(st, "elapsed") : jget(js, "t_total"); r.lines = j.kind == "failover" ? jget(st, "lines") : jget(js, "lines");
        r.alerts = jget(js, "alerts", jget(st, "n_alerts")); r.losses = (int)jget(js, "losses", jget(js, "failures"));
        r.base = j.slow || j.kind == "stream" || j.kind == "failover" ? 0 : j.kind == "shuffle" ? b2 : b1;
        l.lock(); chk = Check(); chk.state = "running"; l.unlock(); Check c; const double c0 = now_s();
        auto print = [](const string& a) { char h[24]; snprintf(h, sizeof h, "%016llx", (unsigned long long)fnv1a(a.data(), a.size())); return string(h); };
        const string want = slurp(DIRP + (j.kind == "batch" || j.kind == "failover" ? "ref_batch.txt" : "ref_siem.txt")), got = j.kind == "failover" ? "" : slurp(out);
        if (j.kind == "stream") { auto x = alert_keys(got), y = alert_keys(want); c.how = "alerts"; c.na = (double)x.size(); c.nb = (double)y.size(); c.ok = !x.empty() && x == y; string xs, ys; for (auto& k : x) xs += k + "\n"; for (auto& k : y) ys += k + "\n"; c.a = print(xs); c.b = print(ys); }
        else if (j.kind == "failover") { c.how = "fingerprint"; c.a = jgets(st, "report_hash"); c.b = print(want); c.ok = c.a == c.b; }
        else { c.how = "bytes"; c.na = (double)got.size(); c.nb = (double)want.size(); c.a = print(got); c.b = print(want); c.ok = !got.empty() && got == want; }
        c.ms = (now_s() - c0) * 1e3; c.state = "done"; r.correct = c.ok; l.lock(); chk = c; l.unlock();
        char n[120] = "";
        if (j.kind == "failover") snprintf(n, sizeof n, "primary killed; standby took over in %.2f s; time counted from the takeover", jget(st, "t_takeover"));
        else if (j.kind == "stream") snprintf(n, sizeof n, "median delay %.1f ms%s", jget(js, "lat_p50_ms"), r.losses ? "; node lost" : "");
        else snprintf(n, sizeof n, "%s%s", r.losses ? "node lost during the job" : "", j.slow ? (r.losses ? "; slowed down for viewing" : "slowed down for viewing") : "");
        r.note = n;
    }
    l.lock();
    if (!stopped && err.empty()) add_row(r);
    job.note = stopped ? "stopped" : err; job.t1 = now_s(); job.running = false;
}
static string start_job(const string& kind, int n, int crash, double rate, bool slow) {   // G is held
    if (job.running) return "A job is already running.";
    if (prep_busy) return "The data is still being prepared.";
    if (!have_data() || !have_ref) return "Prepare the data first.";
    if (n < 1 || n > 3 || crash < 0 || crash > n || rate < 0) return "Please check the job settings.";
    if (kind != "batch" && kind != "shuffle" && kind != "stream" && kind != "failover") return "Unknown job.";
    if (kind == "failover" && n < 2) return "This job needs at least two nodes.";
    if (crash && n < 2) return "With one node nobody could take over. Choose at least two nodes.";
    if (lan) {
        if (me != 1) return "Jobs are started on PC1. This is PC" + std::to_string(me) + ".";
        if (!node[1].want) return "Join the cluster on this PC first.";
        for (int i = 1; i <= n; i++) if (!valid_ip(ips[i])) return "The IP address of PC" + std::to_string(i) + " is missing.";
        for (int i = 2; i <= n; i++) if (!online[i]) return "PC" + std::to_string(i) + " does not answer. Join the cluster there first.";
        if (kind == "stream" && crash > 1) return "For the stream, switch the other PC off by hand while the job runs.";
    } else for (int i = 1; i <= n; i++) node_on(i);
    if (kind == "failover" && lan == false) node_on(2);
    if (kind != "batch") slow = false;
    if (slow != slow_now) { slow_now = slow; for (int i = 1; i <= 3; i++) for (auto& p : node[i].progs) if (p.name == "worker") p.p.kill(); }
    for (int i = 1; i <= 3; i++) for (auto& p : node[i].progs) if (!p.p.running()) p.starts = 0;   // down before the job: start it, also on the node that will crash
    const string bind = lan ? "0.0.0.0" : "127.0.0.1", N = std::to_string(n), out = DIRP + "report_" + kind + ".txt"; string allow, det;
    for (int i = 1; i <= n; i++) { allow += (i > 1 ? "," : "") + ("PC" + std::to_string(i)); det += (i > 1 ? "," : "") + ip_of(i) + ":" + P(5800 + i); }
    DeleteFileA(out.c_str()); Strs a; string exe = "lg_coord";
    if (kind == "batch") a = {"--data", auth(), "--expect", N, "--allow", allow, "--port", P(5555), "--bind", bind, "--task-mb", slow ? "32" : "64"};
    else if (kind == "failover") a = {"--data", auth(), "--expect", N, "--allow", allow, "--port", P(5565), "--bind", bind, "--ha", "--wait-standby", "--die-after-results", "8"};
    else if (kind == "shuffle") { exe = "lg_mr"; a = {"coord", "--data", siem(), "--expect", N, "--allow", allow, "--port", P(5600), "--bind", bind}; }
    else { exe = "lg_stream"; char rt[32]; snprintf(rt, sizeof rt, "%.0f", rate); a = {"agent", "--detectors", det, "--names", allow, "--data", siem(), "--rate", rt}; if (lan) { a.push_back("--ack-timeout"); a.push_back("5"); } }   // Wi-Fi may hold an answer back for seconds
    if (crash && kind == "batch") for (auto x : {string("--crash-worker"), "PC" + std::to_string(crash), string("--crash-after-results"), std::to_string(std::min<long long>(slow ? 20 : 8, (long long)(fsize(auth()) / ((slow ? 32LL : 64LL) << 20) / 3)))}) a.push_back(x);
    if (crash && kind == "shuffle") for (auto x : {string("--crash-node"), "PC" + std::to_string(crash), string("--crash-after-maps"), string("8")}) a.push_back(x);
    for (auto x : {string("--out"), out, string("--http"), P(8090), string("--http-linger"), string("1")}) a.push_back(x);
    Job j; j.kind = kind; j.nodes = n; j.crash = kind == "failover" ? 0 : crash; j.rate = rate; j.slow = slow; j.running = true; j.t0 = now_s(); j.id = std::to_string((u64)time(nullptr));
    j.cmd = exe; for (auto& x : a) j.cmd += " " + x;
    jobp.kill(); status_json = ""; chk = Check();
    if (!spawn(jobp, exe, a, "job")) return "The program bin\\" + exe + ".exe could not be started.";
    job = j; std::thread(job_thread, j).detach(); return "";
}

// --------------------------------------------------------------------- HTTP
static string my_ips() {   // addresses of adapters that lead to a router
    ULONG n = 32768; std::vector<char> b(n); string o;
    auto* p = (IP_ADAPTER_ADDRESSES*)b.data();
    if (GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS, nullptr, p, &n) != NO_ERROR) return "[]";
    for (; p; p = p->Next) if (p->OperStatus == IfOperStatusUp && p->FirstGatewayAddress && p->IfType != IF_TYPE_SOFTWARE_LOOPBACK)
        for (auto* u = p->FirstUnicastAddress; u; u = u->Next) { char s[64]; inet_ntop(AF_INET, &((sockaddr_in*)u->Address.lpSockaddr)->sin_addr, s, sizeof s); o += (o.empty() ? "" : ",") + jstr(s); }
    return "[" + o + "]";
}
static string b2s(bool b) { return b ? "true" : "false"; }
static u64 memory(HANDLE h) { PROCESS_MEMORY_COUNTERS m{}; m.cb = sizeof m; return K32GetProcessMemoryInfo(h, &m, sizeof m) ? m.WorkingSetSize : 0; }
static string state_json() {
    static string host; if (host.empty()) { char h[256] = ""; gethostname(h, sizeof h); host = h; }
    const string addr = my_ips(); ULARGE_INTEGER fr{}; GetDiskFreeSpaceExA(".", &fr, nullptr, nullptr);
    std::lock_guard<std::mutex> l(G);
    string o = "{\"host\":" + jstr(host) + ",\"threads\":" + jint((u64)hw()) + ",\"ips\":" + addr + ",\"lan\":" + b2s(lan) + ",\"me\":" + std::to_string(me) + ",\"firewall\":" + b2s(fw_open) + ",\"free\":" + jint(fr.QuadPart) + ",\"pcs\":[";
    for (int i = 1; i <= 3; i++) {
        string pr; int up = 0;
        for (auto& p : node[i].progs) { bool r = p.p.running(); up += r; pr += (pr.empty() ? "" : ",") + ("{\"name\":" + jstr(p.name)) + ",\"up\":" + b2s(r) + ",\"starts\":" + std::to_string(p.starts) + ",\"pid\":" + std::to_string(r ? GetProcessId(p.p.h) : 0) + ",\"mem\":" + jint(r ? memory(p.p.h) : 0) + "}"; }
        bool local = !lan || i == me;
        o += string(i > 1 ? "," : "") + "{\"ip\":" + jstr(ips[i]) + ",\"local\":" + b2s(local) + ",\"on\":" + b2s(local ? node[i].want && up > 0 : online[i]) + ",\"threads\":" + std::to_string(local ? node_threads() : 0) + ",\"programs\":[" + pr + "]}";
    }
    o += "],\"data\":{\"ready\":" + b2s(have_data() && have_ref) + ",\"exists\":" + b2s(have_data()) + ",\"busy\":" + b2s(prep_busy) + ",\"stage\":" + jstr(prep) + ",\"error\":" + jstr(prep_err) + ",\"t_seq\":" + jnum(t_seq) + ",\"t_siem\":" + jnum(t_siem) +
         ",\"auth_lines\":" + jint(g_auth_lines) + ",\"siem_lines\":" + jint(g_siem_lines) + ",\"files\":[";
    const char* fs[3] = {"auth.log", "siem_ssh.log", "siem_web.log"};
    for (int i = 0; i < 3; i++) o += string(i ? "," : "") + "{\"name\":\"" + fs[i] + "\",\"size\":" + jint(fsize(g_data + "/" + fs[i])) + "}";
    o += "],\"steps\":[";
    for (size_t i = 0; i < psteps.size(); i++) {
        auto& s = psteps[i]; double have = 0; size_t b = 0;
        while (b < s.file.size()) { size_t e = s.file.find(',', b); if (e == string::npos) e = s.file.size(); have += (double)fsize(g_data + "/" + s.file.substr(b, e - b)); b = e + 1; }
        const bool run = s.t0 > 0 && s.t1 <= 0;
        o += string(i ? "," : "") + "{\"name\":" + jstr(s.name) + ",\"state\":\"" + (s.t1 > 0 ? "done" : run ? prep_busy ? "run" : "failed" : "wait") + "\",\"sec\":" + jnum(s.t1 > 0 ? s.t1 - s.t0 : run ? now_s() - s.t0 : 0) + ",\"written\":" + jnum(s.t0 > 0 ? have : 0) + ",\"expect\":" + jnum(s.expect) + "}";
    }
    o += "]},\"sys\":{\"cpu\":" + jnum(cpu_pct) + ",\"ram_used\":" + jnum(ram_used) + ",\"ram_all\":" + jnum(ram_all) + "},\"check\":{\"state\":" + jstr(chk.state) + ",\"how\":" + jstr(chk.how) + ",\"ok\":" + b2s(chk.ok) + ",\"a\":" + jstr(chk.a) + ",\"b\":" + jstr(chk.b) + ",\"na\":" + jnum(chk.na) + ",\"nb\":" + jnum(chk.nb) + ",\"ms\":" + jnum(chk.ms) + "}";
    o += ",\"job\":{\"cmd\":" + jstr(job.cmd) + ",\"slow\":" + b2s(job.slow) + ",\"wall\":" + jnum(job.kind.empty() ? 0 : (job.running ? now_s() : job.t1) - job.t0) + ",\"kind\":" + jstr(job.kind) + ",\"id\":" + jstr(job.id) + ",\"running\":" + b2s(job.running) + ",\"nodes\":" + std::to_string(job.nodes) + ",\"crash\":" + std::to_string(job.crash) + ",\"note\":" + jstr(job.note) + "},\"rows\":[";
    for (size_t i = rows.size() > 200 ? rows.size() - 200 : 0, k = 0; i < rows.size(); i++, k++) {
        auto& r = rows[i];
        o += string(k ? "," : "") + "{\"when\":" + jstr(r.when) + ",\"kind\":" + jstr(r.kind) + ",\"cluster\":" + jstr(r.cluster) + ",\"nodes\":" + std::to_string(r.nodes) + ",\"t\":" + jnum(r.t) + ",\"lines\":" + jnum(r.lines) + ",\"alerts\":" + jnum(r.alerts) +
             ",\"correct\":" + std::to_string(r.correct) + ",\"losses\":" + std::to_string(r.losses) + ",\"base\":" + jnum(r.base) + ",\"note\":" + jstr(r.note) + "}";
    }
    return o + "]}";
}
static string field(const string& body, const string& k) {   // a=b&c=d; the page sends only plain characters
    size_t i = 0; while (i < body.size()) { size_t e = body.find('&', i); if (e == string::npos) e = body.size(); if (body.compare(i, k.size() + 1, k + "=") == 0) return body.substr(i + k.size() + 1, e - i - k.size() - 1); i = e + 1; }
    return "";
}
static string change(const string& path, const string& b) {   // returns an error text, "" if done
    std::unique_lock<std::mutex> l(G);
    auto num = [&](const char* k) { return atoi(field(b, k).c_str()); };
    if (path == "/api/job/start") return start_job(field(b, "kind"), num("nodes"), num("crash"), atof(field(b, "rate").c_str()), num("slow") == 1);
    if (path == "/api/job/stop") { if (!job.running) return "No job is running."; job.stop = true; return ""; }
    if (path == "/api/data") return start_prepare(field(b, "create") == "1");
    if (path == "/api/node") {
        int i = num("n"); if (i < 1 || i > 3 || (lan && i != me)) return "This node is not on this PC.";
        if (field(b, "on") != "1") { node_off(i); return ""; }
        if (!have_data()) return "Prepare the data on this PC first.";
        if (prep_busy) return "The data is still being prepared.";
        if (job.running && job.crash == i) return "This node comes back when the job has ended.";
        if (lan && !valid_ip(ips[1])) return "Enter the IP address of PC1 first.";
        node_on(i); return "";
    }
    if (path == "/api/settings") {
        if (job.running) return "A job is running. Stop it first.";
        bool nl = field(b, "lan") == "1"; int m = num("me"); string v[4]; if (m < 1 || m > 3) return "Choose which PC this is.";
        for (int i = 1; i <= 3; i++) { v[i] = field(b, ("ip" + std::to_string(i)).c_str()); if (!v[i].empty() && !valid_ip(v[i])) return "The IP address of PC" + std::to_string(i) + " is not valid."; }
        if (nl && (v[1].empty() || v[2].empty())) return "Enter the IP addresses of PC1 and PC2.";
        for (int i = 1; nl && i <= 3; i++) for (int k = i + 1; k <= 3; k++) if (!v[i].empty() && v[i] == v[k]) return "PC" + std::to_string(i) + " and PC" + std::to_string(k) + " have the same IP address.";
        nodes_off(); lan = nl; me = m; for (int i = 1; i <= 3; i++) { ips[i] = v[i]; online[i] = false; } save_cfg(); return "";
    }
    if (path == "/api/firewall") {   // Windows asks the user for permission (UAC)
        l.unlock();
        const bool add = field(b, "open") == "1";
        const char* args = add ? "advfirewall firewall add rule name=\"LogGuard lab\" dir=in action=allow protocol=TCP localport=5555-6100,8091 remoteip=localsubnet" : "advfirewall firewall delete rule name=\"LogGuard lab\"";
        if ((INT_PTR)ShellExecuteA(nullptr, "runas", "netsh", args, nullptr, SW_HIDE) <= 32) return "Windows did not allow the change.";
        for (int i = 0; i < 20; i++) { Sleep(300); bool f = run_wait("netsh", {"advfirewall", "firewall", "show", "rule", "name=LogGuard lab"}, "firewall2") == 0; if (f == add) { l.lock(); fw_open = f; return ""; } }
        return "The firewall rule did not change.";
    }
    if (path == "/api/quit") { nodes_off(); jobp.kill(); std::thread([] { Sleep(400); ExitProcess(0); }).detach(); return ""; }
    return "Unknown request.";
}
static int g_port = 8070;
static void serve(sock_t c) {
    set_recv_timeout(c, 3000); set_send_timeout(c, 5000);
    string q; char buf[4096]; size_t h;
    while ((h = q.find("\r\n\r\n")) == string::npos) { int r = q.size() < 16384 ? (int)::recv(c, buf, sizeof buf, 0) : 0; if (r <= 0) { LG_CLOSESOCK(c); return; } q.append(buf, (size_t)r); }
    string head = q.substr(0, h + 2), low = head; for (auto& x : low) x = (char)tolower((unsigned char)x);
    auto hdr = [&](const string& k) { size_t i = low.find("\r\n" + k + ":"); if (i == string::npos) return string(); i += k.size() + 3; while (low[i] == ' ') i++; return low.substr(i, low.find("\r\n", i) - i); };
    string method = head.substr(0, head.find(' ')), url = head.substr(method.size() + 1); url = url.substr(0, url.find(' '));
    string path = url.substr(0, url.find('?')), query = path.size() < url.size() ? url.substr(path.size() + 1) : "";
    string code = "200 OK", type = "application/json", body, extra; const string host = hdr("host"), PT = std::to_string(g_port);
    if (host != "localhost:" + PT && host != "127.0.0.1:" + PT) { code = "403 Forbidden"; body = "{}"; }
    else if (method == "POST") {
        size_t n = (size_t)std::min(8192, std::max(0, atoi(hdr("content-length").c_str()))); string b = q.substr(h + 4);
        while (b.size() < n) { int r = (int)::recv(c, buf, sizeof buf, 0); if (r <= 0) break; b.append(buf, (size_t)r); }
        if (hdr("x-logguard") != "1") { code = "403 Forbidden"; body = "{\"error\":\"Not allowed.\"}"; }
        else { string e = change(path, b); if (!e.empty()) code = "409 Conflict"; body = "{\"error\":" + jstr(e) + "}"; }
    } else if (method != "GET") { code = "405 Method Not Allowed"; body = "{}"; }
    else if (path == "/" || path == "/live") { type = "text/html; charset=utf-8"; for (const char* const* p = path == "/" ? PANEL_HTML : DASHBOARD_HTML; *p; p++) body += *p; }
    else if (path == "/api/state") body = state_json();
    else if (path == "/api/status") { std::lock_guard<std::mutex> l(G); body = status_json.empty() ? "{}" : status_json; }
    else if (path == "/api/results.csv") { type = "text/csv"; extra = "Content-Disposition: attachment; filename=logguard_results.csv\r\n"; body = slurp(DIRP + "results.csv"); }
    else if (path == "/api/report") {
        string k = field(query, "k"); type = "text/plain; charset=utf-8";
        if (k == "batch" || k == "shuffle" || k == "stream") body = slurp(DIRP + "report_" + k + ".txt");
        if (body.empty()) { code = "404 Not Found"; body = "There is no report yet."; } else extra = "Content-Disposition: attachment; filename=report_" + k + ".txt\r\n";
    } else if (path == "/api/log") {
        string f = field(query, "f"); type = "text/plain; charset=utf-8"; bool ok = !f.empty() && f.size() < 40; for (char x : f) ok = ok && (isalnum((unsigned char)x) || x == '_');
        if (ok) body = slurp(LOGS + f + ".log", 20000) + slurp(LOGS + f + ".out", 4000); else code = "404 Not Found";
    } else { code = "404 Not Found"; body = "{}"; }
    string r = "HTTP/1.1 " + code + "\r\nContent-Type: " + type + "\r\nContent-Length: " + std::to_string(body.size()) + "\r\n" + extra + "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: SAMEORIGIN\r\nConnection: close\r\n\r\n";
    if (send_all(c, r.data(), r.size())) send_all(c, body.data(), body.size());
    ::shutdown(c, SD_SEND); while (::recv(c, buf, sizeof buf, 0) > 0) {}
    LG_CLOSESOCK(c);
}

int main(int argc, char** argv) {
    Args a(argc, argv); net_init();
    wchar_t ex[MAX_PATH]; GetModuleFileNameW(nullptr, ex, MAX_PATH);   // work from the folder above bin
    for (int k = 0; k < 2; k++) if (wchar_t* s = wcsrchr(ex, L'\\')) *s = 0;
    SetCurrentDirectoryW(ex);
    g_port = (int)a.num("--port", 8070); g_shift = (int)a.num("--port-shift", 0); g_data = a.get("--data-dir", "data"); g_auth_lines = (u64)a.num("--auth-lines", 24000000); g_siem_lines = (u64)a.num("--siem-lines", 12000000);
    const string url = "http://localhost:" + std::to_string(g_port) + "/"; const bool show = !a.has("--no-browser");
    if (port_open("127.0.0.1", g_port, 300)) { printf("The control panel is already open: %s\n", url.c_str()); if (show) ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOW); return 0; }
    CreateDirectoryA("panel", nullptr); CreateDirectoryA("panel/logs", nullptr);
    // Windows ends every program started from here as soon as this program is gone, however it ended.
    HANDLE jb = CreateJobObjectA(nullptr, nullptr); JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{}; li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(jb, JobObjectExtendedLimitInformation, &li, sizeof li);
    if (show) ShellExecuteA(nullptr, "open", "explorer.exe", url.c_str(), nullptr, SW_SHOW);   // before the job object: the browser must outlive the panel
    AssignProcessToJobObject(jb, GetCurrentProcess());
    load_cfg(); load_ref(); load_rows();
    sock_t ls = tcp_listen("127.0.0.1", g_port); if (ls == LG_BADSOCK) { printf("Port %d is busy.\n", g_port); return 1; }
    SetConsoleTitleA("LogGuard control panel"); printf("LogGuard control panel: %s\nKeep this window open. Closing it switches this PC off in the cluster.\n", url.c_str()); fflush(stdout);
    std::thread(supervise).detach(); std::thread(probe).detach(); std::thread(sysmon).detach();
    if (have_data() && !have_ref) { std::lock_guard<std::mutex> l(G); start_prepare(false); }
    for (;;) { sock_t c = accept(ls, nullptr, nullptr); if (c != LG_BADSOCK) std::thread(serve, c).detach(); }
}
#endif
