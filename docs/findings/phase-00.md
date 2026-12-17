# Phase 0: Disc Survey & Binary Inspection (`Alien Front Online`, USA)

Clean-room survey conducted against the owner's disc image using `dreamcomp`'s `dcdisc` tooling. No disc bytes or copyrighted assets are stored in this repository.

## Disc Metadata (`dcdisc info`)

| Field | Value |
|---|---|
| Title | `ALIENFRONT ONLINE` |
| Product Number | `MK-51171` |
| Version / Date | `V1.000` (`20010625`) |
| Company | `SEGA ENTERPRISES` |
| Region | `USA` |
| Boot Executable | `1ST_READ.BIN` (`2,307,169` bytes) |
| `1ST_READ.BIN` SHA-1 | `a2128c21731d7719a0b095aa6a2be48eacd30ea5` |
| Windows CE | `no` (Katana SDK) |
| Peripherals (`IP.BIN`) | `0x2799E10` (VGA box, Puru Puru pack, Microphone, Memory card / VMU, Standard Controller) |
| Disc Tracks | 5 tracks (1: data LBA 0, 2: audio LBA 600, 3: data LBA 45000, 4: audio LBA 473153, 5: audio/data LBA 479178; `AICADRV.BIN`, `B_*.BIN`, `POL_*.BIN`, `TEX_*.BIN`, `SPRITE_*.BIN`, `COL_*.BIN`, `*.ADX`) |

## Memory Map & Executable Layout

- **Katana Load / Link Layout**: `load_address = 0x8C010000`, `link_address = 0x0C010000`, `entry = 0x8C010000`.
- **Single SH-4 Binary**: `1ST_READ.BIN` is the sole SH-4 executable on the disc (no secondary Dream Passport browser binary such as `2_DP.BIN` is present; `AICADRV.BIN` is the AICA ARM7 sound driver).
- **VGA Support**: Enabled in `IP.BIN` peripheral flags (`0x2799E10` includes `VGA box`).

## SDK & Middleware Banners (`1ST_READ.BIN`)

Observed version banners in `1ST_READ.BIN`:

- **Shinobi**: `Shinobi Library for Dreamcast Version 1.79` (file offset `0x22c561`)
- **Kamui 2**: `kamui2 Ver 16,3,2,0 Build:Jul 23 1999 11:06:54` (file offset `0x22da23`)
- **CRI ADXF**: `ADXF Ver.5.77 Build:Jun 20 2000 09:59:33` (file offset `0x22dd31`)
- **CRI ADXT**: `ADXT Ver.5.93 Build:Jul 13 2000 21:27:04` (file offset `0x22cd29`)
- **Networking**: Modem / PPP / TCP / HTTP client symbols present in `1ST_READ.BIN`.

## Verified Patch & Enhancement Addresses

1. **Retail Server IPv4 Address (`server_host` Phase 1 patch)**:
   - File offset in `1ST_READ.BIN`: `0x000FB118`
   - Guest RAM address (`0x8C010000 + 0x000FB118`): `0x8C10B118`
   - Observed retail string: `"63.251.242.131"` (14 chars + NUL, occupying a 16-byte slot `0x8C10B118..0x8C10B127` before `"/cgi-bin"` at `0x8C10B128`).
   - Phase 1 implementation (`afo::net::apply_server_ip_patch` in `src/net_hooks.cpp`): verifies guest RAM at `0x8C10B118` matches `"63.251.242.131\0"`, enforces `<= 15` ASCII host characters, and zero-pads the 16-byte slot.

2. **Widescreen Horizontal Scale (Flycast cheat reference)**:
   - Guest RAM address: `0x8CCA20B8` (RAM offset `0x00CA20B8`).
   - Expected 4:3 baseline float: `320.0f` (`0x43A00000`); 16:9 value: `240.0f` (`0x43700000`).
   - Guarded in `src/alienfront.cpp` so writes only occur when the runtime value matches `320.0f`, `240.0f`, or the port's own last written aspect value, preventing blind writes during boot or menus.

3. **Maple Peripherals**:
   - Standard controller + VMU + Puru Puru vibration pack on Port A (`PortInfo::players = 1` for the local console).
   - Dreamcast Microphone peripheral bit is declared in `IP.BIN` (`0x2799E10`) for online voice chat; Phase 2 interface documented in `src/net_hooks.hpp`.
