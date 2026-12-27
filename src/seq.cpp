// LogGuard sequential baseline.
// Streams the whole file once with a carry-over buffer (a DIFFERENT input
// path from the range-splitting used by the parallel versions, so it also
// checks the chunk-boundary logic), aggregates, detects and writes a report.
//
// Usage: lg_seq --data auth.log --out report.txt [--json stats.json]
#include "common.hpp"

using namespace lg;

int main(int argc, char** argv) {
    Args a(argc, argv);
    std::string data = a.get("--data", "auth.log"), outp = a.get("--out", "report_seq.txt");
    double t0 = now_s();
    FILE* f = fopen(data.c_str(), "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", data.c_str()); return 1; }
    const size_t CH = 32u << 20;
    std::vector<char> buf(CH + MAX_LINE * 2);
    size_t carry = 0;
    Agg agg;
    double t_read = 0, t_proc = 0;
    auto do_line = [&](const char* s, const char* e) {
        if (e > s && e[-1] == '\r') e--;
        if (e > s) agg.add_line(s, e);
    };
    for (;;) {
        double r0 = now_s();
        size_t n = fread(buf.data() + carry, 1, CH, f);
        double r1 = now_s();
        t_read += r1 - r0;
        size_t total = carry + n;
        if (n == 0) {  // EOF: last line without '\n'
            if (total) do_line(buf.data(), buf.data() + total);
            break;
        }
        size_t i = 0;
        for (;;) {
            const char* s = buf.data() + i;
            const char* nl = (const char*)memchr(s, '\n', total - i);
            if (!nl) break;
            do_line(s, nl);
            i = (size_t)(nl - buf.data()) + 1;
        }
        carry = total - i;
        if (carry > MAX_LINE) { fprintf(stderr, "line longer than MAX_LINE\n"); return 1; }
        memmove(buf.data(), buf.data() + i, carry);
        t_proc += now_s() - r1;
    }
    fclose(f);
    double t1 = now_s();
    FinalTimes ft;
    std::string rep = build_report(agg, &ft);
    double t2 = now_s();
    write_file(outp, rep);
    double t3 = now_s();
    char js[1024];
    snprintf(js, sizeof js,
             "{\"prog\":\"seq\",\"threads\":1,\"lines\":%llu,\"t_read\":%.4f,\"t_parse_agg\":%.4f,\"t_sort\":%.4f,"
             "\"t_detect\":%.4f,\"t_format\":%.4f,\"t_finalize\":%.4f,\"t_write\":%.4f,\"t_total\":%.4f,"
             "\"ip\":%zu,\"ipmin\":%zu,\"pairs\":%zu,\"users\":%zu}",
             (unsigned long long)agg.lines, t_read, t_proc, ft.sort, ft.detect, ft.format, t2 - t1, t3 - t2, t3 - t0,
             agg.ip.size(), agg.ipmin.size(), agg.pairs.size(), agg.user.size());
    printf("%s\n", js);
    std::string jp = a.get("--json", "");
    if (!jp.empty()) write_file(jp, std::string(js) + "\n");
    return 0;
}
