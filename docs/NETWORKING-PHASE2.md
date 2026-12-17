# Alien Front Online -- Networking & Voice Chat Architecture

**Alien Front Online** was one of the flagship online-multiplayer and voice-chat titles on the Sega Dreamcast, utilizing the Dreamcast Modem / Broadband Adapter (via Sega Katana Net/PPP/TCP-UDP libraries) and the Dreamcast Microphone peripheral (via the Maple Bus).

This document defines the two-phase clean-room architecture for restoring online play and voice chat on Windows PC.

---

## Phase 1: Private Server IP Redirection (`server_host`) — Active

In the retail USA binary (`1ST_READ.BIN`, `MK-51171` V1.000), the SegaNet lobby/CGI server IPv4 address is stored as a hardcoded ASCII string in read-only data:

- **Original Value:** `"63.251.242.131\0"`
- **File Offset:** `0x000FB118`
- **Guest RAM Address:** `0x8C10B118`
- **Slot Size:** `16` bytes (immediately followed by `"/cgi-bin"` at `0x8C10B128`)

### Implementation (`src/net_hooks.hpp` / `src/net_hooks.cpp`)

Before the first SH-4 instruction executes, `afo::net::apply_server_ip_patch()` reads `server_host` from `dreamcomp::Settings` (`settings.ini`):

1. If `server_host` is empty or `"default"`, guest RAM is left unmodified.
2. It verifies that guest RAM at `0x8C10B118` contains the expected `"63.251.242.131\0"` signature.
3. It validates that the replacement string is at most **15 ASCII characters** (`kMaxInlineHostLen`) and contains only valid hostname/IPv4 characters (`[A-Za-z0-9.-]`), preventing any overflow into `"/cgi-bin"` at `0x8C10B128`.
4. It writes the NUL-terminated replacement string directly into guest RAM at `0x8C10B118`.

---

## Phase 2: Katana Modem / BBA HLE & Maple Microphone — Planned

Phase 1 redirects the destination server address, but the Dreamcast binary still attempts to initialize the Dreamcast Modem (dial-up AT commands / PPP) or Broadband Adapter (Hitachi SH-4 G2 bus / RTL8139C) and read PCM voice frames from a Maple Bus Microphone peripheral.

Phase 2 replaces those hardware dependencies with clean-room High-Level Emulation (HLE) bridges:

### 1. Katana Modem / BBA -> Native Winsock2 Socket Bridge

- **Approach:** Intercept Katana network/modem/PPP/socket functions via `[hooks]` in `game/alienfront.toml` once the exact SH-4 symbol addresses are mapped via `--suggest-config` and static analysis.
- **Modem / PPP HLE (`NetLinkMode::ModemHle`):**
  - Emulate instant dial-up / PPP handshake success without requiring a physical Dreamcast Modem or DreamPi bridge.
  - Translate Katana TCP/UDP/DNS/HTTP socket calls directly to host **Winsock2** (`ws2_32.lib`) non-blocking sockets.
  - Route lobby/CGI requests to `server_host` (or a local/community SegaNet revival server).
- **BBA HLE (`NetLinkMode::BbaHle`):**
  - Optional G2-bus / network stack bridge for broadband-capable code paths.

### 2. Maple Microphone -> SDL3 PC Microphone Capture

- **Approach:** Implement a `dream::maple::Device` expansion module in `dreamcomp` / `src/net_hooks.cpp` representing the Dreamcast Microphone (peripheral function code for audio input).
- **Host Capture:** Use **SDL3 Audio Recording** (`SDL_OpenAudioDeviceStream` on `SDL_AUDIO_DEVICE_DEFAULT_RECORDING`) to capture live PC microphone input (e.g., 16-bit or 8-bit PCM resampled to the Dreamcast Microphone's expected sample rate, typically 11.025 kHz / 8 kHz mono).
- **Push-to-Talk & Gate:** Map a configurable key/controller button or voice-activity threshold so players can transmit voice packets cleanly in online matches without feedback.
- **Audio Playback:** Incoming remote voice packets decoded by the game flow naturally through `dreamcomp`'s AICA audio mixer to the host speakers.
