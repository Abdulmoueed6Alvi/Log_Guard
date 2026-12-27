// False-sharing micro-benchmark on the real workload.
// Each thread classifies the lines of its blocks and increments per-thread
// event counters.  "packed": counters of different threads are adjacent in
// one array (same cache lines => false sharing).  "padded": each thread's
// counters sit in their own 64-byte cache line.
//
// Usage: lg_fsbench --data auth.log --threads 8 --layout packed|padded
#include <omp.h>
#include "common.hpp"

using namespace lg;

struct alignas(64) Padded { volatile u64 c[5]; };

int main(int argc, char** argv) {
    Args a(argc, argv);
    std::string data = a.get("--data", "auth.log");
    int threads = (int)a.num("--threads", 8);
    bool padded = a.get("--layout", "padded") == "padded";
    u64 size = file_size(data), block = 4u << 20;
    u64 nblocks = (size + block - 1) / block;
    std::vector<Padded> pad((size_t)threads);
    std::vector<u64> packed_store((size_t)threads * 5 + 8, 0);
    volatile u64* packed = packed_store.data();
    double t0 = now_s();
#pragma omp parallel num_threads(threads)
    {
        int t = omp_get_thread_num();
        FileSource src(data);
        std::vector<char> buf;
        volatile u64* my = padded ? pad[(size_t)t].c : packed + t;  // packed: stride 1 word => threads share lines
#pragma omp for schedule(dynamic, 1)
        for (long long b = 0; b < (long long)nblocks; b++) {
            u64 bb = (u64)b * block, be = std::min(size, bb + block);
            for_each_line_in_range(src, bb, be, buf, [&](const char* s, const char* e) {
                Event ev = parse_line(s, e);
                if (padded) my[ev.kind] = my[ev.kind] + 1;
                else packed[(size_t)ev.kind * threads + t] = packed[(size_t)ev.kind * threads + t] + 1;
            });
        }
    }
    double t1 = now_s();
    u64 tot[5] = {0, 0, 0, 0, 0};
    for (int t = 0; t < threads; t++)
        for (int k = 0; k < 5; k++) tot[k] += padded ? pad[(size_t)t].c[k] : packed[(size_t)k * threads + t];
    printf("{\"prog\":\"fsbench\",\"layout\":\"%s\",\"threads\":%d,\"t_total\":%.4f,\"malformed\":%llu,\"ignored\":%llu,"
           "\"fail\":%llu,\"fail_invalid\":%llu,\"success\":%llu}\n",
           padded ? "padded" : "packed", threads, t1 - t0, (unsigned long long)tot[0], (unsigned long long)tot[1],
           (unsigned long long)tot[2], (unsigned long long)tot[3], (unsigned long long)tot[4]);
    return 0;
}
