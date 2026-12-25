# Alien Front Online: Recompiled

A clean-room static recompilation of **Alien Front Online** (Sega / Wow Entertainment, USA `MK-51171` V1.000) for Windows x64, built on [dreamcomp](dreamcomp/README.md).

> [!IMPORTANT]
> **No copyrighted game data is included in this repository.**
> You must supply your own legally owned **Alien Front Online (USA)** disc image (`.cue`, `.gdi`, or `.chd`) to configure, build, and play.

---

## Features & Architecture

- **Static SH-4 Recompilation:** Translates `1ST_READ.BIN` to native x86-64 C++ via `dreamcomp` and compiles with `clang-cl` + Ninja.
- **Vulkan 1.3 Renderer:** Hardware-accelerated PowerVR2 (PVR) rendering with 1x–8x internal resolution scaling, expanded widescreen support, and HUD layout anchoring.
- **RmlUi Launcher & In-Game Overlay:** Custom tactical sci-fi launcher (`--launcher`) and live in-game Options Menu (`F1` / `Escape` / gamepad `Select`), plus HUD anchor editor (`F2` outlines / `F3` list).
- **Keyboard, Mouse & Twin-Stick Turret Support:** Full SDL3 gamepad support (with twin-stick Right Stick turret aim) plus rebindable Keyboard & Mouse controls, a one-click **`WASD + Mouse`** preset, and independent 360° world-stabilized turret mouselook (`Alt+M` mouse capture toggle).
- **Experimental Online Play (Dreamcast Live via Winsock2 HLE):** Routes the hardcoded SegaNet lobby IP (`63.251.242.131` at guest RAM `0x8C10B118`) to **Dreamcast Live** (`146.185.135.179`) by default (configurable via `server_host` in `settings.ini`), bypasses Dreamcast FlashROM ISP and dial-up/PPP initialization, and bridges NexGenIP BSD sockets to native Winsock2 (`ws2_32`) with automatic UDP `7980` NAT hole-punching. See [docs/NETWORKING-PHASE2.md](docs/NETWORKING-PHASE2.md).
- **Phase 2b Voice Chat Roadmap:** Planned Maple Microphone-to-SDL3 audio capture integration (see [docs/NETWORKING-PHASE2.md](docs/NETWORKING-PHASE2.md)).

---

## Requirements (Windows x64)

- **OS:** Windows 10 or Windows 11 (x64)
- **GPU:** Vulkan 1.3-capable graphics driver
- **Build Tools (for building from source):**
  - Visual Studio 2022 (Desktop development with C++ + Clang/LLVM `clang-cl` component)
  - Ninja (`winget install Ninja-build.Ninja`)
  - Khronos Vulkan SDK (`winget install KhronosGroup.VulkanSDK`)
  - Python 3.12+
  - Your own **Alien Front Online (USA, MK-51171)** disc image (`.cue` + `.bin`, `.gdi`, or `.chd`)

---

## Quick Start (Building from Source)

Run all commands from the repository root in a PowerShell terminal:

```powershell
# 1. Fetch SDL3 dependencies into dreamcomp/.deps/
python dreamcomp/tools/dc.py deps

# 2. Verify your USA disc image (MK-51171) and extract 1ST_READ.BIN locally (git-ignored)
python dreamcomp/tools/dc.py setup alienfront --disc "C:/path/to/Alien Front Online (USA).chd"

# 3. Configure and build alien-front-recomp.exe (clang-cl + Ninja)
python dreamcomp/tools/dc.py build alienfront

# 4. Launch the game
python dreamcomp/tools/dc.py run alienfront --window
```

You can also double-click `build/game/alien-front-recomp.exe` directly to open the built-in RmlUi launcher, or launch it via **RecompLauncher** using `recomplauncher.json`.

---

## Configuration & Settings

When launched standalone, settings and VMU saves are stored at:

```text
%APPDATA%/dreamcomp/alienfront/settings.ini
```

When launched through **RecompLauncher**, settings and VMU saves are stored in the launcher-managed `{data}` directory (`--settings {data}/settings.ini`).

### Experimental Online Play (`server_host` & Dreamcast Live)

Online Play is included as an **experimental** feature in `v0.2.0` via built-in FlashROM ISP bypass, virtual Dial-Up handoff, native Winsock2 BSD socket HLE (`ws2_32`), and automatic UDP `7980` NAT hole-punching:

- **Default Server (Dreamcast Live):** Leaving `server_host` unset or set to `default` routes the SegaNet lobby/ranking host (`0x8C10B118`) to **Dreamcast Live (`146.185.135.179`)**.
- **Custom Server / Lazy DNS:** Set `server_host` in `settings.ini` to any community IPv4 address or hostname (up to 15 ASCII chars for inline IPv4, or hostnames resolved lazily via `getaddrinfo` when entering Network mode):
  ```ini
  server_host = 127.0.0.1
  ```
- **Disable Online Redirection:** Set `server_host = offline` (or `disabled`) in `settings.ini` to leave the retail IP untouched and disable the virtual link.
- **Router / NAT Note (`UDP 7980`):** Just like Flycast and DreamPi for Alien Front Online, strict / Port-Restricted NAT gateways (such as Xfinity gateways) may block Dreamcast Live's inbound match datagrams unless **inbound UDP port `7980`** is forwarded on your router to your PC's LAN IP (and allowed in Windows Firewall). Full-Cone NAT and VPN/mesh networks work automatically via the unified UDP `7980` socket hole-punch.
- **Diagnostic Trace:** Launch from PowerShell with `$env:AFO_NET_TRACE = "1"` to log link state transitions and TCP/UDP socket traffic.

