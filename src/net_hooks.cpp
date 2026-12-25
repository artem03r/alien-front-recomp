// Alien Front Online (USA) Path A Winsock2 Socket + Link-Up HLE implementation.
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

#include "net_hooks.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "dream/runtime/system.h"
#include "dreamcomp/hook.h"
#include "dreamcomp/settings.h"

namespace afo::net {
namespace {

// Verified guest RAM addresses (1ST_READ.BIN USA MK-51171 V1.000):
constexpr std::uint32_t kNgErrnoAddr = 0x0CC6D42Cu;       // NexGenIP global errno
constexpr std::uint32_t kModemLastErrAddr = 0x0C13266Cu;  // CModemLink last error code
constexpr std::uint32_t kModemFlagAAddr = 0x0C13440Cu;    // CModemLink active flag A
constexpr std::uint32_t kModemFlagBAddr = 0x0C134410u;    // CModemLink active flag B

// Verified NexGenIP / BSD 4.4 constants:
constexpr int kNgAfInet = 2;
constexpr int kNgSockStream = 1;
constexpr int kNgSockDgram = 2;
constexpr int kNgMsgPeek = 0x02;

constexpr std::uint32_t kNgFcntlGetFl = 3u;
constexpr std::uint32_t kNgFcntlSetFl = 4u;
constexpr std::uint32_t kNgONonBlock = 4u;

constexpr std::uint32_t kNgSolSocket = 0xFFFFu;
constexpr std::uint32_t kNgSoReuseAddr = 0x0004u;
constexpr std::uint32_t kNgSoBroadcast = 0x0020u;
constexpr std::uint32_t kNgSoSndBuf = 0x1001u;
constexpr std::uint32_t kNgSoRcvBuf = 0x1002u;
constexpr std::uint32_t kNgSoSndTimeo = 0x1005u;
constexpr std::uint32_t kNgSoRcvTimeo = 0x1006u;

// Verified NexGenIP negative error codes (pointer table at 0x8C0C5B98):
constexpr std::int32_t kNgEok = 0;
constexpr std::int32_t kNgEacces = -2;
constexpr std::int32_t kNgEaddrInUse = -3;
constexpr std::int32_t kNgEaddrNotAvail = -4;
constexpr std::int32_t kNgEafNoSupport = -5;
constexpr std::int32_t kNgEwouldBlock = -6;
constexpr std::int32_t kNgEalready = -7;
constexpr std::int32_t kNgEbadf = -9;
constexpr std::int32_t kNgEconnAborted = -12;
constexpr std::int32_t kNgEconnRefused = -13;
constexpr std::int32_t kNgEconnReset = -14;
constexpr std::int32_t kNgEfault = -19;
constexpr std::int32_t kNgEhostDown = -21;
constexpr std::int32_t kNgEhostUnreach = -22;
constexpr std::int32_t kNgEinprogress = -24;
constexpr std::int32_t kNgEintr = -25;
constexpr std::int32_t kNgEinval = -26;
constexpr std::int32_t kNgEio = -27;
constexpr std::int32_t kNgEisconn = -28;
constexpr std::int32_t kNgEmfile = -31;
constexpr std::int32_t kNgEmsgSize = -33;
constexpr std::int32_t kNgEnetDown = -35;
constexpr std::int32_t kNgEnetReset = -36;
constexpr std::int32_t kNgEnetUnreach = -37;
constexpr std::int32_t kNgEnobufs = -39;
constexpr std::int32_t kNgEnoprotoopt = -46;
constexpr std::int32_t kNgEnotConn = -50;
constexpr std::int32_t kNgEnotsock = -53;
constexpr std::int32_t kNgEopnotsupp = -56;
constexpr std::int32_t kNgEprotonosupport = -60;
constexpr std::int32_t kNgEprototype = -61;
constexpr std::int32_t kNgEshutdown = -64;
constexpr std::int32_t kNgEsocktnosupport = -65;
constexpr std::int32_t kNgEtimedout = -68;

// Guest FDs are 1..31 (slot 0 unused) so 32-bit fd_set bitmasks never overflow.
constexpr int kMaxGuestFds = 32;
constexpr std::uint32_t kMaxSelectTimeoutUsec = 1000u;

#ifdef _WIN32
constexpr DWORD kSioUdpConnreset = 0x9800000Cu;  // _WSAIOW(IOC_VENDOR, 12)
#endif

struct SocketSlot {
#ifdef _WIN32
    SOCKET sock = INVALID_SOCKET;
#else
    int sock = -1;
#endif
    int domain = 0;
    int type = 0;
    int protocol = 0;
    std::uint16_t bound_port = 0;
    bool nonblocking = false;
    bool connecting = false;
    bool connected = false;

    bool is_open() const noexcept {
#ifdef _WIN32
        return sock != INVALID_SOCKET;
#else
        return sock >= 0;
#endif
    }

    void reset() noexcept {
#ifdef _WIN32
        sock = INVALID_SOCKET;
#else
        sock = -1;
#endif
        domain = 0;
        type = 0;
        protocol = 0;
        bound_port = 0;
        nonblocking = false;
        connecting = false;
        connected = false;
    }
};

struct NetBridgeState {
    std::mutex mutex;
    std::array<SocketSlot, kMaxGuestFds> fds{};
    int udp_7980_fd = -1;
    std::string configured_host;
    std::uint32_t server_ip_net = 0;  // IPv4 address in network byte order (sin_addr.s_addr)
    bool server_ip_resolved = false;
    bool disabled = false;
    bool inline_slot_patched = false;
#ifdef _WIN32
    bool wsa_initialized = false;
#endif
    std::atomic<bool> trace_enabled{false};
    std::atomic<bool> trace_checked{false};
};

NetBridgeState g_net;

bool is_trace_enabled() noexcept {
    if (!g_net.trace_checked.load(std::memory_order_acquire)) {
        bool enabled = false;
#ifdef _WIN32
        char* val = nullptr;
        std::size_t len = 0;
        if (_dupenv_s(&val, &len, "AFO_NET_TRACE") == 0 && val != nullptr) {
            enabled = (val[0] != '\0' && val[0] != '0');
            std::free(val);
        }
#else
        if (const char* val = std::getenv("AFO_NET_TRACE"); val != nullptr)
            enabled = (val[0] != '\0' && val[0] != '0');
#endif
        g_net.trace_enabled.store(enabled, std::memory_order_relaxed);
        g_net.trace_checked.store(true, std::memory_order_release);
    }
    return g_net.trace_enabled.load(std::memory_order_relaxed);
}

void net_trace(const char* fmt, ...) {
    if (!is_trace_enabled())
        return;
    std::printf("[afo/net/trace] ");
    va_list args;
    va_start(args, fmt);
    std::vprintf(fmt, args);
    va_end(args);
    std::printf("\n");
    std::fflush(stdout);
}

std::string trim_ascii(std::string_view s) {
    std::size_t begin = 0;
    while (begin < s.size() && std::isspace(static_cast<unsigned char>(s[begin])))
        ++begin;
    std::size_t end = s.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(s[end - 1])))
        --end;
    return std::string(s.substr(begin, end - begin));
}

