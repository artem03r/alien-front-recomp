// Alien Front Online (USA) network and voice-chat integration hooks.
//
// Phase 1 + Path A (active):
//   - Server IPv4 redirection for the hardcoded SegaNet lobby/CGI server address
//     ("63.251.242.131" at 1ST_READ.BIN file offset 0x000FB118 -> guest RAM 0x8C10B118),
//     defaulting to Dreamcast Live (146.185.135.179) unless overridden by `server_host`.
//   - Socket-Layer HLE via [hooks] -> host Winsock2 (ws2_32), bypassing Dreamcast ISP FlashROM,
//     Modem/PPP dialing, and NexGenIP stack in favor of native OS sockets.
//
// Phase 2b (planned):
//   - Maple Microphone -> SDL3 audio capture: implement a dream::maple::Device expansion module
//     feeding SDL3 microphone PCM samples into AFO's Dreamcast Microphone voice chat path.
#pragma once

#include <cstddef>
#include <cstdint>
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
inline constexpr std::string_view kDreamcastLiveIp = "146.185.135.179";
inline constexpr std::size_t kServerIpSlotBytes = 16;
inline constexpr std::size_t kMaxInlineHostLen = kServerIpSlotBytes - 1;

// Initializes network hook configuration and patches the hardcoded retail SegaNet IPv4 literal
// at kServerIpGuestAddr. When `server_host` is unset or "default", routes to Dreamcast Live
// (146.185.135.179). Set `server_host = offline` or `disabled` to leave retail RAM untouched.
bool apply_server_ip_patch(dream::System& sys, dreamcomp::Settings& settings);

// Closes all active HLE guest sockets cleanly (called on port start/shutdown or disconnect).
void shutdown_sockets();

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
