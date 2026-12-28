// Minimal portable TCP layer (Winsock2 / POSIX sockets) with length-prefixed
// binary messages.  Header = {magic u32, type u32, payload length u64}.
#pragma once
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
#define LG_CLOSESOCK closesocket
#define LG_BADSOCK INVALID_SOCKET
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <signal.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
typedef int sock_t;
#define LG_CLOSESOCK ::close
#define LG_BADSOCK (-1)
#endif
#include <string>
#include "common.hpp"

namespace lg {

enum MsgType : u32 { M_HELLO = 1, M_TASK = 2, M_RESULT = 3, M_HEARTBEAT = 4, M_SHUTDOWN = 5,
    // high availability (standby coordinator)
    M_WELCOME = 6,      // coordinator -> worker: job id, epoch
    M_NOTLEADER = 7,    // standby -> worker: try another coordinator
    M_REPL_HELLO = 8,   // standby -> primary: my port
    M_REPL_META = 9,    // primary -> standby: job description
    M_REPL_RESULT = 10, // primary -> standby: one accepted task result
    M_REPL_DONE = 11,   // primary -> standby: report written, stand down
    M_PROBE = 12,       // old primary -> standby: which epoch are you in?
    M_STALE = 13,
    M_CRASH = 14 };     // coordinator -> worker: crash now (tests on real PCs; needs --allow-test-crash)     // worker -> old primary: a newer coordinator exists
constexpr u32 NET_MAGIC = 0x4C474E31;  // "LGN1"
struct MsgHdr { u32 magic; u32 type; u64 len; };

inline void net_init() {
#ifdef _WIN32
    static bool done = false;
    if (!done) { WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); done = true; }
#else
    signal(SIGPIPE, SIG_IGN);
#endif
}

inline bool send_all(sock_t s, const char* p, size_t n) {
    while (n) {
        int chunk = (int)std::min<size_t>(n, 1 << 20);
#ifdef _WIN32
        int r = ::send(s, p, chunk, 0);
#else
        int r = (int)::send(s, p, (size_t)chunk, MSG_NOSIGNAL);
#endif
        if (r <= 0) return false;
        p += r; n -= (size_t)r;
    }
    return true;
}
inline bool recv_all(sock_t s, char* p, size_t n) {
    while (n) {
        int chunk = (int)std::min<size_t>(n, 1 << 20);
        int r = (int)::recv(s, p, chunk, 0);
        if (r <= 0) return false;
        p += r; n -= (size_t)r;
    }
    return true;
}
inline bool send_msg(sock_t s, u32 type, const std::string& payload) {
    MsgHdr h{NET_MAGIC, type, payload.size()};
    return send_all(s, (const char*)&h, sizeof h) && (payload.empty() || send_all(s, payload.data(), payload.size()));
}
inline bool recv_msg(sock_t s, u32& type, std::string& payload) {
    MsgHdr h;
    if (!recv_all(s, (char*)&h, sizeof h) || h.magic != NET_MAGIC || h.len > (u64)(4ull << 30)) return false;
    type = h.type;
    payload.resize((size_t)h.len);
    return h.len == 0 || recv_all(s, &payload[0], (size_t)h.len);
}
// Reads what has already arrived on a readable socket.  1: message complete, 0: more to come, -1: connection lost.
inline int recv_part(sock_t s, MsgHdr& h, std::string& pl, size_t& got) {
    for (int turn = 0; turn < 16; turn++) {
        const bool head = got < sizeof h;
        char* p = head ? (char*)&h + got : &pl[got - sizeof h];
        const size_t want = head ? sizeof h - got : pl.size() - (got - sizeof h);
        const int r = (int)::recv(s, p, (int)std::min<size_t>(want, 1 << 20), 0);
        if (r <= 0) return -1;
        got += (size_t)r;
        if (got == sizeof h) {
            if (h.magic != NET_MAGIC || h.len > (u64)(4ull << 30)) return -1;
            pl.resize((size_t)h.len);
        }
        if (got >= sizeof h && got == sizeof h + pl.size()) return 1;
        fd_set f; FD_ZERO(&f); FD_SET(s, &f);
        timeval none{0, 0};
        if (select((int)s + 1, &f, nullptr, nullptr, &none) <= 0) return 0;
    }
    return 0;
}
inline void set_nodelay(sock_t s) {
    int one = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char*)&one, sizeof one);
}
inline void set_recv_timeout(sock_t s, int ms) {
#ifdef _WIN32
    DWORD t = (DWORD)ms;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&t, sizeof t);
#else
    timeval tv{ms / 1000, (ms % 1000) * 1000};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tv, sizeof tv);
