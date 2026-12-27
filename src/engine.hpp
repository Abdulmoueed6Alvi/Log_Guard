// LogGuard shared-memory engine (OpenMP).  Used by lg_par (one node) and by
// lg_worker (each distributed task is processed with this engine).
#pragma once
#include <omp.h>
#include <functional>
#include <memory>
#include "common.hpp"

namespace lg {

enum class AggMode { Local, Shared };  // Local = thread-private + tree merge; Shared = one map + lock

struct EngineStats {
    int threads = 0;
    u64 blocks = 0;
    double t_scan = 0;    // parallel parse+aggregate phase (wall)
    double t_merge = 0;   // tree reduction of thread-local aggregates (wall)
    std::vector<double> thread_busy;   // per-thread time inside the scan loop
    std::vector<u64> thread_blocks;    // per-thread number of blocks processed
};

inline omp_sched_t parse_schedule(const std::string& s) {
    if (s == "static") return omp_sched_static;
    if (s == "guided") return omp_sched_guided;
    return omp_sched_dynamic;
}

// Process bytes [begin, end) of the input with `threads` OpenMP threads.
// The range is cut into blocks of `block` bytes, scheduled with `sched`.
// make_source() is called once per thread (each thread owns its FILE*).
inline Agg process_range_parallel(const std::function<std::unique_ptr<Source>()>& make_source, u64 begin, u64 end,
                                  int threads, u64 block, const std::string& sched, AggMode mode, EngineStats* es) {
    if (block == 0) block = 4u << 20;
    u64 nblocks = end > begin ? (end - begin + block - 1) / block : 0;
    std::vector<Agg> locals(mode == AggMode::Local ? (size_t)threads : 1);
    Agg& shared = locals[0];
    std::vector<double> busy((size_t)threads, 0.0);
    std::vector<u64> nb((size_t)threads, 0);
    // static => contiguous equal share per thread (chunk 0 = default);
    // dynamic/guided => chunk of 1 block.
    omp_sched_t kind = parse_schedule(sched);
    omp_set_schedule(kind, kind == omp_sched_static ? 0 : 1);
    double t0 = now_s();
#pragma omp parallel num_threads(threads)
    {
        int t = omp_get_thread_num();
        std::unique_ptr<Source> src = make_source();
        std::vector<char> buf;
        double b0 = now_s();
#pragma omp for schedule(runtime) nowait
        for (long long b = 0; b < (long long)nblocks; b++) {
            u64 bb = begin + (u64)b * block, be = std::min(end, bb + block);
            if (mode == AggMode::Local) {
                Agg& my = locals[(size_t)t];
                for_each_line_in_range(*src, bb, be, buf, [&](const char* s, const char* e) { my.add_line(s, e); });
            } else {
                // BEFORE-fix variant used to demonstrate lock contention: every
                // line takes the same lock to update the single shared aggregate.
                for_each_line_in_range(*src, bb, be, buf, [&](const char* s, const char* e) {
                    Event ev = parse_line(s, e);  // parsing is done outside the lock
#pragma omp critical(lg_shared_agg)
                    shared.add_event(ev);
                });
            }
            nb[(size_t)t]++;
        }
        busy[(size_t)t] = now_s() - b0;
    }
    double t1 = now_s();
    // Tree reduction: log2(T) rounds, pairs merged in parallel.
    if (mode == AggMode::Local) {
        for (int step = 1; step < threads; step *= 2) {
#pragma omp parallel for num_threads(threads) schedule(dynamic, 1)
            for (int i = 0; i < threads; i += 2 * step) {
                if (i + step < threads) { locals[(size_t)i].merge(locals[(size_t)(i + step)]); locals[(size_t)(i + step)].free_all(); }
            }
        }
    }
    double t2 = now_s();
    if (es) {
        es->threads = threads; es->blocks = nblocks; es->t_scan = t1 - t0; es->t_merge = t2 - t1;
        es->thread_busy = busy; es->thread_blocks = nb;
    }
    return std::move(locals[0]);
}

// Part 3 worker path: scan [begin, end) into the caller's thread-local
// aggregates, which live as long as the worker.  Each thread empties its own
// aggregate first (capacity is kept, so the maps do not regrow on every task).
// No merge here: the caller encodes the locals directly with ShardEncoder.
inline void scan_range_into(std::vector<Agg>& locals, const std::function<std::unique_ptr<Source>()>& make_source,
                            u64 begin, u64 end, int threads, u64 block, const std::string& sched, EngineStats* es) {
    if (block == 0) block = 4u << 20;
    if ((int)locals.size() < threads) locals.resize((size_t)threads);
    u64 nblocks = end > begin ? (end - begin + block - 1) / block : 0;
    std::vector<double> busy((size_t)threads, 0.0);
    std::vector<u64> nb((size_t)threads, 0);
    omp_sched_t kind = parse_schedule(sched);
    omp_set_schedule(kind, kind == omp_sched_static ? 0 : 1);
    double t0 = now_s();
#pragma omp parallel num_threads(threads)
    {
        int t = omp_get_thread_num();
        Agg& my = locals[(size_t)t];
        my.reset();
        std::unique_ptr<Source> src = make_source();
        std::vector<char> buf;
        double b0 = now_s();
#pragma omp for schedule(runtime) nowait
        for (long long b = 0; b < (long long)nblocks; b++) {
            u64 bb = begin + (u64)b * block, be = std::min(end, bb + block);
            for_each_line_in_range(*src, bb, be, buf, [&](const char* s, const char* e) { my.add_line(s, e); });
            nb[(size_t)t]++;
        }
        busy[(size_t)t] = now_s() - b0;
    }
    if (es) {
        es->threads = threads; es->blocks = nblocks; es->t_scan = now_s() - t0; es->t_merge = 0;
        es->thread_busy = busy; es->thread_blocks = nb;
    }
}
}  // namespace lg
