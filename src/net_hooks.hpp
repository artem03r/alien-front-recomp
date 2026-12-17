// Alien Front Online (USA) network and voice-chat integration hooks.
//
// Phase 1 (active):
//   Inline guest-RAM IPv4 redirection for the hardcoded SegaNet lobby/CGI server address
//   ("63.251.242.131" at 1ST_READ.BIN file offset 0x000FB118 -> guest RAM 0x8C10B118).
//
// Phase 2 (planned interfaces documented below):
//   1. Katana Modem / BBA HLE socket bridge: intercept Katana PPP/Modem/TCP-UDP/HTTP functions
//      via [hooks] in game/alienfront.toml and forward directly to host Winsock2/POSIX sockets.
//   2. Maple Microphone -> SDL3 audio capture: implement a dream::maple::Device expansion module
//      feeding SDL3 microphone PCM samples into AFO's Dreamcast Microphone voice chat path.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace dream {
class System;
}

namespace dreamcomp {
class Settings;
}

namespace afo::net {

// Guest address of the hardcoded SegaNet server IP in 1ST_READ.BIN (USA MK-51171 V1.000):
//   file offset 0x000FB118 + load_address 0x8C010000 = 0x8C10B118.
// Adjacent string "/cgi-bin" begins at 0x8C10B128 (file offset 0x000FB128), leaving a 16-byte
// inline slot (max 15 ASCII characters + NUL terminator).
inline constexpr std::uint32_t kServerIpGuestAddr = 0x8C10B118u;
inline constexpr std::string_view kDefaultServerIp = "63.251.242.131";
inline constexpr std::size_t kServerIpSlotBytes = 16;
inline constexpr std::size_t kMaxInlineHostLen = kServerIpSlotBytes - 1;

// Phase 1: Replaces the hardcoded retail SegaNet IPv4 literal at kServerIpGuestAddr with
// `settings.get("server_host", "default")` before the first SH-4 instruction executes.
//
// Safety checks:
// - Returns false without modifying RAM if `server_host` is empty or "default".
// - Verifies guest RAM at 0x8C10B118 actually holds "63.251.242.131\0" before patching.
// - Rejects replacements longer than kMaxInlineHostLen (15 chars) or containing invalid host
//   characters so adjacent rodata ("/cgi-bin" at 0x8C10B128) is never overwritten.
bool apply_server_ip_patch(dream::System& sys, dreamcomp::Settings& settings);

// -------------------------------------------------------------------------------------------------
// Phase 2 Planned Interfaces: Katana Modem/BBA Socket Bridge & Maple Microphone Capture
// -------------------------------------------------------------------------------------------------
// These declarations define the clean-room host boundary for online play without requiring a
// physical Dreamcast Modem or DreamPi dial-up bridge. Implementation activates once Katana
// Net/Modem/PPP symbols are mapped during --suggest-config and Ghidra symbol bring-up.

enum class NetLinkMode : std::uint8_t {
    Disabled = 0,     // Offline / Tactical mode only
    ModemHle = 1,     // Intercept Katana Modem/PPP/TCP calls and bridge to host sockets
    BbaHle = 2,       // Intercept Broadband Adapter / LAN calls (if supported or bridged)
};

struct Phase2NetConfig {
    NetLinkMode mode = NetLinkMode::Disabled;
    std::string server_host = "default";   // Private server hostname or IPv4 (DNS-resolved in Phase 2)
    std::uint16_t lobby_port_override = 0; // 0 = preserve guest-requested port
    bool enable_voice_chat = false;        // Enable Maple Microphone -> SDL3 capture bridge
    std::uint32_t mic_sample_rate_hz = 11025;
};

// Host-side socket abstraction that Katana [hooks] will dispatch into once guest network entry
// points (PPP dial/carrier, BSD-style socket/connect/send/recv/select, DNS lookup) are hooked.
class SocketBridge {
public:
    virtual ~SocketBridge() = default;
    virtual bool initialize(const Phase2NetConfig& cfg) = 0;
    virtual void shutdown() = 0;
    virtual int socket_open(int domain, int type, int protocol) = 0;
    virtual int socket_connect(int guest_fd, std::string_view host, std::uint16_t port) = 0;
    virtual int socket_send(int guest_fd, const std::uint8_t* data, std::size_t len, int flags) = 0;
    virtual int socket_recv(int guest_fd, std::uint8_t* out, std::size_t max_len, int flags) = 0;
    virtual int socket_close(int guest_fd) = 0;
};

// Maple Microphone bridge interface (IP.BIN peripheral mask 0x2799E10 includes Microphone).
// Once wired to dream::maple::Bus::attach_expansion() on Port A/B, an implementation captures
// host microphone PCM via SDL3 AudioStream (push-to-talk or thresholded) and serves Katana
// Maple kDataTransfer frames to the game's voice encoder.
class MapleMicBridge {
public:
    virtual ~MapleMicBridge() = default;
    virtual bool open_capture(std::uint32_t sample_rate_hz) = 0;
    virtual void close_capture() = 0;
    virtual std::size_t read_pcm_samples(std::int16_t* dst, std::size_t max_samples) = 0;
};

}  // namespace afo::net