bool iequals_ascii(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

bool is_valid_inline_host_char(unsigned char ch) noexcept {
    return std::isalnum(ch) || ch == '.' || ch == '-';
}

void write_guest_cstr(dream::Memory& m, std::uint32_t addr, std::string_view s,
                      std::size_t max_bytes) {
    if (addr == 0 || max_bytes == 0)
        return;
    const std::size_t n = std::min(s.size(), max_bytes - 1);
    for (std::size_t i = 0; i < n; ++i)
        m.write8(addr + static_cast<std::uint32_t>(i), static_cast<std::uint8_t>(s[i]));
    m.write8(addr + static_cast<std::uint32_t>(n), 0u);
}

void set_ng_errno(dream::Memory& m, std::int32_t err) noexcept {
    m.write32(kNgErrnoAddr, static_cast<std::uint32_t>(err));
}

bool ensure_wsa_locked() noexcept {
#ifdef _WIN32
    if (g_net.wsa_initialized)
        return true;
    WSADATA wsa{};
    const int rc = ::WSAStartup(MAKEWORD(2, 2), &wsa);
    if (rc != 0) {
        std::fprintf(stderr, "[afo/net] WSAStartup failed: %d\n", rc);
        return false;
    }
    g_net.wsa_initialized = true;
    return true;
#else
    return false;
#endif
}

void close_all_sockets_locked() noexcept {
    for (int fd = 1; fd < kMaxGuestFds; ++fd) {
        auto& slot = g_net.fds[fd];
        if (slot.is_open()) {
#ifdef _WIN32
            ::closesocket(slot.sock);
#endif
            slot.reset();
        }
    }
    g_net.udp_7980_fd = -1;
}

struct WsaLifetimeGuard {
    ~WsaLifetimeGuard() {
        std::lock_guard<std::mutex> lock(g_net.mutex);
        close_all_sockets_locked();
#ifdef _WIN32
        if (g_net.wsa_initialized) {
            ::WSACleanup();
            g_net.wsa_initialized = false;
        }
#endif
    }
} g_wsa_guard;

#ifdef _WIN32
std::int32_t wsa_to_ng_errno(int wsa_err) noexcept {
    switch (wsa_err) {
    case 0: return kNgEok;
    case WSAEACCES: return kNgEacces;
    case WSAEADDRINUSE: return kNgEaddrInUse;
    case WSAEADDRNOTAVAIL: return kNgEaddrNotAvail;
    case WSAEAFNOSUPPORT: return kNgEafNoSupport;
    case WSAEWOULDBLOCK: return kNgEwouldBlock;
    case WSAEALREADY: return kNgEalready;
    case WSAEBADF: return kNgEbadf;
    case WSAECONNABORTED: return kNgEconnAborted;
    case WSAECONNREFUSED: return kNgEconnRefused;
    case WSAECONNRESET: return kNgEconnReset;
    case WSAEFAULT: return kNgEfault;
    case WSAEHOSTDOWN: return kNgEhostDown;
    case WSAEHOSTUNREACH: return kNgEhostUnreach;
    case WSAEINPROGRESS: return kNgEinprogress;
    case WSAEINTR: return kNgEintr;
    case WSAEINVAL: return kNgEinval;
    case WSAEISCONN: return kNgEisconn;
    case WSAEMFILE: return kNgEmfile;
    case WSAEMSGSIZE: return kNgEmsgSize;
    case WSAENETDOWN: return kNgEnetDown;
    case WSAENETRESET: return kNgEnetReset;
    case WSAENETUNREACH: return kNgEnetUnreach;
    case WSAENOBUFS: return kNgEnobufs;
    case WSAENOPROTOOPT: return kNgEnoprotoopt;
    case WSAENOTCONN: return kNgEnotConn;
    case WSAENOTSOCK: return kNgEnotsock;
    case WSAEOPNOTSUPP: return kNgEopnotsupp;
    case WSAEPFNOSUPPORT: return kNgEafNoSupport;
    case WSAEPROTONOSUPPORT: return kNgEprotonosupport;
    case WSAEPROTOTYPE: return kNgEprototype;
    case WSAESHUTDOWN: return kNgEshutdown;
    case WSAESOCKTNOSUPPORT: return kNgEsocktnosupport;
    case WSAETIMEDOUT: return kNgEtimedout;
    default: return kNgEio;
    }
}

bool read_guest_sockaddr_in(dream::Memory& m, std::uint32_t guest_addr, std::uint32_t addrlen,
                            sockaddr_in& out) noexcept {
    if (guest_addr == 0 || addrlen < 16)
        return false;
    std::memset(&out, 0, sizeof(out));
    out.sin_family = AF_INET;
    std::array<std::uint8_t, 2> port_bytes{};
    std::array<std::uint8_t, 4> ip_bytes{};
    port_bytes[0] = m.read8(guest_addr + 2u);
    port_bytes[1] = m.read8(guest_addr + 3u);
    for (std::uint32_t i = 0; i < 4u; ++i)
        ip_bytes[i] = m.read8(guest_addr + 4u + i);
    std::memcpy(&out.sin_port, port_bytes.data(), 2);
    std::memcpy(&out.sin_addr, ip_bytes.data(), 4);
    return true;
}

void write_guest_sockaddr_in(dream::Memory& m, std::uint32_t guest_addr,
                             const sockaddr_in& in) noexcept {
    if (guest_addr == 0)
        return;
    std::array<std::uint8_t, 2> port_bytes{};
    std::array<std::uint8_t, 4> ip_bytes{};
    std::memcpy(port_bytes.data(), &in.sin_port, 2);
    std::memcpy(ip_bytes.data(), &in.sin_addr, 4);

    m.write8(guest_addr + 0u, 16u);
    m.write8(guest_addr + 1u, static_cast<std::uint8_t>(kNgAfInet));
    m.write8(guest_addr + 2u, port_bytes[0]);
    m.write8(guest_addr + 3u, port_bytes[1]);
    for (std::uint32_t i = 0; i < 4u; ++i)
        m.write8(guest_addr + 4u + i, ip_bytes[i]);
    for (std::uint32_t i = 8u; i < 16u; ++i)
        m.write8(guest_addr + i, 0u);
}

std::string format_ipv4(std::uint32_t addr_net) {
    in_addr ia{};
    ia.s_addr = addr_net;
    char buf[INET_ADDRSTRLEN]{};
    if (::inet_ntop(AF_INET, &ia, buf, sizeof(buf)) != nullptr)
        return std::string(buf);
    return "<invalid>";
}

bool patch_guest_inline_ip(dream::Memory& m, std::string_view ip_str) {
    if (ip_str.size() > kMaxInlineHostLen) {
        std::fprintf(stderr,
                     "[afo/net] host IP '%.*s' exceeds %zu-char inline slot at 0x%08X; refusing\n",
                     static_cast<int>(ip_str.size()), ip_str.data(), kMaxInlineHostLen,
                     kServerIpGuestAddr);
        return false;
    }
    for (unsigned char ch : ip_str) {
        if (!is_valid_inline_host_char(ch)) {
            std::fprintf(stderr, "[afo/net] host IP contains invalid character 0x%02X\n", ch);
            return false;
        }
    }

    // Verify guest RAM at 0x8C10B118 holds either retail "63.251.242.131\0" or a previously patched
    // NUL-terminated host string inside the 16-byte slot before touching memory.
    std::array<char, kServerIpSlotBytes> current{};
    bool has_nul = false;
    bool valid_existing = true;
    for (std::size_t i = 0; i < kServerIpSlotBytes; ++i) {
        current[i] = static_cast<char>(m.read8(kServerIpGuestAddr + static_cast<std::uint32_t>(i)));
        if (current[i] == '\0') {
            has_nul = true;
            break;
        }
        if (!is_valid_inline_host_char(static_cast<unsigned char>(current[i]))) {
            valid_existing = false;
        }
    }

    const bool matches_retail =
        std::string_view(current.data(), kDefaultServerIp.size()) == kDefaultServerIp &&
        current[kDefaultServerIp.size()] == '\0';

    if (!matches_retail && !(g_net.inline_slot_patched && has_nul && valid_existing)) {
        std::fprintf(stderr,
                     "[afo/net] expected '%.*s' at 0x%08X, found unexpected bytes; skipping patch\n",
                     static_cast<int>(kDefaultServerIp.size()), kDefaultServerIp.data(),
                     kServerIpGuestAddr);
        return false;
    }

    for (std::size_t i = 0; i < kServerIpSlotBytes; ++i) {
        const std::uint8_t byte = (i < ip_str.size()) ? static_cast<std::uint8_t>(ip_str[i]) : 0u;
        m.write8(kServerIpGuestAddr + static_cast<std::uint32_t>(i), byte);
    }
    g_net.inline_slot_patched = true;
    return true;
}

bool resolve_server_ip_locked(dream::Memory& m) {
    if (g_net.server_ip_resolved && g_net.server_ip_net != 0u)
        return true;

    std::string target = g_net.configured_host;
    if (target.empty()) {
        // Fallback: read directly from guest RAM slot
        std::array<char, kServerIpSlotBytes> buf{};
        for (std::size_t i = 0; i < kServerIpSlotBytes - 1; ++i) {
            buf[i] = static_cast<char>(m.read8(kServerIpGuestAddr + static_cast<std::uint32_t>(i)));
            if (buf[i] == '\0')
                break;
        }
        target = buf.data();
    }
    if (target.empty())
        return false;

    in_addr ia{};
    if (::inet_pton(AF_INET, target.c_str(), &ia) == 1) {
        g_net.server_ip_net = ia.s_addr;
        g_net.server_ip_resolved = true;
        return true;
    }

    if (!ensure_wsa_locked())
        return false;

    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = nullptr;
    const int gai = ::getaddrinfo(target.c_str(), nullptr, &hints, &res);
    if (gai != 0 || res == nullptr) {
        std::fprintf(stderr, "[afo/net] getaddrinfo('%s') failed: %d\n", target.c_str(), gai);
        if (res != nullptr)
            ::freeaddrinfo(res);
        return false;
    }

    const auto* sin = reinterpret_cast<const sockaddr_in*>(res->ai_addr);
    g_net.server_ip_net = sin->sin_addr.s_addr;
    g_net.server_ip_resolved = true;
    ::freeaddrinfo(res);

    const std::string resolved_str = format_ipv4(g_net.server_ip_net);
    patch_guest_inline_ip(m, resolved_str);
    std::printf("[afo/net] resolved '%s' -> %s\n", target.c_str(), resolved_str.c_str());
    return true;
}

SocketSlot* get_slot_locked(std::uint32_t guest_fd) noexcept {
    const int fd = static_cast<int>(static_cast<std::int32_t>(guest_fd));
    if (fd <= 0 || fd >= kMaxGuestFds)
        return nullptr;
    if (!g_net.fds[fd].is_open())
        return nullptr;
    return &g_net.fds[fd];
}

int allocate_slot_locked() noexcept {
    for (int fd = 1; fd < kMaxGuestFds; ++fd) {
        if (!g_net.fds[fd].is_open())
            return fd;
    }
    return -1;
}

void update_connect_progress_locked(SocketSlot& slot) noexcept {
    if (!slot.connecting || !slot.is_open())
        return;
    fd_set wfds{};
    fd_set efds{};
    FD_ZERO(&wfds);
    FD_ZERO(&efds);
    FD_SET(slot.sock, &wfds);
    FD_SET(slot.sock, &efds);
    timeval tv0{0, 0};
    const int rc = ::select(0, nullptr, &wfds, &efds, &tv0);
    if (rc > 0 && (FD_ISSET(slot.sock, &wfds) || FD_ISSET(slot.sock, &efds))) {
        int so_err = 0;
        int optlen = sizeof(so_err);
        if (::getsockopt(slot.sock, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&so_err),
                         &optlen) == 0 &&
            so_err == 0 && FD_ISSET(slot.sock, &wfds)) {
            slot.connecting = false;
            slot.connected = true;
            net_trace("async connect completed -> connected");
        } else if (so_err != 0 || FD_ISSET(slot.sock, &efds)) {
            slot.connecting = false;
            slot.connected = false;
            net_trace("async connect failed: wsa_err=%d", so_err);
        }
    }
}
#endif

}  // namespace