### Controls & Hotkeys

| Input | Action |
|---|---|
| `F1` / `Esc` / Gamepad `Select` | Toggle the in-game Options Menu (`General`, `Controls`, `Graphics`, `Sound`) |
| `F2` / `F3` | Open the in-game HUD anchor editor (`F2` visual outlines, `F3` per-piece list) |
| `Alt+M` | Toggle relative mouse capture in game when **Mouse aim** is enabled |
| `Alt+Enter` | Toggle borderless fullscreen |

In **Controls -> Edit Profile -> Keyboard & Mouse**, you can bind individual keyboard keys or mouse buttons (`LMB`, `RMB`, `MMB`, `MOUSE 4`, `MOUSE 5`), enable **Mouse aim** with sensitivity (`25%`–`100%`), or click **`WASD + Mouse`** for a one-click preset:

- **Default Frame Rate (`60 FPS`):** Defaults to native 60 FPS pacing (`fps = 60`), with 120 FPS / Auto interpolation selectable in Settings.
- **Twin-Stick / Independent Turret Mouselook (on by default):** `WASD` or the controller Left Stick drives and steers the vehicle chassis (including neutral-steering in place), while **Mouse X** (when **Mouse aim** is On; `Alt+M` toggles capture) or the controller **Right Stick** rotates the turret and camera 360° independently with world stabilization across all vehicles.
- **Weapons & Utility (`WASD + Mouse` preset):** `LMB` / `Space` (Primary Fire / A), `RMB` / `Left Shift` (Secondary Fire / B), `Z` / `C` (L / R Triggers), `E` / `Q` (X / Y), Arrow Keys (D-Pad), `Enter` (Start).
- **Classic Dreamcast Aim Mode:** Set `twin_stick_turret = 0` in `settings.ini` (or pass `--set twin_stick_turret=0`) to disable the twin-stick turret hook and revert to classic Dreamcast trigger-based turret rotation.

### Release Notes (`v0.2.2`)

- **Fixed `16:9` / `21:9` minimap alignment (`TA_USER_CLIP`):** Added opt-in `PortInfo::HudRule::clip_rects` in `dreamcomp` to remap sub-screen scissor rectangles around the 4:3 centre alongside anamorphic projection. Enabled `polygons = true`, `packed_polygons_only = true`, `allow_edges = false`, and `clip_rects = true` so the 3D radar map, backdrop, and unit arrows sit pixel-flush inside the green wireframe box across `16:9` and `21:9` (`3440:1440`) without double-squeezing `CHOOSE VEHICLE` 3D bevel frames.
- **Upgraded `dreamcomp` (`fe9fbea`+):** Includes `128M` OIT node pool (clamped to `maxStorageBufferRange / 16`), `64` fragments/px, `ALWAYS`-depth OIT fix (verified clean at `6x` `5120x2880`), `Live::retarget()` resize-crash fix, and `--settings`-adjacent `vmu_a1.bin`.
- **100% static function coverage (`1ST_READ.BIN`):** Added all `6` missing callbacks/leaf functions (`0x0C03EB28`, `0x0C03F308`, `0x0C040DF0`, `0x0C041754`, `0x0C0A69F2`, `0x0C0BF23C`) to `game/alienfront.toml` `[functions].extra`; `0` untranslated indirect calls across all soak scenarios.
- **Offline `DIAL-UP` label:** Shows `OFFLINE` on the `DIAL-UP` screen when `server_host=offline`/`disabled` instead of displaying the default Dreamcast Live IP.

### Release Notes (`v0.2.1`)

- **Fixed close-camera shadow volume flickering / half-screen darkening:** Switched closed opaque modifier volumes (`ModVol::Xor`) in the Vulkan renderer from Z-pass (`VK_COMPARE_OP_GREATER`) to Z-fail (`VK_COMPARE_OP_LESS_OR_EQUAL`, matching PowerVR2 ISP behavior), cleared multi-header `Inclusion`/`Exclusion` stencil bits cull-free (`VK_CULL_MODE_NONE`), and clamped/discarded negative `1/w` depth writes in `modvol.frag`. Set `DREAM_MODVOL_ZPASS=1` only for A/B debugging.

---

## Clean-Room Policy & Verification

This repository enforces strict clean-room hygiene:
- `.gitignore` blocks all disc images (`*.cue`, `*.gdi`, `*.chd`, `*.iso`, `*.bin`), extracted binaries (`game/extracted/`), local builds (`build/`), and VMU dumps (`*.vmu`, `*.vms`, `*.vmi`).
- A Git `pre-commit` hook runs `dreamcomp/tools/audit.py` to reject any staged copyrighted assets or disc signatures.
- GitHub Actions CI (`.github/workflows/build-windows.yml`) runs clean-room asset/doc audits, `recomplauncher.json` schema validation, and `dreamcomp` engine unit tests without any copyrighted game files.

---

## Documentation

- [docs/PLAN.md](docs/PLAN.md) — Porting phases, constraints, and verified checkpoints
- [docs/GAME-INTERNALS.md](docs/GAME-INTERNALS.md) — Measured disc identity, memory layout, and binary facts
- [docs/NETWORKING-PHASE2.md](docs/NETWORKING-PHASE2.md) — Phase 1 IP redirection & Phase 2 Modem/BBA + Maple Microphone architecture

---

## License

Licensed under the **GNU General Public License v2.0** — see [LICENSE](LICENSE).
