// Stage-wise ("subtractive") profiler for the sequential prototype.
// Runs the pipeline with cumulative stages switched on and reports the time
// of each; the difference between consecutive stages is the cost of the
// stage that was added.  (gprof sampling does not work reliably with MinGW
// on Windows 11, so we instrument explicitly.)
//
// Usage: lg_prof --data auth.log [--reps 3]
#include "common.hpp"

using namespace lg;

template <int STAGE>
static double run(const std::string& path, u64& sink) {
    double t0 = now_s();
    FILE* f = fopen(path.c_str(), "rb");
    const size_t CH = 32u << 20;
    std::vector<char> buf(CH + MAX_LINE * 2);
    size_t carry = 0;
    Agg agg;
    FlatMap<IpStat> ipm(1024);
    FlatMap<HourStat> hr(64);
    FlatMap<UserStat> us(256);
    FlatMap<u32> pairs(1024), ipmin(1024);
    u64 cnt = 0;
    auto line = [&](const char* s, const char* e) {
        if (STAGE == 1) { cnt += (u64)(e - s); return; }
        Event ev = parse_line(s, e);
        if (STAGE == 2) { cnt += ev.kind + ev.ip; return; }
        if (STAGE >= 6) { agg.add_event(ev); return; }
        if (ev.kind < K_FAIL) return;
        IpStat& st = ipm[ev.ip]; st.fails++;  // stage 3: per-IP + hourly + per-user maps
        hr[ev.minute / 60].fails++;
        u64 uh = fnv1a(ev.user, ev.ulen);
        UserStat& u = us[uh]; if (u.name.empty()) u.name.assign(ev.user, ev.ulen); u.fails++;
        if (STAGE >= 4) pairs[pair_key(uh, ev.ip)] = ev.ip;                                // + distinct-user set
        if (STAGE >= 5 && ev.kind != K_SUCCESS) ipmin[((u64)ev.ip << 32) | ev.minute]++;   // + (ip,minute) map
    };
    for (;;) {
        size_t n = fread(buf.data() + carry, 1, CH, f);
        size_t total = carry + n;
        if (n == 0) break;
        if (STAGE == 0) { cnt += n; continue; }
        size_t i = 0;
        for (;;) {
            const char* s = buf.data() + i;
            const char* nl = (const char*)memchr(s, '\n', total - i);
            if (!nl) break;
            line(s, nl);
            i = (size_t)(nl - buf.data()) + 1;
        }
        carry = total - i;
        memmove(buf.data(), buf.data() + i, carry);
    }
    fclose(f);
    double t = now_s() - t0;
    if (STAGE == 7) {  // finalize (sort + sliding window + format)
        double f0 = now_s();
        std::string r = build_report(agg, nullptr);
        cnt += r.size();
        t = now_s() - f0;
    }
    sink += cnt + ipm.size() + pairs.size() + ipmin.size() + agg.lines;
    return t;
}

int main(int argc, char** argv) {
    Args a(argc, argv);
    std::string data = a.get("--data", "auth.log");
    int reps = (int)a.num("--reps", 3);
    u64 sink = 0;
    const char* names[] = {"S0 read file (fread 32 MB chunks)", "S1 + split into lines (memchr)",
                           "S2 + parse fields (timestamp, kind, user, IP)", "S3 + per-IP / hourly / per-user hash maps",
                           "S4 + distinct (user,IP) pair set", "S5 + (IP,minute) failure map",
                           "S6 full aggregate (Agg::add_event)", "S7 finalize only (sort+window+report)"};
    double (*fns[])(const std::string&, u64&) = {run<0>, run<1>, run<2>, run<3>, run<4>, run<5>, run<6>, run<7>};
    printf("stage,description,median_s");
    for (int r = 0; r < reps; r++) printf(",run%d", r + 1);
    printf("\n");
    for (int s = 0; s < 8; s++) {
        std::vector<double> t;
        for (int r = 0; r < reps; r++) t.push_back(fns[s](data, sink));
        std::vector<double> sorted = t;
        std::sort(sorted.begin(), sorted.end());
        printf("%d,\"%s\",%.4f", s, names[s], sorted[sorted.size() / 2]);
        for (double x : t) printf(",%.4f", x);
        printf("\n");
        fflush(stdout);
    }
    fprintf(stderr, "sink=%llu\n", (unsigned long long)sink);
    return 0;
}
