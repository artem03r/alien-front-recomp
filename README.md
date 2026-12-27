# Alien Front Online Recompiled

[![Get it on RecompLauncher](docs/screenshots/recomplauncher-badge.svg)](https://recomplauncher.com/)

A native Windows x64 PC port of Wow Entertainment's Dreamcast vehicular combat shooter: fight across Washington D.C. and arena maps with true 16:9 and 21:9 widescreen, high-resolution Vulkan rendering with per-pixel translucency, fixed shadow volumes, and opt-in SMAA/SSAO/HD UI upscaling, optional casual RetroAchievements, twin-stick and 360° mouselook turret aiming, and experimental online play routed to Dreamcast Live.

| | |
| --- | --- |
| ![Capitol battle in widescreen](docs/screenshots/capitol.jpg) | ![Pool combat with tanks and explosions](docs/screenshots/pool-combat.jpg) |
| ![Mech clash in city arena](docs/screenshots/mech-clash.jpg) | ![Built-in desktop launcher](docs/screenshots/launcher.jpg) |
| ![Graphics tab with opt-in SMAA, SSAO, and HD UI upscaling](docs/screenshots/graphics-enhancements.jpg) | ![Achievements tab with casual RetroAchievements sign-in](docs/screenshots/retroachievements.jpg) |

> [!IMPORTANT]
> **No copyrighted game data is included in this repository or its releases.**
> Bring your own legally owned copy of **Alien Front Online** (USA, `MK-51171` V1.000) as a `.cue` + `.bin`, `.gdi`, or `.chd` disc image to play or build from source.

## Key features

- **True `16:9` / `21:9` widescreen with aligned radar** — Expands the battlefield view horizontally while keeping the 3D radar minimap, backdrop, and unit arrows aligned inside the HUD box across `16:9` and `21:9` ultrawide displays.
- **High-resolution Vulkan rendering** — Scale internal resolution from `1x` (480p) up to `8x` (3840p) with hardware-accelerated PowerVR2 rendering, per-pixel order-independent transparency (OIT), and accurate close-camera shadow volumes.
- **Opt-in Graphics enhancements (default Off)** — Enable **SMAA 1x** anti-aliasing, depth-based **SSAO**, and clean-room **HD UI texture upscaling** live from the compact **Graphics** tab without changing stock rendering by default.
- **Crisp native pacing** — Runs at the original 60 FPS Dreamcast cadence with no forced frame blending, plus selectable **Match display** or **Exact 59.94 Hz** frame timing.
- **RetroAchievements (Casual / Softcore mode, opt-in)** — Connects directly to [RetroAchievements GameID 3494](https://retroachievements.org/game/3494) (`MK-51171` V1.000) via `elripalda/RecompAchievements` and `rcheevos`. Off by default (zero network traffic and zero frame overhead when disabled), token-only sign-in (never saves plaintext passwords to `settings.ini`), and non-blocking corner unlock toasts.
- **Twin-stick & 360° turret mouselook** — Drive and steer the chassis with `WASD` or the Left Stick while rotating the turret and camera 360° independently with Mouse X or the Right Stick (world-stabilized across vehicles). Switch back to **Classic** Dreamcast trigger aiming at any time.
- **Experimental online play (Dreamcast Live)** — Bypasses Dreamcast dial-up/ISP setup and bridges game networking directly to native Winsock2 sockets with automatic UDP `7980` NAT hole-punching, routed to **Dreamcast Live** by default or any custom `server_host` (or `offline`).
- **Built-in tactical launcher, overlay & VMU saves** — Configure graphics, sound, and controls from the desktop launcher or live inside the game (`F1` / `Esc` / `Select`), with automatic VMU save persistence.

## Quick start

### Option 1: RecompLauncher (Recommended)

Install and manage updates automatically through [RecompLauncher](https://recomplauncher.com/). The repository includes a verified [recomplauncher.json](recomplauncher.json) manifest configured to launch straight into the game (`"opens": "game"`) with `"retroachievements": true` — point it at your USA `MK-51171` disc image and press Play.

### Option 2: Standalone release

1. Download the latest Windows x64 ZIP from [GitHub Releases](https://github.com/artem03r/alien-front-recomp/releases/latest).
2. Extract the ZIP to a folder of your choice.
3. Run `alien-front-recomp.exe` to open the built-in launcher.
4. Select your **Alien Front Online (USA, `MK-51171`)** `.cue`, `.gdi`, or `.chd` disc image and launch.

Standalone settings and VMU saves are stored in:

```text
%APPDATA%/dreamcomp/alienfront/settings.ini
```

When launched through RecompLauncher, settings and saves stay inside the launcher-managed `{data}` folder.

## Controls & hotkeys

| Input | Action |
| --- | --- |
| `F1` / `Esc` / Gamepad `Select` | Open the in-game Options Menu (`General`, `Controls`, `Graphics`, `Sound`, `Achievements`) |
| `Alt+M` | Toggle mouse capture in game when **Mouse aim** is enabled |
| `Alt+Enter` | Toggle borderless fullscreen |
| `F2` / `F3` | Open the in-game HUD anchor editor (`F2` outlines, `F3` list) |

In **Controls -> Edit Profile**, you can bind custom keyboard, mouse, or controller inputs, or click the **`WASD + Mouse`** preset:

- **Drive / Steer:** `WASD` (or Left Analog Stick)
- **Turret & camera aim:** Mouse X (or Right Analog Stick)
- **Primary Fire (`A`):** Left Mouse Button / `Space`
- **Secondary Fire (`B`):** Right Mouse Button / `Left Shift`
- **Triggers (`L` / `R`):** `Z` / `C`
- **Actions (`X` / `Y`):** `E` / `Q`
- **D-Pad:** `Arrow Keys`
- **Start / Pause:** `Enter`

To revert to original Dreamcast trigger-based turret turning, set `twin_stick_turret = 0` in `settings.ini` (or pass `--set twin_stick_turret=0`).

### Experimental online play

- **Default server (Dreamcast Live):** Leaving `server_host` unset or set to `default` routes online play to **Dreamcast Live** (`146.185.135.179`).
- **Custom server / offline:** Set `server_host` in `settings.ini` to a custom IPv4 address or hostname, or set `server_host = offline` (or `disabled`) to turn off redirection and display `OFFLINE` on the `DIAL-UP` screen.
- **Router / NAT note (`UDP 7980`):** Strict / Port-Restricted NAT gateways may block inbound match packets unless inbound **UDP port `7980`** is forwarded to your PC and allowed in Windows Firewall.
- **Diagnostic trace:** Launch from PowerShell with `$env:AFO_NET_TRACE = "1"` to log link state transitions and socket traffic.

## Project status

The game is playable on Windows x64 (Vulkan 1.3) with `100%` static function coverage on `1ST_READ.BIN`, aligned `16:9` / `21:9` radar rendering, fixed shadow volumes, OIT translucency verified up to `6x` internal resolution, VMU saves, and experimental Dreamcast Live networking. Voice chat via Maple Microphone is planned for Phase 2b.

- See [docs/findings/soak-audit.md](docs/findings/soak-audit.md) for the automated soak audit, [docs/PLAN.md](docs/PLAN.md) for milestones, [docs/GAME-INTERNALS.md](docs/GAME-INTERNALS.md) for disc/memory layout notes, [docs/NETWORKING-PHASE2.md](docs/NETWORKING-PHASE2.md) for online networking architecture and voice-chat roadmap, and [docs/findings/phase-00.md](docs/findings/phase-00.md) for the initial binary survey.

When reporting an issue, please include your release version, GPU and driver version, internal resolution scale, aspect ratio, and whether you were playing offline or online.

## Build from source

Requirements on **Windows 10 / 11 (x64)**:
- Vulkan 1.3-capable GPU and driver
- Visual Studio 2022 (Desktop development with C++ + Clang/LLVM `clang-cl` component)
- Ninja (`winget install Ninja-build.Ninja`)
- Khronos Vulkan SDK (`winget install KhronosGroup.VulkanSDK`)
- Python 3.12+
- Your own **Alien Front Online (USA, `MK-51171`)** disc image

Run from the repository root in PowerShell:

```powershell
# 1. Fetch SDL3 dependencies into dreamcomp/.deps/
python dreamcomp/tools/dc.py deps

# 2. Verify your USA disc image (MK-51171) and extract local binaries (git-ignored)
python dreamcomp/tools/dc.py setup alienfront --disc "C:/path/to/Alien Front Online (USA).chd"

# 3. Configure and build alien-front-recomp.exe (clang-cl + Ninja)
python dreamcomp/tools/dc.py build alienfront

# 4. Launch the game
python dreamcomp/tools/dc.py run alienfront --window
```

This repository enforces strict clean-room hygiene via `.gitignore`, a local pre-commit hook (`dreamcomp/tools/audit.py`), and GitHub Actions CI (`.github/workflows/build-windows.yml`) so no disc images, extracted binaries, VMU dumps, or large binary assets are ever committed.

## Credits and license

Built on [dreamcomp](https://github.com/artem03r/dreamcomp) and the Dreamcast static recompilation ecosystem. Thanks to upstream contributors and testers for bug reports and gameplay feedback. RetroAchievements support powered by RetroAchievements (`retroachievements.org`) via `elripalda/RecompAchievements` and `rcheevos`.

AI-assisted coding tools were used during development. The project uses automated soak sweeps, audio analysis, unit tests, and gameplay captures to verify behavior.

Source code is licensed under the **GNU General Public License v2.0** — see [LICENSE](LICENSE). Third-party components retain their own licenses. This is an unofficial fan project and is unaffiliated with SEGA or Wow Entertainment.

## My other Dreamcast PC Recompilation projects

- **Spawn: In the Demon's Hand Recompiled** — https://github.com/artem03r/spawn-demon-recomp
- **Jet Grind Radio Recompiled** — https://github.com/artem03r/jgr-recomp
- **Sword of the Berserk: Guts' Rage Recompiled** — https://github.com/artem03r/berserk-recomp
- **Seaman Recompiled** — https://github.com/artem03r/seaman-recomp
- **Alien Front Online Recompiled** — https://github.com/artem03r/alien-front-recomp
- **Frame Gride Recompiled** — https://github.com/artem03r/frame-gride-recomp
- **dreamcomp (shared Dreamcast recompilation framework)** — https://github.com/artem03r/dreamcomp
