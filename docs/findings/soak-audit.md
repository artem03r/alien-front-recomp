# Automated QA, Static Coverage & Audio/Visual Soak Audit (`dreamcomp@fe9fbea`)

Clean-room audit of `Alien Front Online` (USA, `MK-51171` V1.000) after fast-forwarding `dreamcomp/` from `d3f5723` to `fe9fbea` (includes `b68b617`: `128M` OIT node pool clamped to `maxStorageBufferRange / 16`, `64` fragments/px, `ALWAYS`-depth OIT fix, `Live::retarget()` resize fix, `--settings`-adjacent `vmu_a1.bin`, `--wav`, and `lt`/`rt` press tokens). No `game/alienfront.toml` edits, version bumps, packaging, commits, or pushes were performed.

- **Build Verification:** Incremental `cmake --build build --parallel` exited `0` (`[29/30]`, `alien-front-recomp.exe` linked cleanly against `dreamcomp@fe9fbea`). `DREAM_BUILD_TESTS` is off in this game build tree (`tests OFF`).

---

## 1. Static Function-Table Sweep (`1ST_READ.BIN`)

Scanned every 4-byte aligned Dreamcast RAM pointer (`0x0Cxxxxxx` / `0x8Cxxxxxx` / `0xACxxxxxx`) in `1ST_READ.BIN` (`2,307,169` bytes, `0x0C010000..0x0C243461`; no external SH-4 overlays configured in `game/alienfront.toml`) against all `10,351` translated functions in `build/game/gen/alienfront.functions.json` plus the `4` VBR relocation JSON files (`alienfront_reloc_8c000000..8c000600.functions.json`, `6` functions total), filtering for even addresses with real SH-4 prologues (`sts.l pr,@-r15`, `mov.l r8..r14,@-r15`, `fmov fr12..fr15,@-r15`).

**Result: `5` genuine missing standalone SH-4 functions with prologues + `1` non-prologue leaf function observed at runtime (`1` interior prologue false positive excluded).**

| Category | Address | Evidence / Reference | Notes |
|---|---|---|---|
| **Missing standalone (vtable)** | `0x0C03EB28` | `mov.l r14..r8,@-r15; sts.l pr,@-r15`; refs `0x0C1E5AC4`, `0x0C1E5C5C`, `0x0C1E5E84` | 14-byte prologue missing before `0x0C03EB36..0x0C03EE7E` |
| **Missing standalone (vtable)** | `0x0C03F308` | `mov.l r14..r8,@-r15; fmov fr15,@-r15; sts.l pr,@-r15`; refs `0x0C1E5AD4`, `0x0C1E5C6C`, `0x0C1E5E94` | 16-byte prologue missing before `0x0C03F318..0x0C03F636`; **hit `600x` at runtime in `attract_extended`** |
| **Missing standalone (vtable)** | `0x0C040DF0` | `mov.l r14..r8,@-r15; fmov fr15..fr14,@-r15; sts.l pr,@-r15`; refs `0x0C1E571C`, `0x0C1E5CD4`, `0x0C1E5F8C` | 8-byte prologue missing before `0x0C040DF8..0x0C041334` |
| **Missing standalone (vtable)** | `0x0C041754` | `mov.l r14..r8,@-r15; fmov fr15,@-r15; sts.l pr,@-r15`; refs `0x0C1E5724`, `0x0C1E5CDC`, `0x0C1E5F94` | Entire function missing between `0x0C041732` and `0x0C0420D2` |
| **Missing standalone (`mova` prologue)** | `0x0C0A69F2` | `mov.l r14,@-r15; mova @(disp,pc),r0; mov.l r13,@-r15...`; refs `0x0C0A6854`, `0x0C0A69B8` | Missing between `0x0C0A699A` and `0x0C0A6B70` (earlier online play sessions hit `0x0C0A69F2` + interior targets `0x0C0A6AFA`/`0x0C0A6B14`) |
| **Missing leaf (runtime-observed)** | `0x0C0BF23C` | `mova @(disp,pc),r0; fmov ...` (no stack-push prologue) | **Hit `1x` in `attract_extended`** (and `262x` in earlier online sessions) |
| **Interior site (excluded)** | `0x0C0604D2` | `fmov fr14,@-r15` inside `[0x0C0604C8..0x0C060682)` | Mid-prologue interior of `fn_0c0604c8`; ref `0x0C1D5A44` sits inside a literal/data pool |

- **Candidate relocation `0x8C000078` (`--suggest-config`):** `0x0C16B4C4` (`0x38` bytes) is `0000000000000000` followed by `0xFF` fill bytes — **not** executable code; do not add to `[[relocations]]`.

