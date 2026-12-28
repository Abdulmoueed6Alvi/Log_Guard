// lg_gpu: the failed-login analysis on an NVIDIA GPU (CUDA).
//
// Same input, same report as lg_seq / lg_par / the cluster (byte for byte).
// Reading (OpenMP) fills one pinned buffer while the GPU works on the other;
// parsing and counting run on the GPU (src/gpu_kernel.cu); the sliding-window
// detection and the report are the CPU code shared with the other programs.
// The CUDA driver (nvcuda.dll) and the run-time compiler NVRTC are loaded
// dynamically, so the program builds with g++ and needs no CUDA toolkit.
//
// Usage: lg_gpu --data auth.log --out report.txt [--chunk-mb 256] [--io-threads 8]
//        [--nvrtc path\nvrtc64_130_0.dll]   (or environment variable LG_NVRTC)
#include <omp.h>
#include <memory>
#include <thread>
#include "common.hpp"
#include "gpu_kernel.inc"
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
static void* lib_open(const char* n) { return (void*)LoadLibraryExA(n, nullptr, strchr(n, '\\') || strchr(n, '/') ? LOAD_WITH_ALTERED_SEARCH_PATH : 0); }
static void* lib_sym(void* h, const char* n) { return (void*)GetProcAddress((HMODULE)h, n); }
static const char* CUDA_LIB = "nvcuda.dll";
#else
#include <dlfcn.h>
static void* lib_open(const char* n) { return dlopen(n, RTLD_NOW); }
static void* lib_sym(void* h, const char* n) { return dlsym(h, n); }
static const char* CUDA_LIB = "libcuda.so.1";
#endif
using namespace lg;

typedef u64 CUptr;
template <class F> static F sym(void* h, const char* n) {
    void* p = lib_sym(h, n);
    if (!p) throw std::runtime_error(std::string("missing symbol ") + n);
    F f; memcpy(&f, &p, sizeof f); return f;
}
static void ck(int r, const char* what) { if (r) throw std::runtime_error(std::string("CUDA error ") + std::to_string(r) + " in " + what); }

struct Cuda {
    int (*init)(unsigned); int (*devGet)(int*, int); int (*devName)(char*, int, int); int (*retain)(void**, int); int (*setCur)(void*);
    int (*modLoad)(void**, const void*); int (*modFn)(void**, void*, const char*);
    int (*alloc)(CUptr*, size_t); int (*allocHost)(void**, size_t);
    int (*h2dAsync)(CUptr, const void*, size_t, void*); int (*d2h)(void*, CUptr, size_t); int (*set8)(CUptr, unsigned char, size_t);
    int (*streamNew)(void**, unsigned); int (*streamSync)(void*);
    int (*launch)(void*, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, void*, void**, void**);
    void* stream = nullptr; void* fScan = nullptr; void* fCompact = nullptr; char name[128] = ""; std::string arch;
    int (*attr)(int*, int, int);
    void open() {
        void* h = lib_open(CUDA_LIB);
        if (!h) throw std::runtime_error("no NVIDIA driver on this PC");
        init = sym<decltype(init)>(h, "cuInit"); devGet = sym<decltype(devGet)>(h, "cuDeviceGet"); devName = sym<decltype(devName)>(h, "cuDeviceGetName");
        retain = sym<decltype(retain)>(h, "cuDevicePrimaryCtxRetain"); setCur = sym<decltype(setCur)>(h, "cuCtxSetCurrent");
        modLoad = sym<decltype(modLoad)>(h, "cuModuleLoadData"); modFn = sym<decltype(modFn)>(h, "cuModuleGetFunction");
        alloc = sym<decltype(alloc)>(h, "cuMemAlloc_v2"); allocHost = sym<decltype(allocHost)>(h, "cuMemAllocHost_v2");
        h2dAsync = sym<decltype(h2dAsync)>(h, "cuMemcpyHtoDAsync_v2"); d2h = sym<decltype(d2h)>(h, "cuMemcpyDtoH_v2"); set8 = sym<decltype(set8)>(h, "cuMemsetD8_v2");
        streamNew = sym<decltype(streamNew)>(h, "cuStreamCreate"); streamSync = sym<decltype(streamSync)>(h, "cuStreamSynchronize");
        launch = sym<decltype(launch)>(h, "cuLaunchKernel");
        attr = sym<decltype(attr)>(h, "cuDeviceGetAttribute");
        int d, ma, mi; void* c;
        ck(init(0), "cuInit"); ck(devGet(&d, 0), "cuDeviceGet"); devName(name, sizeof name, d);
        ck(attr(&ma, 75, d), "attribute"); ck(attr(&mi, 76, d), "attribute");  // compute capability
        arch = "sm_" + std::to_string(ma) + std::to_string(mi);
        ck(retain(&c, d), "cuDevicePrimaryCtxRetain"); ck(setCur(c), "cuCtxSetCurrent"); ck(streamNew(&stream, 0), "cuStreamCreate");
    }
    CUptr mem(size_t n) { CUptr p; ck(alloc(&p, n), "cuMemAlloc"); return p; }
    void run(void* f, u64 threads, void** args) {
        const u64 B = 256;
        ck(launch(f, (unsigned)((threads + B - 1) / B), 1, 1, (unsigned)B, 1, 1, 0, stream, args, nullptr), "cuLaunchKernel");
    }
};

