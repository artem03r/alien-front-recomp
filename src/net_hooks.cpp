// Alien Front Online (USA) network hooks implementation.
#include "net_hooks.hpp"

#include <array>
#include <cctype>
#include <cstdio>
#include <string>

#include "dream/runtime/system.h"
#include "dreamcomp/settings.h"

namespace afo::net {
namespace {

std::string trim_ascii(std::string_view s) {
    std::size_t begin = 0;
    while (begin < s.size() && std::isspace(static_cast<unsigned char>(s[begin])))
        ++begin;
    std::size_t end = s.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(s[end - 1])))
        --end;
    return std::string(s.substr(begin, end - begin));
}

bool is_valid_inline_host_char(unsigned char ch) noexcept {
    return std::isalnum(ch) || ch == '.' || ch == '-';
}

}  // namespace

bool apply_server_ip_patch(dream::System& sys, dreamcomp::Settings& settings) {
    const std::string host = trim_ascii(settings.get("server_host", "default"));
    if (host.empty() || host == "default") {
        std::printf("[afo/net] server_host=default; keeping retail server IP %.*s\n",
                    static_cast<int>(kDefaultServerIp.size()), kDefaultServerIp.data());
        return false;
    }

    if (host.size() > kMaxInlineHostLen) {
        std::fprintf(stderr,
                     "[afo/net] server_host '%s' (%zu chars) exceeds %zu-char inline slot at "
                     "0x%08X; refusing patch to avoid overwriting adjacent rodata\n",
                     host.c_str(), host.size(), kMaxInlineHostLen, kServerIpGuestAddr);
        return false;
    }

    for (unsigned char ch : host) {
        if (!is_valid_inline_host_char(ch)) {
            std::fprintf(stderr,
                         "[afo/net] server_host '%s' contains invalid character 0x%02X; "
                         "refusing patch\n",
                         host.c_str(), ch);
            return false;
        }
    }

    // Read and verify the retail IPv4 literal + NUL at 0x8C10B118 before touching guest RAM.
    std::array<char, kServerIpSlotBytes> current{};
    for (std::size_t i = 0; i < kServerIpSlotBytes; ++i)
        current[i] = static_cast<char>(sys.memory.read8(kServerIpGuestAddr + static_cast<std::uint32_t>(i)));

    const std::string_view expected_with_nul = kDefaultServerIp;
    const bool matches_expected =
        std::string_view(current.data(), expected_with_nul.size()) == expected_with_nul &&
        current[expected_with_nul.size()] == '\0';
    if (!matches_expected) {
        std::fprintf(stderr,
                     "[afo/net] expected '%.*s' at 0x%08X, found unexpected bytes; "
                     "skipping server_host patch\n",
                     static_cast<int>(kDefaultServerIp.size()), kDefaultServerIp.data(),
                     kServerIpGuestAddr);
        return false;
    }

    // Write replacement string and zero-fill the remainder of the 16-byte inline slot.
    for (std::size_t i = 0; i < kServerIpSlotBytes; ++i) {
        const std::uint8_t byte = (i < host.size()) ? static_cast<std::uint8_t>(host[i]) : 0u;
        sys.memory.write8(kServerIpGuestAddr + static_cast<std::uint32_t>(i), byte);
    }

    std::printf("[afo/net] patched server_host at 0x%08X -> '%s'\n", kServerIpGuestAddr,
                host.c_str());
    return true;
}

}  // namespace afo::net