---

## 2. Automated Soak Sweep & WAV Audio Analysis (`tools/soak_sweep.py`)

All 8 scenarios ran `--window --no-launcher --no-audio --unthrottled --vmu <temp>/vmu.bin --settings <temp>/settings.ini --wav <temp>/audio.wav --suggest-config`. Every scenario exited `0` with `0` crashes, `0` traps, `0/0` refused ch2/G2 DMAs, `0` failed textures, `131,072` B VMU writes (`w=40`), `0` stuck non-silent PCM blocks, and `0.000%` hard clipping.

| Scenario | Exit | RT | Traps | Unmapped | ch2/G2 Refused | Tex Fail | VMU | Key-ons | Audio (drop/clk/stuck/clip% / RMS, pk) | Untranslated Targets |
|---|---:|---:|---:|---:|---:|---:|---|---:|---|---|
| `attract_extended` | 0 | 1.0x | 0 | 6 | 0/0 | 0 | 131072B (w=40) | 26 | 1/4/0/0.000% (-20.0dB, pk 0.0dB) | `0x0c03f308`x600, `0x0c0bf23c`x1 |
| `arcade_16x9` | 0 | 1.0x | 0 | 6 | 0/0 | 0 | 131072B (w=40) | 58 | 3/7/0/0.000% (-20.7dB, pk -1.1dB) | none |
| `arcade_21x9_center` (`3440:1440`) | 0 | 1.0x | 0 | 6 | 0/0 | 0 | 131072B (w=40) | 58 | 3/7/0/0.000% (-20.7dB, pk -1.4dB) | none |
| `arcade_21x9_edges` (`3440:1440`) | 0 | 1.0x | 0 | 6 | 0/0 | 0 | 131072B (w=40) | 58 | 3/7/0/0.000% (-20.7dB, pk -1.4dB) | none |
| `arcade_orbit_sweep` *(re-run, scoped regex)* | 0 | 1.0x | 0 | 6 | 0/0 | 0 | 131072B (w=40) | 37 | 3/7/0/0.000% (-21.7dB, pk -3.7dB) | none |
| `scale6_oit` (`5120x2880`) | 0 | 0.7x | 0 | 6 | 0/0 | 0 | 131072B (w=40) | 46 | 3/5/0/0.000% (-21.0dB, pk -2.2dB) | none |
| `menu_pause_vmu` | 0 | 1.0x | 0 | 6 | 0/0 | 0 | 131072B (w=40) | 37 | 3/7/0/0.000% (-22.7dB, pk -3.7dB) | none |
| `net_offline_failout` (`server_host=offline`) | 0 | 1.0x | 0 | 6 | 0/0 | 0 | 131072B (w=40) | 27 | 2/5/0/0.000% (-22.7dB, pk -4.3dB) | none |

### Key Findings from Logs & WAV Timestamps
- **Unmapped reads (`6` per run):** Identical benign 1-time boot G2 Modem/BBA hardware probes (`0xA0600000 r1 x1`, `0xA0600004 r1 x1`, `0xA1000400 r4 x1`, `0xA1000800 r4 x1`, `0xA1001400 r4 x1`, `0xA1001800 r4 x1`). Zero gameplay unmapped reads.
- **`suggest.toml`:** Only `attract_extended` emitted `[functions].extra` (`0x0C03F308`, `0x0C0BF23C`). All `7` other scenarios emitted `0` untranslated call targets.
- **Audio dropouts & clicks are deterministic boot/menu/load transitions, not combat glitches:**
  - `9.79s` & `13.65s` clicks (L/R stereo pair across **all 8** scenarios, including `attract_extended`): intro/VMU boot audio transients.
  - `27.75–27.77s (185 ms)` dropout across all 8 scenarios: VMU confirm → Title transition.
  - `33.50s (28 ms)` dropout & `36.84–36.88s` clicks: `GAME SELECT` / mode load transition.
  - `50.13s (101 ms)` dropout (all Arcade runs): stage load completion gap prior to combat start.
  - `0` stuck BGM blocks and `0.000%` clip across all 8 runs.
- **VMU persistence:** Every run cleanly formatted/wrote a `131,072` B VMU image (`40` block writes).
- **Script note:** Initial `parse_log()` regex accidentally swept the `6` unmapped G2 probe reads into the `untrans` column; fixed in `tools/soak_sweep.py` to scan strictly between `untranslated call targets:` and `unmapped memory accesses:`.

---

## 3. Targeted Regression & Visual Inspection