bool apply_server_ip_patch(dream::System& sys, dreamcomp::Settings& settings) {
    shutdown_sockets();

    // Refresh trace flag on port start
    g_net.trace_checked.store(false, std::memory_order_release);
    (void)is_trace_enabled();

    std::lock_guard<std::mutex> lock(g_net.mutex);
    g_net.server_ip_net = 0;
    g_net.server_ip_resolved = false;
    g_net.disabled = false;
    g_net.inline_slot_patched = false;

    const std::string raw = trim_ascii(settings.get("server_host", "default"));
    if (iequals_ascii(raw, "offline") || iequals_ascii(raw, "disabled")) {
        g_net.disabled = true;
        g_net.configured_host.clear();
        std::printf("[afo/net] server_host=%s; online redirect disabled (keeping retail IP %.*s)\n",
                    raw.c_str(), static_cast<int>(kDefaultServerIp.size()), kDefaultServerIp.data());
        return false;
    }

    const std::string effective =
        (raw.empty() || iequals_ascii(raw, "default")) ? std::string(kDreamcastLiveIp) : raw;
    g_net.configured_host = effective;

#ifdef _WIN32
    in_addr ia{};
    if (::inet_pton(AF_INET, effective.c_str(), &ia) == 1) {
        g_net.server_ip_net = ia.s_addr;
        g_net.server_ip_resolved = true;
        if (patch_guest_inline_ip(sys.memory, effective)) {
            std::printf("[afo/net] server_host -> %s (patched 0x%08X)\n", effective.c_str(),
                        kServerIpGuestAddr);
            return true;
        }
        return false;
    }

    std::printf("[afo/net] server_host='%s' queued for lazy DNS resolution on Network init\n",
                effective.c_str());
    return true;
#else
    (void)sys;
    return false;
#endif
}

void shutdown_sockets() {
    std::lock_guard<std::mutex> lock(g_net.mutex);
    close_all_sockets_locked();
}

}  // namespace afo::net

// =================================================================================================
// Guest [hooks]: FlashROM ISP profile + CModemLink state machine + NexGenIP -> Winsock2 bridge
// =================================================================================================

DC_HOOK_ENTRY(net_load_isp_config) {
    // fn_0c067b24(IspConfig* out) -> returns 1 on valid ISP info.
    const std::uint32_t obj = c.r[4];
    afo::net::net_trace("net_load_isp_config(obj=0x%08X)", obj);
    if (obj == 0) {
        c.r[0] = 0u;
        return true;
    }

    std::string server_label = "146.185.135.179";
    {
        std::lock_guard<std::mutex> lock(afo::net::g_net.mutex);
        if (afo::net::g_net.disabled)
            server_label = "OFFLINE";
        else if (!afo::net::g_net.configured_host.empty())
            server_label = afo::net::g_net.configured_host;
    }

    m.write32(obj + 0x088u, 0u);
    afo::net::write_guest_cstr(m, obj + 0x08Cu, server_label, 64);
    afo::net::write_guest_cstr(m, obj + 0x0CCu, "dreamcast", 64);
    afo::net::write_guest_cstr(m, obj + 0x10Cu, "dreamcast", 64);
    afo::net::write_guest_cstr(m, obj + 0x18Cu, "auriga.segasoft.com", 64);
    m.write32(obj + 0x1CCu, 0u);

    m.write8(obj + 0x1D4u, 0u);
    m.write8(obj + 0x1F4u, 0u);
    m.write8(obj + 0x214u, 0u);
    afo::net::write_guest_cstr(m, obj + 0x234u, server_label, 32);
    m.write8(obj + 0x254u, 0u);

    c.r[0] = 1u;
    return true;
}

