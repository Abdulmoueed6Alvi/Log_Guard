// generated from src/gpu_kernel.cu, do not edit
static const char* const GPU_KERNEL[] = {
R"LGD(// CUDA kernels of lg_gpu (compiled at run time by NVRTC).
//
// One GPU thread takes one 256-byte segment and handles every line that STARTS
// in it: the same ownership rule as for tasks and blocks on the CPU.  Counts go
// straight into open-addressing hash tables in GPU memory; a slot is claimed
// with an atomic compare-and-swap, counters are atomic additions.
typedef unsigned long long u64; typedef long long i64; typedef unsigned int u32; typedef unsigned char u8;
#define EMPTY (~0ULL)
#define SEG 256

struct IpV { u32 fails, invalid, success, first_min, last_min, last_success; };
struct UserV { u64 pos; u32 fails, success, len, pad; };   // pos: file offset of the name
struct Tables {
    u64* mk; u32* mv; u64 mmask;       // (ip, minute) -> failures
    u64* pk; u32* pv; u64 pmask;       // hash(user, ip) -> ip
    u64* ik; IpV* iv; u64 imask;
    u64* uk; UserV* uv; u64 umask;
    u32* hour;                         // 2 counters per hour since 1970
    u64* cnt;                          // lines parsed ignored malformed fails invalid success overflow
};
__device__ __forceinline__ u64 mix64(u64 x) { x ^= x >> 33; x *= 0xff51afd7ed558ccdULL; x ^= x >> 33; x *= 0xc4ceb9fe1a85ec53ULL; x ^= x >> 33; return x; }
__device__ __forceinline__ i64 slot(u64* keys, u64 mask, u64 k) {
    u64 i = mix64(k) & mask;
    for (int n = 0; n < 4096; n++) {
        u64 c = *(volatile u64*)(keys + i);
        if (c == k) return (i64)i;
        if (c == EMPTY) { c = atomicCAS(keys + i, EMPTY, k); if (c == EMPTY || c == k) return (i64)i; }
        i = (i + 1) & mask;
    }
    return -1;
}
__device__ __forceinline__ bool dig(char c) { return c >= '0' && c <= '9'; }
__device__ __forceinline__ int d2(const char* p) { return (p[0] - '0') * 10 + (p[1] - '0'); }
template <int N> __device__ __forceinline__ bool lit(const char* p, const char* e, const char (&s)[N]) {
    if (e - p < N - 1) return false;
    for (int i = 0; i < N - 1; i++) if (p[i] != s[i]) return false;
    return true;
}
__device__ __forceinline__ i64 days(i64 y, u32 m, u32 d) {
    y -= m <= 2;
    i64 era = (y >= 0 ? y : y - 399) / 400; u32 yoe = (u32)(y - era * 400);
    u32 doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097 + (i64)(yoe * 365 + yoe / 4 - yoe / 100 + doy) - 719468;
}
struct Loc { u32 c[8]; };
// 0 malformed, 1 ignored, 2 fail, 3 fail for an invalid user, 4 success (as parse_line() on the CPU)
__device__ int parse(const char* s, const char* e, u32& minute, u32& ip, const char*& user, u32& ulen) {
    if (e - s < 24) return 0;
    if (s[4] != '-' || s[7] != '-' || s[10] != 'T' || s[13] != ':' || s[16] != ':' || s[19] != 'Z') return 0;
    for (int i = 0; i < 19; i++) if (i != 4 && i != 7 && i != 10 && i != 13 && i != 16 && !dig(s[i])) return 0;
    int y = d2(s) * 100 + d2(s + 2), mo = d2(s + 5), d = d2(s + 8), h = d2(s + 11), mi = d2(s + 14);
    if (mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59) return 0;
    minute = (u32)(days(y, (u32)mo, (u32)d) * 1440 + h * 60 + mi);
    const char* q = s + 20;
    while (q < e && *q != ']') q++;
    if (e - q < 3 || q[1] != ':' || q[2] != ' ') return 0;
    const char* p = q + 3; int kind;
    if (lit(p, e, "Failed password for invalid user ")) { p += 33; kind = 3; }
    else if (lit(p, e, "Failed password for ")) { p += 20; kind = 2; }
    else if (lit(p, e, "Accepted password for ")) { p += 22; kind = 4; }
    else if (lit(p, e, "Accepted publickey for ")) { p += 23; kind = 4; }
    else return 1;
    const char* u = p;
    while (p < e && *p != ' ') p++;
    if (p == u || !lit(p, e, " from ")) return 0;
    user = u; ulen = (u32)(p - u);
    p += 6; u32 r = 0;
    for (int k = 0; k < 4; k++) {
        u32 v = 0; int n = 0;
        while (p < e && dig(*p) && n < 4) { v = v * 10 + (u32)(*p - '0'); p++; n++; }
        if (n == 0 || n > 3 || v > 255) return 0;
        r = (r << 8) | v;
        if (k < 3) { if (p >= e || *p != '.') return 0; p++; }
    }
    if (p < e && *p != ' ') return 0;
    ip = r;
    return kind;
}
// buf holds file bytes [base, base + n); lines starting in [b, b + len) are processed
extern "C" __global__ void scan(const char* buf, u64 n, u64 base, u64 b, u64 len, Tables t) {
    u64 id = (u64)blockIdx.x * blockDim.x + threadIdx.x;
    u64 lo = id * SEG;
    if (lo >= len) return;
    u64 hi = lo + SEG < len ? lo + SEG : len;
    const char* w = buf + (b - base);         // w[0] is file byte b
    const char* end = buf + n;
    u32 c[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    for (const char* s = w + lo; s < w + hi;) {
        bool start = (s == buf && base == 0) || (s > buf && s[-1] == '\n');
        if (!start) { s++; continue; }
        const char* z = s;
        while (z < end && *z != '\n') z++;
        const char* e = z;
        if (e > s && e[-1] == '\r') e--;
        if (e > s) {
            u32 minute, ip, ulen; const char* user;
            int k = parse(s, e, minute, ip, user, ulen);
            c[0]++;
            if (k == 0) c[3]++;
            else if (k == 1) c[2]++;
            else {
                c[1]++;
                u64 h = 1469598103934665603ULL;
                for (u32 i = 0; i < ulen; i++) { h ^= (u8)user[i]; h *= 1099511628211ULL; }
                u64 pk = mix64(h ^ mix64((u64)ip + 0x9e3779b97f4a7c15ULL));
                if (pk == EMPTY) pk--;
                i64 si = slot(t.ik, t.imask, ip), su = slot(t.uk, t.umask, h), sp = slot(t.pk, t.pmask, pk);
                if (si < 0 || su < 0 || sp < 0) { c[7]++; s = z + 1; continue; }
                t.pv[sp] = ip;
                IpV* v = t.iv + si; UserV* uv = t.uv + su;
                if (minute < v->first_min) atomicMin(&v->first_min, minute);
                if (minute > v->last_min) atomicMax(&v->last_min, minute);
                if (uv->len == 0) { u64 pos = base + (u64)(user - buf); if (atomicCAS(&uv->pos, EMPTY, pos) == EMPTY) uv->len = ulen; }
                if (k == 4) {
                    c[6]++; atomicAdd(&v->success, 1u); atomicAdd(&uv->success, 1u); atomicAdd(t.hour + minute / 60 * 2 + 1, 1u);
                    if (minute + 1 > v->last_success) atomicMax(&v->last_success, minute + 1);
                } else {
                    c[4]++; atomicAdd(&v->fails, 1u); atomicAdd(&uv->fails, 1u); atomicAdd(t.hour + minute / 60 * 2, 1u);
                    if (k == 3) { c[5]++; atomicAdd(&v->invalid, 1u); }
                    i64 sm = slot(t.mk, t.mmask, (u64)ip << 32 | minute);
                    if (sm < 0) c[7]++; else atomicAdd(t.mv + sm, 1u);
                }
            }
        }
        s = z + 1;
    }
    for (int i = 0; i < 8; i++) if (c[i]) atomicAdd(t.cnt + i, (u64)c[i]);
}
// copies the used slots of a table to dense arrays
extern "C" __global__ void compact(const u64* k, const u32* v, u64 cap, u64* ok, u32* ov, u32* n) {
    u64 id = (u64)blockIdx.x * blockDim.x + threadIdx.x;
    if (id >= cap || k[id] == EMPTY) return;
    u32 i = atomicAdd(n, 1u);
    ok[i] = k[id]; ov[i] = v[id];
}
)LGD",
nullptr};