### Aim / Camera Hook Audit (`src/alienfront.cpp`)
- **`player_vehicle_input@entry` (`0x8C02A37A`):** Called solely from `fn_0c029918` (which itself is called solely from `fn_0c0269d0`, the local human player update). Gated on `!(flags1575 & 0x80)`, `lock_timer <= 0`, `auto_drive == 0`, and `game_mgr_input_lock == 0`. Calls `hc.consume_aim()` strictly **once per frame** — no multi-consume across chained callers or AI vehicles.
- **`vehicle_physics_tick` (`0x8C026EF4`) & `vehicle_integrate@exit` (`0x8C02AF56`):** Do **not** touch or prematurely restore global `NJS_CAMERA` before stage cullers run. They only guard `veh+1575` bit `0x80`, apply `pending_yaw_delta` directly to `veh+1444` (`kVehTurretWorldYawOff`), and zero `veh+1520` (`kVehTurretYawVelOff`) during integration.

### Visual Inspection Findings
- **Widescreen Minimap / `TA_USER_CLIP` Scissor Mismatch (High — `16:9` & `21:9`):**
  - The green minimap **border** is a 2D HUD sprite centered by `hud_layout=center`, while the **3D top-down radar map and solid green backdrop** remain clipped by the raw `640×480` left-edge `TA_USER_CLIP` scissor rectangle.
  - At `16:9`, the map spills left outside the frame and slices cleanly down the middle of the green box.
  - At `21:9` (`3440:1440`), the solid green rectangle detaches completely to the left of the empty wireframe border box.
- **Menu & Pause HUD Polygon/Sprite Aspect Mismatch (Medium — `16:9` & `21:9`):**
  - `PortInfo::hud.polygons` is currently `false`, leaving flat polygon boxes/backdrops horizontally stretched while 2D sprites center:
    - `VMU SELECT`: doubled/offset `A A` and `SLOT 1 1` overlays.
    - `GAME SELECT` & `OPTIONS`: menu labels (`OPTIMIZE SETTINGS`, `SOUND SETTINGS`, `CONTROL SETTINGS`) overflow past their centered hexagon outlines.
    - `PAUSE` overlay: teal box backdrop extends past the centered white vertical border lines.
- **`21:9` (`3440:1440`) `hud_layout=edges` vs `center`:**
  - `edges` shifts bottom `TEAM` / `ENEMY` panels and off-screen red enemy indicator arrows outward to the edges, while the top bar (`TIME LEFT`, health, minimap frame) remains centered (and the detached minimap clip rectangle remains identical in both modes).
- **`6x` (`5120x2880`) OIT Stress Check (`scale6_oit`):**
  - Clean across explosions, skybox, Capitol dome, trees, and translucent HUD — **zero** warp-tile or checkerboard dropouts, crisp shadows, `0.7x` RT on GTX 1060.
- **Rotation / Stage Culler Check:**
  - In `arcade_orbit_sweep`, holding `rt` continuously in classic mode (`twin_stick_turret=0`) did not rotate the tank heading (camera remained fixed at `TIME LEFT 140 → 136`); a future sweep should drive rotation with analog stick / D-pad or a test-yaw hook.
  - Alternate headings captured naturally in `scale6_oit/screenshot-003.png` (~45° left facing the Capitol dome) and `attract_extended/screenshot-004.png` (city street demo) rendered cleanly with intact buildings, skyboxes, trees, and shadows.
- **Offline SegaNet Fail-Out (`net_offline_failout`, `server_host=offline`):**
  - Exited `0` and cleanly returned to `GAME SELECT` without hanging (`Looking for communication device...` → `GAME SELECT`).
  - Minor cosmetic note: `DIAL-UP` still displays `146.185.135.179` under `LONG DISTANCE` even when `server_host=offline`.

---

## 4. Recommended Next Steps (Separated by Scope)

