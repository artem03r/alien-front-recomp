# Alien Front Online -- Game Internals

Facts about **Alien Front Online** (USA, `MK-51171`, V1.000), measured from the owner's disc and recorded for clean-room configuration.

## Disc & Executable Identity

| Property | Value | How Measured |
|---|---|---|
| Title | Alien Front Online | `IP.BIN` header |
| Region | USA | `IP.BIN` header |
| Product Code | `MK-51171` | `IP.BIN` header |
| Disc Version | `V1.000` | `IP.BIN` header |
| Boot Executable | `1ST_READ.BIN` | `dreamcomp/tools/dc.py setup` |
| `1ST_READ.BIN` Size | `2,307,169` bytes | File length of extracted `1ST_READ.BIN` |
| `1ST_READ.BIN` SHA-1 | `a2128c21731d7719a0b095aa6a2be48eacd30ea5` | `dreamcomp/tools/dc.py setup` |

## Memory Map & Entry Point

| Property | Address | Notes |
|---|---|---|
| Load Address | `0x8C010000` | P1-cached SH-4 system RAM base for `1ST_READ.BIN` |
| Link Address | `0x0C010000` | Virtual/physical link base |
| Entry Point | `0x8C010000` | Initial SH-4 program counter |

## Network String & SegaNet Server Slot

| Symbol / Data | File Offset (`1ST_READ.BIN`) | Guest RAM Address | Length / Notes |
|---|---|---|---|
| Hardcoded SegaNet IPv4 (`"63.251.242.131\0"`) | `0x000FB118` | `0x8C10B118` | 16-byte inline slot (max 15 ASCII chars + NUL) |
| Adjacent CGI Path (`"/cgi-bin"`) | `0x000FB128` | `0x8C10B128` | Immediately follows the IP slot; must not be overwritten |

See [docs/NETWORKING-PHASE2.md](docs/NETWORKING-PHASE2.md) for how `src/net_hooks.cpp` patches `0x8C10B118` at startup and how Phase 2 will bridge Katana networking and Maple Microphone input.
