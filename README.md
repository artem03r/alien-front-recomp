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
- **Phase 1 Private Server Redirection:** Supports `server_host` in `settings.ini` to redirect the hardcoded SegaNet lobby IP (`63.251.242.131` at guest RAM `0x8C10B118`) to a community private server IPv4 address (up to 15 characters).
- **Phase 2 Online & Voice Roadmap:** Planned Katana Modem/BBA HLE-to-Winsock2 bridge and Maple Microphone-to-SDL3 audio capture (see [docs/NETWORKING-PHASE2.md](docs/NETWORKING-PHASE2.md)).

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

### Phase 1 Private Server Redirection (`server_host`)

To point the game away from the retired SegaNet server (`63.251.242.131`) toward a community private server, add or edit `server_host` in `settings.ini`:

```ini
server_host = 127.0.0.1
```

Set `server_host = default` (or omit the key) to leave the original IP untouched. Because the inline guest RAM slot at `0x8C10B118` is 16 bytes wide (immediately followed by `/cgi-bin` at `0x8C10B128`), `server_host` must be a valid IPv4/hostname string of at most 15 ASCII characters.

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
