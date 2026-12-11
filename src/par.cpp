// LogGuard shared-memory (single node) version - OpenMP.
//
// Usage: lg_par --data auth.log --out report.txt --threads 8
//               [--schedule static|dynamic|guided] [--block-kb 4096]
//               [--agg local|shared|sharded] [--json stats.json]
//   local   : thread-local maps + pairwise tree merge (Part 2)
//   shared  : one map behind a lock (contention demonstration)
//   sharded : thread-local maps folded into 16 key shards in parallel, and the
//             final report built per shard in parallel (Part 3)
#include "engine.hpp"

using namespace lg;

int main(int argc, char** argv) {
    Args a(argc, argv);
    std::string data = a.get("--data", "auth.log"), outp = a.get("--out", "report_par.txt");
    int threads = (int)a.num("--threads", omp_get_max_threads());
    std::string sched = a.get("--schedule", "dynamic");
    u64 block = (u64)a.num("--block-bytes", a.num("--block-kb", 4096) * 1024);
    std::string aggs = a.get("--agg", "local");
    AggMode mode = aggs == "shared" ? AggMode::Shared : AggMode::Local;
    bool sharded = aggs == "sharded";
    double t0 = now_s();
    u64 size = file_size(data);
    EngineStats es;
    Agg agg;
    ShardedAgg sagg;
    auto mk = [&] { return std::unique_ptr<Source>(new FileSource(data)); };
    try {
        if (sharded) {
            std::vector<Agg> locals((size_t)threads);
            scan_range_into(locals, mk, 0, size, threads, block, sched, &es);
            double m0 = now_s();
            ShardEncoder buf;
            sagg.absorb(locals.data(), locals.size(), threads, buf);
            es.t_merge = now_s() - m0;
            agg.lines = sagg.lines();
        } else {
            agg = process_range_parallel(mk, 0, size, threads, block, sched, mode, &es);
        }
    } catch (std::exception& ex) { fprintf(stderr, "error: %s\n", ex.what()); return 1; }
    double t1 = now_s();
    FinalTimes ft;
    omp_set_num_threads(threads);
    std::string rep = sharded ? build_report(sagg, &ft) : build_report(agg, &ft);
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
             threads, sched.c_str(), aggs.c_str(), (unsigned long long)block,
             (unsigned long long)es.blocks, (unsigned long long)agg.lines, es.t_scan, es.t_merge, ft.sort, ft.detect,
             ft.format, t2 - t1, t3 - t2, t3 - t0, bsum > 0 ? bmax / (bsum / es.thread_busy.size()) : 0.0);
    js = b;
    js += "\"thread_busy\":" + busy + ",\"thread_blocks\":" + nbl + "}";
    printf("%s\n", js.c_str());
    std::string jp = a.get("--json", "");
    if (!jp.empty()) write_file(jp, js + "\n");
    return 0;
}
