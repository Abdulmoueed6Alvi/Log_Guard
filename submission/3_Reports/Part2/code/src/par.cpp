// LogGuard shared-memory (single node) version - OpenMP.
//
// Usage: lg_par --data auth.log --out report.txt --threads 8
//               [--schedule static|dynamic|guided] [--block-kb 4096]
//               [--agg local|shared] [--json stats.json]
#include "engine.hpp"

using namespace lg;

int main(int argc, char** argv) {
    Args a(argc, argv);
    std::string data = a.get("--data", "auth.log"), outp = a.get("--out", "report_par.txt");
    int threads = (int)a.num("--threads", omp_get_max_threads());
    std::string sched = a.get("--schedule", "dynamic");
    u64 block = (u64)a.num("--block-bytes", a.num("--block-kb", 4096) * 1024);
    AggMode mode = a.get("--agg", "local") == "shared" ? AggMode::Shared : AggMode::Local;
    double t0 = now_s();
    u64 size = file_size(data);
    EngineStats es;
    Agg agg;
    try {
        agg = process_range_parallel([&] { return std::unique_ptr<Source>(new FileSource(data)); }, 0, size, threads, block,
                                     sched, mode, &es);
    } catch (std::exception& ex) { fprintf(stderr, "error: %s\n", ex.what()); return 1; }
    double t1 = now_s();
    FinalTimes ft;
    std::string rep = build_report(agg, &ft);
    double t2 = now_s();
    write_file(outp, rep);
    double t3 = now_s();
    double bmin = 1e30, bmax = 0, bsum = 0;
    for (double b : es.thread_busy) { bmin = std::min(bmin, b); bmax = std::max(bmax, b); bsum += b; }
    std::string busy = "[", nbl = "[";
    for (size_t i = 0; i < es.thread_busy.size(); i++) {
        char t[64];
        snprintf(t, sizeof t, "%s%.4f", i ? "," : "", es.thread_busy[i]); busy += t;
        snprintf(t, sizeof t, "%s%llu", i ? "," : "", (unsigned long long)es.thread_blocks[i]); nbl += t;
    }
    busy += "]"; nbl += "]";
    std::string js;
    char b[1024];
    snprintf(b, sizeof b,
             "{\"prog\":\"par\",\"threads\":%d,\"schedule\":\"%s\",\"agg\":\"%s\",\"block\":%llu,\"blocks\":%llu,"
             "\"lines\":%llu,\"t_scan\":%.4f,\"t_merge\":%.4f,\"t_sort\":%.4f,\"t_detect\":%.4f,\"t_format\":%.4f,"
             "\"t_finalize\":%.4f,\"t_write\":%.4f,\"t_total\":%.4f,\"imbalance\":%.4f,",
             threads, sched.c_str(), mode == AggMode::Local ? "local" : "shared", (unsigned long long)block,
             (unsigned long long)es.blocks, (unsigned long long)agg.lines, es.t_scan, es.t_merge, ft.sort, ft.detect,
             ft.format, t2 - t1, t3 - t2, t3 - t0, bsum > 0 ? bmax / (bsum / es.thread_busy.size()) : 0.0);
    js = b;
    js += "\"thread_busy\":" + busy + ",\"thread_blocks\":" + nbl + "}";
    printf("%s\n", js.c_str());
    std::string jp = a.get("--json", "");
    if (!jp.empty()) write_file(jp, js + "\n");
    return 0;
}