#endif
}
// A frozen peer stops reading, so a large send() would block for ever.
inline void set_send_timeout(sock_t s, int ms) {
#ifdef _WIN32
    DWORD t = (DWORD)ms;
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&t, sizeof t);
#else
    timeval tv{ms / 1000, (ms % 1000) * 1000};
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&tv, sizeof tv);
#endif
}
inline void sock_abort(sock_t s) {  // wake up threads blocked on this socket
#ifdef _WIN32
    ::shutdown(s, SD_BOTH);
#else
    ::shutdown(s, SHUT_RDWR);
#endif
}
inline sock_t tcp_listen(const std::string& host, int port) {
    net_init();
    sock_t s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == LG_BADSOCK) return LG_BADSOCK;
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char*)&one, sizeof one);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons((unsigned short)port);
    inet_pton(AF_INET, host.c_str(), &a.sin_addr);
    if (::bind(s, (sockaddr*)&a, sizeof a) != 0 || ::listen(s, 64) != 0) { LG_CLOSESOCK(s); return LG_BADSOCK; }
    return s;
}
// "a:5555,b:5556" -> {(a,5555),(b,5556)}
inline std::vector<std::pair<std::string, int>> parse_addrs(const std::string& s) {
    std::vector<std::pair<std::string, int>> v;
    size_t i = 0;
    while (i < s.size()) {
        size_t j = s.find(',', i);
        if (j == std::string::npos) j = s.size();
        std::string x = s.substr(i, j - i);
        size_t c = x.find(':');
        if (c != std::string::npos) v.emplace_back(x.substr(0, c), atoi(x.c_str() + c + 1));
        i = j + 1;
    }
    return v;
}
// --allow PC1,PC2: only these nodes take part (scaling runs with idle PCs around)
inline bool name_allowed(const std::string& list, const std::string& name) {
    return list.empty() || ("," + list + ",").find("," + name + ",") != std::string::npos;
}
inline std::string peer_ip(sock_t s) {
    sockaddr_in a{};
    socklen_t n = sizeof a;
    char b[64] = "";
    if (getpeername(s, (sockaddr*)&a, &n) == 0) inet_ntop(AF_INET, &a.sin_addr, b, sizeof b);
    return b;
}
inline sock_t tcp_connect(const std::string& host, int port) {
    net_init();
    addrinfo hints{}, *res = nullptr;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &res) != 0 || !res) return LG_BADSOCK;
    sock_t s = ::socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (s != LG_BADSOCK && ::connect(s, res->ai_addr, (int)res->ai_addrlen) != 0) { LG_CLOSESOCK(s); s = LG_BADSOCK; }
    freeaddrinfo(res);
    if (s != LG_BADSOCK) set_nodelay(s);
    return s;
}

// connect() to a dead local port takes about 2 s on Windows; give up earlier.
inline sock_t tcp_connect_fast(const std::string& ip, int port, int ms) {
    net_init();
    sock_t s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == LG_BADSOCK) return s;
    sockaddr_in a{};
    a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port);
    inet_pton(AF_INET, ip.c_str(), &a.sin_addr);
#ifdef _WIN32
    u_long nb = 1; ioctlsocket(s, FIONBIO, &nb);
#else
    int fl = fcntl(s, F_GETFL, 0); fcntl(s, F_SETFL, fl | O_NONBLOCK);
#endif
    ::connect(s, (sockaddr*)&a, sizeof a);
    fd_set w; FD_ZERO(&w); FD_SET(s, &w);
    timeval tv{ms / 1000, (ms % 1000) * 1000};
    int err = 0; socklen_t n = sizeof err;
    bool ok = select((int)s + 1, nullptr, &w, nullptr, &tv) > 0 && getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&err, &n) == 0 && err == 0;
    if (!ok) { LG_CLOSESOCK(s); return LG_BADSOCK; }
#ifdef _WIN32
    nb = 0; ioctlsocket(s, FIONBIO, &nb);
#else
    fcntl(s, F_SETFL, fl);
#endif
    set_nodelay(s);
    return s;
}

// little helpers to build / read payloads
struct Writer {
    std::string s;
    template <class T> Writer& put(const T& v) { s.append((const char*)&v, sizeof(T)); return *this; }
    Writer& str(const std::string& v) { put((u32)v.size()); s += v; return *this; }
};
struct PReader {
    const std::string& s; size_t p = 0;
    explicit PReader(const std::string& x) : s(x) {}
    template <class T> T get() {
        if (p + sizeof(T) > s.size()) throw std::runtime_error("short payload");
        T v; memcpy(&v, s.data() + p, sizeof(T)); p += sizeof(T); return v;
    }
    std::string str() { u32 n = get<u32>(); if (p + n > s.size()) throw std::runtime_error("short payload"); std::string v = s.substr(p, n); p += n; return v; }
};

// Ends the process at once. std::_Exit can hang on Windows (1467 runs: 12 hung) while threads are still starting.
[[noreturn]] inline void quit_now(int code) {
#ifdef _WIN32
    TerminateProcess(GetCurrentProcess(), (UINT)code);
#endif
    std::_Exit(code);
}

}  // namespace lg