DC_HOOK_ENTRY(net_link_init) {
    // fn_0c010090(CModemLink* self, IspConfig* isp, const char* hostname) -> returns 1
    const std::uint32_t self = c.r[4];
    const std::uint32_t hostname = c.r[6];

    std::lock_guard<std::mutex> lock(afo::net::g_net.mutex);
    if (afo::net::g_net.disabled) {
        afo::net::net_trace("net_link_init: offline/disabled mode, failing cleanly");
        c.r[0] = 0u;
        return true;
    }

#ifdef _WIN32
    if (!afo::net::ensure_wsa_locked()) {
        c.r[0] = 0u;
        return true;
    }
    afo::net::resolve_server_ip_locked(m);
#endif

    // Zero CModemLink struct (0x38D8 bytes, matching fn_0c0c6488(self, 0, 0x38D8))
    for (std::uint32_t i = 0; i < 0x38D8u; i += 4u)
        m.write32(self + i, 0u);

    m.write32(self + 80u, 0u);
    m.write32(self + 84u, 1u);   // link initialized
    m.write32(self + 88u, 4u);   // state == 4 (READY_TO_DIAL; awaits UI OK -> self+92 = 1)
    m.write32(self + 92u, 0u);
    m.write32(self + 96u, 1u);   // interface active
    m.write8(self + 0x5E4u, 0xFFu);
    m.write32(self + 0x5F0u, 1u);
    m.write32(self + 0x5F4u, 1u);
    m.write32(self + 0x5F8u, 0u);
    m.write32(self + 0x5FCu, hostname);

    m.write32(afo::net::kModemFlagAAddr, 1u);
    m.write32(afo::net::kModemFlagBAddr, 0u);
    m.write32(afo::net::kModemLastErrAddr, 0u);
    afo::net::set_ng_errno(m, afo::net::kNgEok);

    afo::net::net_trace("net_link_init(self=0x%08X, server='%s') -> state 4 (READY_TO_DIAL)", self,
                        afo::net::g_net.configured_host.c_str());
    c.r[0] = 1u;
    return true;
}

DC_HOOK_ENTRY(net_link_shutdown) {
    // fn_0c010162(CModemLink* self)
    const std::uint32_t self = c.r[4];
    afo::net::net_trace("net_link_shutdown(self=0x%08X)", self);

    std::lock_guard<std::mutex> lock(afo::net::g_net.mutex);
    afo::net::close_all_sockets_locked();

    m.write32(self + 80u, 0u);
    m.write32(self + 84u, 0u);
    m.write32(self + 88u, 0u);
    m.write32(self + 92u, 0u);
    m.write32(self + 96u, 0u);
    m.write32(afo::net::kModemFlagBAddr, 0u);
    c.r[0] = 0u;
    return true;
}

DC_HOOK_ENTRY(net_link_poll) {
    // fn_0c0101f0(CModemLink* self) -> 1 connected, -1 disconnected
    const std::uint32_t self = c.r[4];
    const std::uint32_t active = m.read32(self + 96u);
    const std::uint32_t inited = m.read32(self + 84u);
    if (active != 0u && inited != 0u) {
        const std::uint32_t dial_confirmed = m.read32(self + 92u);
        if (dial_confirmed == 0u) {
            m.write32(self + 88u, 4u);
            c.r[0] = 0u;
            return true;
        }
        m.write32(self + 88u, 8u);
        m.write8(self + 0x5E4u, 0xFFu);
        m.write32(self + 0x5F4u, 1u);
        c.r[0] = 1u;
    } else {
        c.r[0] = 0xFFFFFFFFu;
    }
    return true;
}