| Issue | Severity | Fix Scope | Requires `gen/*.cpp` Rebuild? |
|---|---|---|---|
| **Widescreen minimap / `TA_USER_CLIP` scissor mismatch (`16:9` & `21:9`)** | **High** (player-visible in combat) | Engine/port HUD fix: scale/shift minimap `TA_USER_CLIP` & radar backdrop with the centered HUD transform (or anchor minimap + frame together via `dreamcomp` / `game/hud_overrides.ini` / `src/alienfront.cpp`) | **No** (relink only) |
| **Menu & Pause HUD doubled/overflowing labels (`VMU SELECT`, `GAME SELECT`, `OPTIONS`, `PAUSE`)** | **Medium** | Tune `PortInfo::hud` (`polygons = true` / `polygon_min_z` / `packed_polygons_only` / `allow_edges`) in `src/alienfront.cpp` + promote rules to `game/hud_overrides.ini` | **No** (relink only) |
| **Ship `dreamcomp@fe9fbea` (`128M` OIT pool, `64` frags/px, `ALWAYS`-depth fix, `Live::retarget()` resize fix)** | **Medium** | Commit updated `dreamcomp` submodule pointer (already fast-forwarded & verified at `6x` OIT) | **No** (relink only) |
| **Cosmetic: `DIAL-UP` shows `146.185.135.179` when `server_host=offline`** | Low | Mask/clear display string in `src/net_hooks.cpp` when offline | **No** (relink only) |
| **`6` missing functions** (`0x0C03EB28`, `0x0C03F308`, `0x0C040DF0`, `0x0C041754`, `0x0C0A69F2`, `0x0C0BF23C`) | Low–Medium (`0x0C03F308` hit `600x` in attract) | Batch all `6` into `game/alienfront.toml` `[functions].extra` (do **not** add bogus `0x8C000078` data relocation) | **Yes** |
| **Orbit sweep test input** | Low (QA harness only) | Switch `arcade_orbit_sweep` from `rt` to analog/D-pad turn or add an optional test-yaw env hook | No |
| **No audio bugs found** | None | `0` stuck blocks, `0.000%` clip; all dropouts/clicks occur at boot/menu/stage-load transitions | No |

---

## 5. `v0.2.2` Pre-Release Fix Verification

All 4 approved fixes were applied locally (no version bump, package, commit, or push yet):

1. **`dreamcomp` opt-in `PortInfo::HudRule::clip_rects` (`include/dreamcomp/port.h`, `src/hud.cpp`, `src/tests/test_hud.cpp`):**
   - Defaults to `false` (zero impact on sibling ports). When `true`, sub-screen `TA_USER_CLIP` scissor rectangles (`tile_clip` mode `2`/`3`, narrower than `0..640`) are squeezed around the 4:3 centre alongside anamorphic projection and centred HUD sprites.
   - `dreamcomp/tools/audit.py all`: **PASS** (`audit all: ok`).
2. **Port HUD settings (`src/alienfront.cpp`):**
   - Final settings: `p.hud.polygons = true;`, `p.hud.packed_polygons_only = true;`, `p.hud.allow_edges = false;`, `p.hud.clip_rects = true;`.
   - Note: `polygons = true` without `packed_polygons_only = true` double-squeezed `kIntensity` 3D-projected bevel frames on `CHOOSE VEHICLE` (`ARMY` / `M1A2 ABRAMS`); adding `packed_polygons_only = true` eliminated that regression completely.
3. **Offline `DIAL-UP` label (`src/net_hooks.cpp`):**
   - `net_load_isp_config` now sets `server_label = "OFFLINE"` when `g_net.disabled` (`server_host=offline`/`disabled`).
4. **Full static function coverage (`game/alienfront.toml` `[functions].extra`):**
   - Added all `6` missing functions (`0x0C03EB28`, `0x0C03F308`, `0x0C040DF0`, `0x0C041754`, `0x0C0A69F2`, `0x0C0BF23C`); skipped bogus `0x8C000078` (`00/FF` padding).
   - Post-rebuild static sweep: **`Missing standalone prologue targets: []`** (`10,346` functions total after merging orphaned split tails).

### Verified Outcomes
- **Coverage & Stability:** `0` untranslated indirect call targets across all `6` verification runs (`attract_extended`, `arcade_16x9`, `arcade_21x9_center`, `arcade_21x9_edges`, `menu_pause_vmu`, `net_offline_failout`), `exit=0`, `0` crashes, `0` traps, `0/0` refused ch2/G2 DMAs, `0` failed textures, `131,072` B VMU writes (`w=40`), `1.0x–1.1x` RT.
- **Visual Checks (`16:9` & `21:9` `3440:1440` with `packed_polygons_only = true`):**
  - **Combat minimap (`16:9` & `21:9`):** Solid green backdrop, 3D top-down radar geometry, and unit icons sit pixel-flush inside the green wireframe border (`0` spill, `0` vertical slicing).
  - **`CHOOSE VEHICLE`:** `ARMY` and `M1A2 ABRAMS` bevel frames locked flush onto their inner panels.
  - **`GAME SELECT` / `PAUSE` / `DIAL-UP`:** `GAME SELECT` hexes and `DIAL-UP` (`OFFLINE`) render cleanly; `PAUSE` backdrop edges clean. (Minor pre-existing boot-screen `VMU SELECT` highlight quirk on `A A` / `SLOT 1 1` remains unchanged.)