// Kernel source -> machine code for this card (cubin) with NVRTC.  PTX would be
// refused by a driver older than NVRTC.  Kept in a file next to the program, named
// after the hash of the source, so that only the first run compiles.
static std::string get_code(const std::string& arch, const std::string& lib, const std::string& cache_dir) {
    std::string src;
    for (const char* const* p = GPU_KERNEL; *p; p++) src += *p;
    std::string f = cache_dir + "/lg_gpu_" + std::to_string(fnv1a(src.data(), src.size())) + "_" + arch + ".cubin";
    if (FILE* h = fopen(f.c_str(), "rb")) {
        std::string s; char b[65536]; size_t n;
        while ((n = fread(b, 1, sizeof b, h)) > 0) s.append(b, n);
        fclose(h);
        if (!s.empty()) return s;
    }
#ifdef _WIN32  // NVRTC loads its "builtins" library from the search path
    size_t cut = lib.find_last_of("/\\");
    if (cut != std::string::npos) SetDllDirectoryA(lib.substr(0, cut).c_str());
#endif
    void* h = lib.empty() ? nullptr : lib_open(lib.c_str());
    if (!h) throw std::runtime_error("NVRTC not found: give --nvrtc <nvrtc64_130_0.dll>");
    auto create = sym<int (*)(void**, const char*, const char*, int, const char* const*, const char* const*)>(h, "nvrtcCreateProgram");
    auto comp = sym<int (*)(void*, int, const char* const*)>(h, "nvrtcCompileProgram");
    auto logs = sym<int (*)(void*, size_t*)>(h, "nvrtcGetProgramLogSize"); auto logg = sym<int (*)(void*, char*)>(h, "nvrtcGetProgramLog");
    auto ps = sym<int (*)(void*, size_t*)>(h, "nvrtcGetCUBINSize"); auto pg = sym<int (*)(void*, char*)>(h, "nvrtcGetCUBIN");
    void* prog; ck(create(&prog, src.c_str(), "gpu_kernel.cu", 0, nullptr, nullptr), "nvrtcCreateProgram");
    const std::string ga = "--gpu-architecture=" + arch;
    const char* opt[] = {ga.c_str()};
    int r = comp(prog, 1, opt);
    size_t n = 0; logs(prog, &n);
    if (r) { std::string l(n, 0); logg(prog, &l[0]); throw std::runtime_error("kernel does not compile:\n" + l); }
    ck(ps(prog, &n), "nvrtcGetCUBINSize");
    std::string code(n, 0); ck(pg(prog, &code[0]), "nvrtcGetCUBIN");
    write_file(f, code);
    return code;
}

struct IpV { u32 fails, invalid, success, first_min, last_min, last_success; };
struct UserV { u64 pos; u32 fails, success, len, pad; };
struct Tables { CUptr mk, mv; u64 mmask; CUptr pk, pv; u64 pmask; CUptr ik, iv; u64 imask; CUptr uk, uv; u64 umask; CUptr hour, cnt; };

static std::string exe_dir(const char* a0) { std::string s = a0; size_t p = s.find_last_of("/\\"); return p == std::string::npos ? "." : s.substr(0, p); }