DC_HOOK_ENTRY(net_link_get_server) {
    // fn_0c010388(CModemLink* self, sockaddr_in* out, uint16_t port) -> 1 ok, -1 error, 0 no link
    const std::uint32_t self = c.r[4];
    const std::uint32_t out = c.r[5];
    const std::uint16_t port = static_cast<std::uint16_t>(c.r[6] & 0xFFFFu);

    if (m.read32(self + 0x5F4u) == 0u) {
        c.r[0] = 0u;
        return true;
    }
    if (m.read32(self + 84u) == 0u || m.read32(self + 88u) != 8u) {
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

#ifdef _WIN32
    std::lock_guard<std::mutex> lock(afo::net::g_net.mutex);
    if (!afo::net::resolve_server_ip_locked(m)) {
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

    sockaddr_in sa{};
    sa.sin_family = AF_INET;
    sa.sin_port = htons(port);
    sa.sin_addr.s_addr = afo::net::g_net.server_ip_net;
    afo::net::write_guest_sockaddr_in(m, out, sa);

    afo::net::net_trace("net_link_get_server(port=%u) -> %s:%u", static_cast<unsigned>(port),
                        afo::net::format_ipv4(sa.sin_addr.s_addr).c_str(),
                        static_cast<unsigned>(port));
    c.r[0] = 1u;
#else
    (void)out;
    (void)port;
    c.r[0] = 0xFFFFFFFFu;
#endif
    return true;
}

DC_HOOK_ENTRY(net_link_retry_dns) {
    c.r[0] = 0u;
    return true;
}

DC_HOOK_ENTRY(net_link_get_status) {
    c.r[0] = 0u;
    return true;
}

DC_HOOK_ENTRY(net_link_reset_error) {
    m.write32(afo::net::kModemLastErrAddr, 0u);
    if (c.r[4] != 0u)
        m.write32(c.r[4] + 0x5F8u, 0u);
    c.r[0] = 1u;
    return true;
}

DC_HOOK_ENTRY(net_link_get_baud) {
    c.r[0] = 56000u;
    return true;
}

DC_HOOK_ENTRY(net_socket) {
    // fn_0c0ca368(int domain, int type, int protocol) -> guest_fd or -1
    const int domain = static_cast<int>(static_cast<std::int32_t>(c.r[4]));
    const int type = static_cast<int>(static_cast<std::int32_t>(c.r[5]));
    const int protocol = static_cast<int>(static_cast<std::int32_t>(c.r[6]));

#ifdef _WIN32
    std::lock_guard<std::mutex> lock(afo::net::g_net.mutex);
    if (domain != afo::net::kNgAfInet) {
        afo::net::set_ng_errno(m, afo::net::kNgEprotonosupport);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

    int host_type = 0;
    if (type == afo::net::kNgSockStream) {
        host_type = SOCK_STREAM;
    } else if (type == afo::net::kNgSockDgram) {
        host_type = SOCK_DGRAM;
    } else {
        afo::net::set_ng_errno(m, afo::net::kNgEsocktnosupport);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

    if (!afo::net::ensure_wsa_locked()) {
        afo::net::set_ng_errno(m, afo::net::kNgEnetDown);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

    const int guest_fd = afo::net::allocate_slot_locked();
    if (guest_fd < 0) {
        afo::net::set_ng_errno(m, afo::net::kNgEmfile);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

    SOCKET s = ::socket(AF_INET, host_type, protocol);
    if (s == INVALID_SOCKET) {
        const int wsa_err = ::WSAGetLastError();
        afo::net::set_ng_errno(m, afo::net::wsa_to_ng_errno(wsa_err));
        afo::net::net_trace("socket(domain=%d, type=%d, proto=%d) FAILED wsa=%d", domain, type,
                            protocol, wsa_err);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

    bool nonblocking = false;
    if (type == afo::net::kNgSockDgram) {
        // AFO does not call fcntl(O_NONBLOCK) on UDP sockets, and Windows throws phantom
        // WSAECONNRESET on unreachable ICMP responses unless SIO_UDP_CONNRESET is disabled.
        u_long nb = 1u;
        ::ioctlsocket(s, FIONBIO, &nb);
        nonblocking = true;

        BOOL new_behavior = FALSE;
        DWORD bytes_returned = 0;
        ::WSAIoctl(s, afo::net::kSioUdpConnreset, &new_behavior, sizeof(new_behavior), nullptr, 0,
                   &bytes_returned, nullptr, nullptr);
    }

    auto& slot = afo::net::g_net.fds[guest_fd];
    slot.sock = s;
    slot.domain = domain;
    slot.type = type;
    slot.protocol = protocol;
    slot.nonblocking = nonblocking;
    slot.connecting = false;
    slot.connected = false;

    afo::net::set_ng_errno(m, afo::net::kNgEok);
    afo::net::net_trace("socket(%s) -> fd=%d",
                        (type == afo::net::kNgSockStream) ? "TCP" : "UDP", guest_fd);
    c.r[0] = static_cast<std::uint32_t>(guest_fd);
#else
    (void)domain;
    (void)type;
    (void)protocol;
    afo::net::set_ng_errno(m, afo::net::kNgEnetDown);
    c.r[0] = 0xFFFFFFFFu;
#endif
    return true;
}

DC_HOOK_ENTRY(net_bind) {
    // fn_0c0c9ce4(int s, const sockaddr* name, int namelen) -> 0 or -1
    const std::uint32_t guest_fd = c.r[4];
    const std::uint32_t name_ptr = c.r[5];
    const std::uint32_t namelen = c.r[6];

#ifdef _WIN32
    std::lock_guard<std::mutex> lock(afo::net::g_net.mutex);
    auto* slot = afo::net::get_slot_locked(guest_fd);
    if (!slot) {
        afo::net::set_ng_errno(m, afo::net::kNgEbadf);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

    sockaddr_in sa{};
    if (!afo::net::read_guest_sockaddr_in(m, name_ptr, namelen, sa)) {
        afo::net::set_ng_errno(m, afo::net::kNgEinval);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

    if (slot->type == afo::net::kNgSockDgram && ntohs(sa.sin_port) == 7980u)
        sa.sin_addr.s_addr = htonl(INADDR_ANY);

    BOOL reuse = TRUE;
    ::setsockopt(slot->sock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse),
                 sizeof(reuse));

    int rc = ::bind(slot->sock, reinterpret_cast<const sockaddr*>(&sa), sizeof(sa));
    if (rc == SOCKET_ERROR && ::WSAGetLastError() == WSAEADDRNOTAVAIL) {
        sa.sin_addr.s_addr = htonl(INADDR_ANY);
        rc = ::bind(slot->sock, reinterpret_cast<const sockaddr*>(&sa), sizeof(sa));
    }

    if (rc == SOCKET_ERROR) {
        const int wsa_err = ::WSAGetLastError();
        afo::net::set_ng_errno(m, afo::net::wsa_to_ng_errno(wsa_err));
        afo::net::net_trace("bind(fd=%u, %s:%u) FAILED wsa=%d", guest_fd,
                            afo::net::format_ipv4(sa.sin_addr.s_addr).c_str(),
                            static_cast<unsigned>(ntohs(sa.sin_port)), wsa_err);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

    slot->bound_port = ntohs(sa.sin_port);
    if (slot->type == afo::net::kNgSockDgram && slot->bound_port == 7980u) {
        afo::net::g_net.udp_7980_fd = static_cast<int>(guest_fd);
        afo::net::net_trace("bind(fd=%u) registered as unified UDP 7980 hole-punch socket",
                            guest_fd);
    }

    afo::net::set_ng_errno(m, afo::net::kNgEok);
    afo::net::net_trace("bind(fd=%u, %s:%u) -> 0", guest_fd,
                        afo::net::format_ipv4(sa.sin_addr.s_addr).c_str(),
                        static_cast<unsigned>(slot->bound_port));
    c.r[0] = 0u;
#else
    (void)guest_fd;
    (void)name_ptr;
    (void)namelen;
    afo::net::set_ng_errno(m, afo::net::kNgEnetDown);
    c.r[0] = 0xFFFFFFFFu;
#endif
    return true;
}

DC_HOOK_ENTRY(net_connect) {
    // fn_0c0c9d94(int s, const sockaddr* name, int namelen) -> 0 or -1
    const std::uint32_t guest_fd = c.r[4];
    const std::uint32_t name_ptr = c.r[5];
    const std::uint32_t namelen = c.r[6];

#ifdef _WIN32
    std::lock_guard<std::mutex> lock(afo::net::g_net.mutex);
    auto* slot = afo::net::get_slot_locked(guest_fd);
    if (!slot) {
        afo::net::set_ng_errno(m, afo::net::kNgEbadf);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

    sockaddr_in sa{};
    if (!afo::net::read_guest_sockaddr_in(m, name_ptr, namelen, sa)) {
        afo::net::set_ng_errno(m, afo::net::kNgEinval);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

    if (slot->connected) {
        afo::net::set_ng_errno(m, afo::net::kNgEisconn);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

    if (slot->connecting) {
        fd_set wfds{};
        fd_set efds{};
        FD_ZERO(&wfds);
        FD_ZERO(&efds);
        FD_SET(slot->sock, &wfds);
        FD_SET(slot->sock, &efds);
        timeval tv0{0, 0};
        const int sel = ::select(0, nullptr, &wfds, &efds, &tv0);
        if (sel > 0 && (FD_ISSET(slot->sock, &wfds) || FD_ISSET(slot->sock, &efds))) {
            int so_err = 0;
            int optlen = sizeof(so_err);
            if (::getsockopt(slot->sock, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&so_err),
                             &optlen) == 0 &&
                so_err == 0 && FD_ISSET(slot->sock, &wfds)) {
                slot->connecting = false;
                slot->connected = true;
                afo::net::set_ng_errno(m, afo::net::kNgEok);
                afo::net::net_trace("connect(fd=%u, %s:%u) poll -> connected!", guest_fd,
                                    afo::net::format_ipv4(sa.sin_addr.s_addr).c_str(),
                                    static_cast<unsigned>(ntohs(sa.sin_port)));
                c.r[0] = 0u;
                return true;
            }
            slot->connecting = false;
            slot->connected = false;
            const std::int32_t ng_err =
                afo::net::wsa_to_ng_errno(so_err != 0 ? so_err : WSAECONNREFUSED);
            afo::net::set_ng_errno(m, ng_err);
            afo::net::net_trace("connect(fd=%u) poll -> failed so_err=%d ng=%d", guest_fd, so_err,
                                ng_err);
            c.r[0] = 0xFFFFFFFFu;
            return true;
        }
        afo::net::set_ng_errno(m, afo::net::kNgEalready);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

    const int rc = ::connect(slot->sock, reinterpret_cast<const sockaddr*>(&sa), sizeof(sa));
    if (rc == 0) {
        slot->connecting = false;
        slot->connected = true;
        afo::net::set_ng_errno(m, afo::net::kNgEok);
        afo::net::net_trace("connect(fd=%u, %s:%u) -> 0", guest_fd,
                            afo::net::format_ipv4(sa.sin_addr.s_addr).c_str(),
                            static_cast<unsigned>(ntohs(sa.sin_port)));
        c.r[0] = 0u;
        return true;
    }

    const int wsa_err = ::WSAGetLastError();
    if (wsa_err == WSAEWOULDBLOCK || wsa_err == WSAEINPROGRESS) {
        slot->connecting = true;
        afo::net::set_ng_errno(m, afo::net::kNgEinprogress);
        afo::net::net_trace("connect(fd=%u, %s:%u) -> EINPROGRESS", guest_fd,
                            afo::net::format_ipv4(sa.sin_addr.s_addr).c_str(),
                            static_cast<unsigned>(ntohs(sa.sin_port)));
    } else if (wsa_err == WSAEISCONN) {
        slot->connecting = false;
        slot->connected = true;
        afo::net::set_ng_errno(m, afo::net::kNgEisconn);
    } else {
        afo::net::set_ng_errno(m, afo::net::wsa_to_ng_errno(wsa_err));
        afo::net::net_trace("connect(fd=%u, %s:%u) FAILED wsa=%d", guest_fd,
                            afo::net::format_ipv4(sa.sin_addr.s_addr).c_str(),
                            static_cast<unsigned>(ntohs(sa.sin_port)), wsa_err);
    }
    c.r[0] = 0xFFFFFFFFu;
#else
    (void)guest_fd;
    (void)name_ptr;
    (void)namelen;
    afo::net::set_ng_errno(m, afo::net::kNgEnetDown);
    c.r[0] = 0xFFFFFFFFu;
#endif
    return true;
}

DC_HOOK_ENTRY(net_fcntl) {
    // fn_0c0c9e40(int s, int cmd, ...) -> Hitachi ABI puts variadic cmd @ sp+0, arg @ sp+4
    const std::uint32_t guest_fd = c.r[4];
    const std::uint32_t cmd = m.read32(c.r[15]);
    const std::uint32_t arg = m.read32(c.r[15] + 4u);

#ifdef _WIN32
    std::lock_guard<std::mutex> lock(afo::net::g_net.mutex);
    auto* slot = afo::net::get_slot_locked(guest_fd);
    if (!slot) {
        afo::net::set_ng_errno(m, afo::net::kNgEbadf);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

    if (cmd == afo::net::kNgFcntlGetFl) {
        c.r[0] = slot->nonblocking ? afo::net::kNgONonBlock : 0u;
        return true;
    }
    if (cmd == afo::net::kNgFcntlSetFl) {
        const bool nb = (arg & afo::net::kNgONonBlock) != 0u;
        u_long mode = nb ? 1u : 0u;
        if (::ioctlsocket(slot->sock, FIONBIO, &mode) == SOCKET_ERROR) {
            afo::net::set_ng_errno(m, afo::net::wsa_to_ng_errno(::WSAGetLastError()));
            c.r[0] = 0xFFFFFFFFu;
            return true;
        }
        slot->nonblocking = nb;
        afo::net::net_trace("fcntl(fd=%u, F_SETFL, nb=%d)", guest_fd, nb ? 1 : 0);
        c.r[0] = 0u;
        return true;
    }

    afo::net::set_ng_errno(m, afo::net::kNgEinval);
    c.r[0] = 0xFFFFFFFFu;
#else
    (void)guest_fd;
    (void)cmd;
    (void)arg;
    afo::net::set_ng_errno(m, afo::net::kNgEinval);
    c.r[0] = 0xFFFFFFFFu;
#endif
    return true;
}

DC_HOOK_ENTRY(net_setsockopt) {
    // fn_0c0ca310(int s, int level, int optname, const void* optval, int optlen)
    const std::uint32_t guest_fd = c.r[4];
    const std::uint32_t level = c.r[5];
    const std::uint32_t optname = c.r[6];
    const std::uint32_t optval = c.r[7];
    const std::uint32_t optlen = m.read32(c.r[15]);

#ifdef _WIN32
    std::lock_guard<std::mutex> lock(afo::net::g_net.mutex);
    auto* slot = afo::net::get_slot_locked(guest_fd);
    if (!slot) {
        afo::net::set_ng_errno(m, afo::net::kNgEbadf);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

    if (level == afo::net::kNgSolSocket && optval != 0u) {
        if ((optname == afo::net::kNgSoSndTimeo || optname == afo::net::kNgSoRcvTimeo) &&
            optlen >= 8u) {
            const std::int32_t tv_sec = static_cast<std::int32_t>(m.read32(optval));
            const std::int32_t tv_usec = static_cast<std::int32_t>(m.read32(optval + 4u));
            const DWORD ms = static_cast<DWORD>(std::max<std::int64_t>(
                0, static_cast<std::int64_t>(tv_sec) * 1000 + tv_usec / 1000));
            const int host_opt =
                (optname == afo::net::kNgSoSndTimeo) ? SO_SNDTIMEO : SO_RCVTIMEO;
            ::setsockopt(slot->sock, SOL_SOCKET, host_opt, reinterpret_cast<const char*>(&ms),
                         sizeof(ms));
        } else if (optlen >= 4u) {
            const int val = static_cast<int>(static_cast<std::int32_t>(m.read32(optval)));
            int host_opt = 0;
            if (optname == afo::net::kNgSoReuseAddr)
                host_opt = SO_REUSEADDR;
            else if (optname == afo::net::kNgSoBroadcast)
                host_opt = SO_BROADCAST;
            else if (optname == afo::net::kNgSoSndBuf)
                host_opt = SO_SNDBUF;
            else if (optname == afo::net::kNgSoRcvBuf)
                host_opt = SO_RCVBUF;

            if (host_opt != 0) {
                ::setsockopt(slot->sock, SOL_SOCKET, host_opt,
                             reinterpret_cast<const char*>(&val), sizeof(val));
            }
        }
    }

    afo::net::set_ng_errno(m, afo::net::kNgEok);
    afo::net::net_trace("setsockopt(fd=%u, lvl=0x%X, opt=0x%X, len=%u) -> 0", guest_fd, level,
                        optname, optlen);
    c.r[0] = 0u;
#else
    (void)guest_fd;
    (void)level;
    (void)optname;
    (void)optval;
    (void)optlen;
    afo::net::set_ng_errno(m, afo::net::kNgEnetDown);
    c.r[0] = 0xFFFFFFFFu;
#endif
    return true;
}

DC_HOOK_ENTRY(net_select) {
    // fn_0c0c9fa0(int nfds, fd_set* readfds, fd_set* writefds, fd_set* exceptfds, timeval* timeout)
    const int nfds = std::clamp(static_cast<int>(static_cast<std::int32_t>(c.r[4])), 0,
                                afo::net::kMaxGuestFds);
    const std::uint32_t rfds_ptr = c.r[5];
    const std::uint32_t wfds_ptr = c.r[6];
    const std::uint32_t efds_ptr = c.r[7];
    const std::uint32_t timeout_ptr = m.read32(c.r[15]);

#ifdef _WIN32
    std::lock_guard<std::mutex> lock(afo::net::g_net.mutex);

    const std::uint32_t in_r = rfds_ptr ? m.read32(rfds_ptr) : 0u;
    const std::uint32_t in_w = wfds_ptr ? m.read32(wfds_ptr) : 0u;
    const std::uint32_t in_e = efds_ptr ? m.read32(efds_ptr) : 0u;

    fd_set hr{};
    fd_set hw{};
    fd_set he{};
    FD_ZERO(&hr);
    FD_ZERO(&hw);
    FD_ZERO(&he);

    for (int fd = 0; fd < nfds; ++fd) {
        const std::uint32_t bit = 1u << fd;
        const bool want_r = (in_r & bit) != 0u;
        const bool want_w = (in_w & bit) != 0u;
        const bool want_e = (in_e & bit) != 0u;
        if (!want_r && !want_w && !want_e)
            continue;

        auto* slot = afo::net::get_slot_locked(static_cast<std::uint32_t>(fd));
        if (!slot) {
            afo::net::set_ng_errno(m, afo::net::kNgEbadf);
            c.r[0] = 0xFFFFFFFFu;
            return true;
        }
        if (want_r)
            FD_SET(slot->sock, &hr);
        if (want_w)
            FD_SET(slot->sock, &hw);
        if (want_e)
            FD_SET(slot->sock, &he);
    }

    if (hr.fd_count == 0 && hw.fd_count == 0 && he.fd_count == 0) {
        if (rfds_ptr)
            m.write32(rfds_ptr, 0u);
        if (wfds_ptr)
            m.write32(wfds_ptr, 0u);
        if (efds_ptr)
            m.write32(efds_ptr, 0u);
        c.r[0] = 0u;
        return true;
    }

    timeval tv{0, 0};
    if (timeout_ptr != 0u) {
        const std::int32_t sec = static_cast<std::int32_t>(m.read32(timeout_ptr));
        const std::int32_t usec = static_cast<std::int32_t>(m.read32(timeout_ptr + 4u));
        const std::int64_t total_usec =
            std::clamp<std::int64_t>(static_cast<std::int64_t>(sec) * 1000000 + usec, 0,
                                     afo::net::kMaxSelectTimeoutUsec);
        tv.tv_sec = 0;
        tv.tv_usec = static_cast<long>(total_usec);
    }

    const int rc = ::select(0, (hr.fd_count > 0) ? &hr : nullptr,
                            (hw.fd_count > 0) ? &hw : nullptr,
                            (he.fd_count > 0) ? &he : nullptr, &tv);
    if (rc == SOCKET_ERROR) {
        afo::net::set_ng_errno(m, afo::net::wsa_to_ng_errno(::WSAGetLastError()));
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

    std::uint32_t out_r = 0u;
    std::uint32_t out_w = 0u;
    std::uint32_t out_e = 0u;
    for (int fd = 1; fd < nfds; ++fd) {
        auto* slot = afo::net::get_slot_locked(static_cast<std::uint32_t>(fd));
        if (!slot)
            continue;
        const std::uint32_t bit = 1u << fd;
        if (hr.fd_count > 0 && FD_ISSET(slot->sock, &hr))
            out_r |= bit;
        if (hw.fd_count > 0 && FD_ISSET(slot->sock, &hw)) {
            out_w |= bit;
            if (slot->connecting)
                afo::net::update_connect_progress_locked(*slot);
        }
        if (he.fd_count > 0 && FD_ISSET(slot->sock, &he)) {
            out_e |= bit;
            if (slot->connecting)
                afo::net::update_connect_progress_locked(*slot);
        }
    }

    if (rfds_ptr)
        m.write32(rfds_ptr, out_r);
    if (wfds_ptr)
        m.write32(wfds_ptr, out_w);
    if (efds_ptr)
        m.write32(efds_ptr, out_e);

    if (rc > 0)
        afo::net::net_trace("select -> %d (r=0x%X w=0x%X e=0x%X)", rc, out_r, out_w, out_e);
    c.r[0] = static_cast<std::uint32_t>(rc);
#else
    (void)nfds;
    (void)rfds_ptr;
    (void)wfds_ptr;
    (void)efds_ptr;
    (void)timeout_ptr;
    afo::net::set_ng_errno(m, afo::net::kNgEnetDown);
    c.r[0] = 0xFFFFFFFFu;
#endif
    return true;
}

DC_HOOK_ENTRY(net_recvfrom) {
    // fn_0c0c9f20(int s, void* buf, int len, int flags, sockaddr* from, int* fromlen)
    const std::uint32_t guest_fd = c.r[4];
    const std::uint32_t buf_ptr = c.r[5];
    const int len = static_cast<int>(static_cast<std::int32_t>(c.r[6]));
    const int flags = static_cast<int>(static_cast<std::int32_t>(c.r[7]));
    const std::uint32_t from_ptr = m.read32(c.r[15]);
    const std::uint32_t fromlen_ptr = m.read32(c.r[15] + 4u);

#ifdef _WIN32
    std::lock_guard<std::mutex> lock(afo::net::g_net.mutex);
    auto* slot = afo::net::get_slot_locked(guest_fd);
    if (!slot) {
        afo::net::set_ng_errno(m, afo::net::kNgEbadf);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }
    if (buf_ptr == 0u || len < 0) {
        afo::net::set_ng_errno(m, afo::net::kNgEinval);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }
    if (from_ptr != 0u && (fromlen_ptr == 0u || m.read32(fromlen_ptr) < 16u)) {
        afo::net::set_ng_errno(m, afo::net::kNgEinval);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

    if (slot->connecting)
        afo::net::update_connect_progress_locked(*slot);

    std::array<char, 8192> stack_buf{};
    std::vector<char> heap_buf;
    char* host_buf = stack_buf.data();
    if (static_cast<std::size_t>(len) > stack_buf.size()) {
        heap_buf.resize(static_cast<std::size_t>(len));
        host_buf = heap_buf.data();
    }

    sockaddr_in from_sa{};
    int from_len = sizeof(from_sa);
    const int win_flags = (flags & afo::net::kNgMsgPeek) ? MSG_PEEK : 0;

    const int rc = ::recvfrom(slot->sock, host_buf, len, win_flags,
                              from_ptr ? reinterpret_cast<sockaddr*>(&from_sa) : nullptr,
                              from_ptr ? &from_len : nullptr);
    if (rc == SOCKET_ERROR) {
        const int wsa_err = ::WSAGetLastError();
        afo::net::set_ng_errno(m, afo::net::wsa_to_ng_errno(wsa_err));
        if (wsa_err != WSAEWOULDBLOCK)
            afo::net::net_trace("recvfrom(fd=%u, len=%d) FAILED wsa=%d", guest_fd, len, wsa_err);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

    for (int i = 0; i < rc; ++i)
        m.write8(buf_ptr + static_cast<std::uint32_t>(i), static_cast<std::uint8_t>(host_buf[i]));

    if (from_ptr != 0u) {
        afo::net::write_guest_sockaddr_in(m, from_ptr, from_sa);
        m.write32(fromlen_ptr, 16u);
        afo::net::net_trace("recvfrom(fd=%u, type=%s) <- %d bytes from %s:%u", guest_fd,
                            (slot->type == afo::net::kNgSockStream) ? "TCP" : "UDP", rc,
                            afo::net::format_ipv4(from_sa.sin_addr.s_addr).c_str(),
                            static_cast<unsigned>(ntohs(from_sa.sin_port)));
    } else {
        afo::net::net_trace("recvfrom(fd=%u, type=%s) <- %d bytes", guest_fd,
                            (slot->type == afo::net::kNgSockStream) ? "TCP" : "UDP", rc);
    }
    c.r[0] = static_cast<std::uint32_t>(rc);
#else
    (void)guest_fd;
    (void)buf_ptr;
    (void)len;
    (void)flags;
    (void)from_ptr;
    (void)fromlen_ptr;
    afo::net::set_ng_errno(m, afo::net::kNgEnetDown);
    c.r[0] = 0xFFFFFFFFu;
#endif
    return true;
}

DC_HOOK_ENTRY(net_sendto) {
    // fn_0c0ca29c(int s, const void* buf, int len, int flags, const sockaddr* to, int tolen)
    const std::uint32_t guest_fd = c.r[4];
    const std::uint32_t buf_ptr = c.r[5];
    const int len = static_cast<int>(static_cast<std::int32_t>(c.r[6]));
    const int flags = static_cast<int>(static_cast<std::int32_t>(c.r[7]));
    const std::uint32_t to_ptr = m.read32(c.r[15]);
    const std::uint32_t tolen = m.read32(c.r[15] + 4u);
    (void)flags;

#ifdef _WIN32
    std::lock_guard<std::mutex> lock(afo::net::g_net.mutex);
    auto* slot = afo::net::get_slot_locked(guest_fd);
    if (!slot) {
        afo::net::set_ng_errno(m, afo::net::kNgEbadf);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }
    if (buf_ptr == 0u || len < 0) {
        afo::net::set_ng_errno(m, afo::net::kNgEinval);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

    sockaddr_in to_sa{};
    if (to_ptr != 0u && !afo::net::read_guest_sockaddr_in(m, to_ptr, tolen, to_sa)) {
        afo::net::set_ng_errno(m, afo::net::kNgEinval);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

    if (slot->connecting)
        afo::net::update_connect_progress_locked(*slot);

    std::array<char, 8192> stack_buf{};
    std::vector<char> heap_buf;
    char* host_buf = stack_buf.data();
    if (static_cast<std::size_t>(len) > stack_buf.size()) {
        heap_buf.resize(static_cast<std::size_t>(len));
        host_buf = heap_buf.data();
    }
    for (int i = 0; i < len; ++i)
        host_buf[i] = static_cast<char>(m.read8(buf_ptr + static_cast<std::uint32_t>(i)));

    SOCKET send_sock = slot->sock;
    bool punched_via_7980 = false;
    if (slot->type == afo::net::kNgSockDgram && slot->bound_port == 0u && to_ptr != 0u) {
        const int punch_fd = afo::net::g_net.udp_7980_fd;
        if (punch_fd > 0 && punch_fd < afo::net::kMaxGuestFds &&
            afo::net::g_net.fds[punch_fd].is_open() &&
            afo::net::g_net.fds[punch_fd].type == afo::net::kNgSockDgram) {
            send_sock = afo::net::g_net.fds[punch_fd].sock;
            punched_via_7980 = true;
        }
    }

    const int rc = (to_ptr != 0u)
                       ? ::sendto(send_sock, host_buf, len, 0,
                                  reinterpret_cast<const sockaddr*>(&to_sa), sizeof(to_sa))
                       : ::send(send_sock, host_buf, len, 0);
    if (rc == SOCKET_ERROR) {
        const int wsa_err = ::WSAGetLastError();
        afo::net::set_ng_errno(m, afo::net::wsa_to_ng_errno(wsa_err));
        if (wsa_err != WSAEWOULDBLOCK)
            afo::net::net_trace("sendto(fd=%u, len=%d) FAILED wsa=%d", guest_fd, len, wsa_err);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

    if (to_ptr != 0u) {
        afo::net::net_trace("sendto(fd=%u%s, type=%s) -> %d/%d bytes to %s:%u", guest_fd,
                            punched_via_7980 ? "->7980" : "",
                            (slot->type == afo::net::kNgSockStream) ? "TCP" : "UDP", rc, len,
                            afo::net::format_ipv4(to_sa.sin_addr.s_addr).c_str(),
                            static_cast<unsigned>(ntohs(to_sa.sin_port)));
    } else {
        afo::net::net_trace("sendto(fd=%u, type=%s) -> %d/%d bytes", guest_fd,
                            (slot->type == afo::net::kNgSockStream) ? "TCP" : "UDP", rc, len);
    }
    c.r[0] = static_cast<std::uint32_t>(rc);
#else
    (void)guest_fd;
    (void)buf_ptr;
    (void)len;
    (void)to_ptr;
    (void)tolen;
    afo::net::set_ng_errno(m, afo::net::kNgEnetDown);
    c.r[0] = 0xFFFFFFFFu;
#endif
    return true;
}

DC_HOOK_ENTRY(net_close) {
    // fn_0c0c9d4c(int s) -> 0 or -1
    const std::uint32_t guest_fd = c.r[4];

    std::lock_guard<std::mutex> lock(afo::net::g_net.mutex);
    auto* slot = afo::net::get_slot_locked(guest_fd);
    if (!slot) {
        afo::net::set_ng_errno(m, afo::net::kNgEbadf);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

#ifdef _WIN32
    ::closesocket(slot->sock);
#endif
    slot->reset();
    if (static_cast<int>(guest_fd) == afo::net::g_net.udp_7980_fd)
        afo::net::g_net.udp_7980_fd = -1;
    afo::net::set_ng_errno(m, afo::net::kNgEok);
    afo::net::net_trace("close(fd=%u) -> 0", guest_fd);
    c.r[0] = 0u;
    return true;
}

DC_HOOK_ENTRY(net_getsockname) {
    // fn_0c0ca40c(int s, sockaddr* name, int* namelen) -> 0 or -1
    const std::uint32_t guest_fd = c.r[4];
    const std::uint32_t name_ptr = c.r[5];
    const std::uint32_t namelen_ptr = c.r[6];

#ifdef _WIN32
    std::lock_guard<std::mutex> lock(afo::net::g_net.mutex);
    auto* slot = afo::net::get_slot_locked(guest_fd);
    if (!slot) {
        afo::net::set_ng_errno(m, afo::net::kNgEbadf);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }
    if (name_ptr == 0u || namelen_ptr == 0u || m.read32(namelen_ptr) < 16u) {
        afo::net::set_ng_errno(m, afo::net::kNgEinval);
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

    sockaddr_in sa{};
    int salen = sizeof(sa);
    if (::getsockname(slot->sock, reinterpret_cast<sockaddr*>(&sa), &salen) == SOCKET_ERROR) {
        const int wsa_err = ::WSAGetLastError();
        afo::net::set_ng_errno(m, afo::net::wsa_to_ng_errno(wsa_err));
        c.r[0] = 0xFFFFFFFFu;
        return true;
    }

    afo::net::write_guest_sockaddr_in(m, name_ptr, sa);
    m.write32(namelen_ptr, 16u);
    afo::net::net_trace("getsockname(fd=%u) -> %s:%u", guest_fd,
                        afo::net::format_ipv4(sa.sin_addr.s_addr).c_str(),
                        static_cast<unsigned>(ntohs(sa.sin_port)));
    c.r[0] = 0u;
#else
    (void)guest_fd;
    (void)name_ptr;
    (void)namelen_ptr;
    afo::net::set_ng_errno(m, afo::net::kNgEnetDown);
    c.r[0] = 0xFFFFFFFFu;
#endif
    return true;
}
