# Alien Front Online -- Networking & Voice Chat Architecture

**Alien Front Online** was one of the flagship online-multiplayer and voice-chat titles on the Sega Dreamcast, utilizing the Dreamcast Modem / Broadband Adapter (via Sega Katana Net/PPP/TCP-UDP / NexGenIP libraries) and the Dreamcast Microphone peripheral (via the Maple Bus).

This document defines the clean-room architecture for restoring online play and voice chat on Windows PC.

---

## Phase 1: Private Server Redirection (`server_host`) — Active

In the retail USA binary (`1ST_READ.BIN`, `MK-51171` V1.000), the SegaNet lobby/CGI server IPv4 address is stored as a hardcoded ASCII string in read-only data:

- **Original Value:** `"63.251.242.131\0"`
- **File Offset:** `0x000FB118`
- **Guest RAM Address:** `0x8C10B118`
- **Slot Size:** `16` bytes (immediately followed by `"/cgi-bin"` at `0x8C10B128`)

### Implementation (`src/net_hooks.hpp` / `src/net_hooks.cpp`)

Before the first SH-4 instruction executes, `afo::net::apply_server_ip_patch()` reads `server_host` from `dreamcomp::Settings` (`settings.ini`):

1. When `server_host` is unset or `"default"`, it defaults to **Dreamcast Live (`146.185.135.179`)**.
2. Setting `server_host = offline` (or `disabled`) leaves guest RAM unmodified and disables virtual link bring-up.
3. Literal IPv4 addresses (at most **15 ASCII characters**, `[A-Za-z0-9.-]`) are verified against the existing slot and written directly at `0x8C10B118` without overwriting `"/cgi-bin"` at `0x8C10B128`.
4. Non-IPv4 hostnames are stored and resolved lazily via `getaddrinfo` when entering Network mode, then written to `0x8C10B118` as dotted IPv4.

---

## Phase 2a: Socket-Layer & Link-Up HLE -> Winsock2 — Experimental (`v0.2.0`)

Instead of emulating low-level Dreamcast Modem SH-4 SCIF AT/PPP frames or RTL8139C G2-bus NIC registers, Path A intercepts AFO's FlashROM ISP config check, `CModemLink` virtual link state machine, and NexGenIP BSD socket API directly via 19 `[hooks]` in `game/alienfront.toml` and bridges them to native Windows **Winsock2** (`ws2_32.lib`).

### What Is Hooked (`game/alienfront.toml`)

- **FlashROM ISP Profile (`0x8C067B24`):** Populates a valid virtual ISP configuration (using the configured `server_host`) without requiring Web Browser FlashROM setup.
- **`CModemLink` Virtual Link (`0x8C010090`..`0x8C0104AC`):** Initializes the `0x38D8`-byte link object cleanly in `READY_TO_DIAL` (`state = 4`), transitions to `CONNECTED` (`state = 8`, `56000` baud) on UI confirmation (`OK`), resolves the target server sockaddr on TCP `8080`, and manages clean socket teardown on disconnect.
- **NexGenIP BSD Sockets (`0x8C0C9CE4`..`0x8C0CA40C`):** Bridges `socket`, `bind`, `connect`, `fcntl` (Hitachi SH-4 variadic ABI), `setsockopt` (including `SO_RCVTIMEO`/`SO_SNDTIMEO`), `select` (clamped non-blocking polling over 32-bit guest `fd_set`s), `recvfrom`, `sendto`, `close`, and `getsockname`, translating Winsock2 error codes into NexGenIP `ngErrno` (`0x0CC6D42C`) and marshalling BSD 4.4 `sockaddr_in` structs.

### UDP `7980` NAT Handling

- Retail AFO receives match datagrams on a UDP socket bound to port `7980` while sending from a separate ephemeral UDP socket bound to port `0`.
- `net_bind` binds UDP `7980` to `INADDR_ANY` (`0.0.0.0:7980`) for multi-NIC/VPN compatibility and registers it as the unified egress socket so `net_sendto` transmits ephemeral outbound UDP packets from local port `7980` (automatic NAT hole-punching on Full-Cone NATs).
- On strict / Port-Restricted NAT gateways (such as Xfinity gateways) where the server replies from a different source port than the match destination port, players still need to forward **inbound UDP port `7980`** to their PC's LAN IP — identical to Flycast and DreamPi requirements.
- Launch with `AFO_NET_TRACE=1` to inspect link transitions and live TCP/UDP socket calls.

---

## Phase 2b: Maple Microphone -> SDL3 PC Microphone Capture — Planned

- **Approach:** Implement a `dream::maple::Device` expansion module in `dreamcomp` / `src/net_hooks.cpp` representing the Dreamcast Microphone (peripheral mask `0x00000010` / IP.BIN `0x2799E10`).
- **Host Capture:** Use **SDL3 Audio Recording** (`SDL_OpenAudioDeviceStream` on `SDL_AUDIO_DEVICE_DEFAULT_RECORDING`) to capture live PC microphone input (PCM resampled to the Dreamcast Microphone's expected sample rate) with push-to-talk / voice-activity gating.
- **Audio Playback:** Incoming remote voice packets decoded by the game flow naturally through `dreamcomp`'s AICA audio mixer to the host speakers.