int main(int argc, char** argv) {
    Args a(argc, argv);
    try {
        std::string data = a.get("--data", "auth.log"), out = a.get("--out", "report_gpu.txt");
        u64 chunk = (u64)a.num("--chunk-mb", 256) << 20; int io = (int)a.num("--io-threads", 8);
        const char* env = getenv("LG_NVRTC");
        double i0 = now_s();
        Cuda cu; cu.open();
        std::string code = get_code(cu.arch, a.get("--nvrtc", env ? env : ""), exe_dir(argv[0]));
        void* mod; ck(cu.modLoad(&mod, code.c_str()), "cuModuleLoadData");
        ck(cu.modFn(&cu.fScan, mod, "scan"), "scan"); ck(cu.modFn(&cu.fCompact, mod, "compact"), "compact");
        u64 size = file_size(data);
        chunk = std::min(chunk, size);
        // table sizes: at most half full for the largest dataset
        u64 mcap = 1 << 20; while (mcap < size / 200) mcap <<= 1;
        const u64 pcap = 1 << 23, icap = 1 << 18, ucap = 1 << 18, HOURS = 1 << 20;
        Tables t;
        t.mk = cu.mem(mcap * 8); t.mv = cu.mem(mcap * 4); t.mmask = mcap - 1;
        t.pk = cu.mem(pcap * 8); t.pv = cu.mem(pcap * 4); t.pmask = pcap - 1;
        t.ik = cu.mem(icap * 8); t.iv = cu.mem(icap * sizeof(IpV)); t.imask = icap - 1;
        t.uk = cu.mem(ucap * 8); t.uv = cu.mem(ucap * sizeof(UserV)); t.umask = ucap - 1;
        t.hour = cu.mem(HOURS * 8); t.cnt = cu.mem(64);
        const size_t bufn = (size_t)(chunk + MAX_LINE + 16);
        char* host[2]; CUptr dev[2];
        for (int i = 0; i < 2; i++) { void* p; ck(cu.allocHost(&p, bufn), "cuMemAllocHost"); host[i] = (char*)p; dev[i] = cu.mem(bufn); }
        double t_init = now_s() - i0;

        double t0 = now_s();
        cu.set8(t.mk, 0xFF, mcap * 8); cu.set8(t.mv, 0, mcap * 4); cu.set8(t.pk, 0xFF, pcap * 8); cu.set8(t.ik, 0xFF, icap * 8); cu.set8(t.uk, 0xFF, ucap * 8);
        cu.set8(t.hour, 0, HOURS * 8); cu.set8(t.cnt, 0, 64);
        {   // first_min starts at "infinity", the name position at "not set"
            std::vector<IpV> iv(icap, IpV{0, 0, 0, 0xFFFFFFFFu, 0, 0}); std::vector<UserV> uv(ucap, UserV{~0ULL, 0, 0, 0, 0});
            ck(cu.h2dAsync(t.iv, iv.data(), icap * sizeof(IpV), cu.stream), "init"); ck(cu.h2dAsync(t.uv, uv.data(), ucap * sizeof(UserV), cu.stream), "init");
            ck(cu.streamSync(cu.stream), "sync");
        }
        struct Rng { u64 b, e, base; size_t n; };
        std::vector<Rng> ch;
        for (u64 b = 0; b < size; b += chunk) { u64 e = std::min(size, b + chunk), base = b ? b - 1 : 0; ch.push_back({b, e, base, (size_t)(std::min<u64>(size, e + MAX_LINE) - base)}); }
        double t_read = 0, t_gpu = 0;
        auto rd = [&](size_t i) {
            double r0 = now_s(); const Rng& c = ch[i]; char* h = host[i & 1]; bool bad = false;
            const size_t part = 8 << 20; long long np = (long long)((c.n + part - 1) / part);
#pragma omp parallel num_threads(io) reduction(||: bad)
            {
                FILE* f = fopen(data.c_str(), "rb"); setvbuf(f, nullptr, _IONBF, 0);
#pragma omp for schedule(dynamic, 1)
                for (long long k = 0; k < np; k++) {
                    size_t o = (size_t)k * part, n = std::min(part, c.n - o);
                    LG_FSEEK(f, (i64)(c.base + o), SEEK_SET);
                    if (fread(h + o, 1, n, f) != n) bad = true;
                }
                fclose(f);
            }
            if (bad) { fprintf(stderr, "read error\n"); std::_Exit(1); }
            t_read += now_s() - r0;
        };
        rd(0);
        for (size_t i = 0; i < ch.size(); i++) {
            std::thread next; if (i + 1 < ch.size()) next = std::thread(rd, i + 1);
            double g0 = now_s(); const Rng& c = ch[i]; CUptr d = dev[i & 1];
            u64 n = c.n, base = c.base, b = c.b, len = c.e - c.b;
            void* args[] = {&d, &n, &base, &b, &len, &t};
            ck(cu.h2dAsync(d, host[i & 1], c.n, cu.stream), "copy to the GPU");
            cu.run(cu.fScan, (len + 255) / 256, args);
            ck(cu.streamSync(cu.stream), "scan kernel");
            t_gpu += now_s() - g0;
            if (next.joinable()) next.join();
        }
        // ---- bring the tables back and build the report with the shared code
        double d0 = now_s();
        u64 cnt[8]; ck(cu.d2h(cnt, t.cnt, 64), "counters");
        if (cnt[7]) throw std::runtime_error("a GPU hash table is full");
        auto fetch = [&](CUptr k, CUptr v, u64 cap, std::vector<u64>& hk, std::vector<u32>& hv) {
            CUptr ok = cu.mem(cap / 2 * 8 + 8), ov = cu.mem(cap / 2 * 4 + 8), cn = cu.mem(4); u32 n = 0;
            cu.set8(cn, 0, 4);
            void* args[] = {&k, &v, &cap, &ok, &ov, &cn};
            cu.run(cu.fCompact, cap, args); ck(cu.streamSync(cu.stream), "compact kernel");
            ck(cu.d2h(&n, cn, 4), "count");
            if (n > cap / 2) throw std::runtime_error("a GPU hash table is more than half full");
            hk.resize(n); hv.resize(n);
            if (n) { ck(cu.d2h(hk.data(), ok, n * 8ull), "keys"); ck(cu.d2h(hv.data(), ov, n * 4ull), "values"); }
        };
        std::vector<u64> mk, pk; std::vector<u32> mv, pv;
        fetch(t.mk, t.mv, mcap, mk, mv); fetch(t.pk, t.pv, pcap, pk, pv);
        std::vector<u64> ik(icap), uk(ucap); std::vector<IpV> iv(icap); std::vector<UserV> uv(ucap); std::vector<u32> hr(HOURS * 2);
        cu.d2h(ik.data(), t.ik, icap * 8); cu.d2h(iv.data(), t.iv, icap * sizeof(IpV)); cu.d2h(uk.data(), t.uk, ucap * 8); cu.d2h(uv.data(), t.uv, ucap * sizeof(UserV)); cu.d2h(hr.data(), t.hour, HOURS * 8);
        ShardedAgg g;
        Agg& z = g.sh[0];
        z.lines = cnt[0]; z.parsed = cnt[1]; z.ignored = cnt[2]; z.malformed = cnt[3]; z.fails = cnt[4]; z.invalid = cnt[5]; z.success = cnt[6];
        for (u64 h = 0; h < HOURS; h++) if (hr[h * 2] || hr[h * 2 + 1]) { HourStat& s = z.hour[h]; s.fails = hr[h * 2]; s.success = hr[h * 2 + 1]; }
        FILE* f = fopen(data.c_str(), "rb");
        for (u64 i = 0; i < ucap; i++) if (uk[i] != ~0ULL) {
            UserStat& s = z.user[uk[i]]; s.fails = uv[i].fails; s.success = uv[i].success; s.name.resize(uv[i].len);
            LG_FSEEK(f, (i64)uv[i].pos, SEEK_SET);
            if (fread(&s.name[0], 1, uv[i].len, f) != uv[i].len) throw std::runtime_error("read error");
        }
        fclose(f);
#pragma omp parallel for schedule(dynamic, 1)
        for (int s = 0; s < SHARDS; s++) {
            Agg& x = g.sh[(size_t)s];
            auto mine = [&](u64 ip) { return (int)(mix64(ip) % (u64)SHARDS) == s; };
            x.ipmin.reserve(mk.size() / SHARDS * 5 / 4 + 64); x.pairs.reserve(pk.size() / SHARDS * 5 / 4 + 64);
            for (size_t i = 0; i < mk.size(); i++) if (mine(mk[i] >> 32)) x.ipmin[mk[i]] = mv[i];
            for (size_t i = 0; i < pk.size(); i++) if (mine(pv[i])) x.pairs[pk[i]] = pv[i];
            for (u64 i = 0; i < icap; i++) if (ik[i] != ~0ULL && mine(ik[i])) {
                IpStat& q = x.ip[ik[i]]; q.fails = iv[i].fails; q.invalid = iv[i].invalid; q.success = iv[i].success; q.first_min = iv[i].first_min; q.last_min = iv[i].last_min; q.last_success = iv[i].last_success;
            }
        }
        double t_back = now_s() - d0, f0 = now_s();
        write_file(out, build_report(g));
        double t1 = now_s();
        printf("{\"prog\":\"gpu\",\"device\":\"%s\",\"lines\":%llu,\"bytes\":%llu,\"chunks\":%zu,\"t_total\":%.4f,\"t_read\":%.4f,\"t_gpu\":%.4f,\"t_back\":%.4f,\"t_report\":%.4f,\"t_init\":%.4f}\n",
               cu.name, (unsigned long long)cnt[0], (unsigned long long)size, ch.size(), t1 - t0, t_read, t_gpu, t_back, t1 - f0, t_init);
    } catch (std::exception& e) { fprintf(stderr, "error: %s\n", e.what()); return 1; }
    return 0;
}
