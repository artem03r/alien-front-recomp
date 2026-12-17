# Alien Front Online -- Port Plan

## Standing Constraints

- **Clean-room repository:** No game data, disc images, extracted binaries, or generated C++ (`gen/`) in git ([dreamcomp/docs/LEGAL.md](../dreamcomp/docs/LEGAL.md)). Pre-commit audit hook installed via `dreamcomp/tools/audit.py`.
- **One verified change at a time:** Enhancements live behind settings and are enabled only after verification.
- **Display & pacing integrity:** No forced stretching or black-bar workarounds; high frame rate must never alter Dreamcast game logic rate.

## Phases

| Phase | Entry Gate | Exit Criteria (Visible Behaviour) | Status |
|---|---|---|---|
| 00 Survey | USA disc (`MK-51171`) present | Identity, SHA-1, load/link/entry addresses, and server IP offset recorded | Done |
| 01 Boot | `game/alienfront.toml` builds | Menus reachable; 0 untranslated / 0 unmapped over 1800 frames | In Progress |
| 02 Audio | Phase 01 | Music, sound effects, and announcer voice lines audible without clipping | Pending |
| 03 Full Play | Phase 02 | Tactical / Arcade missions playable end-to-end; VMU saves load and persist | Pending |
| 04 Enhancements | Phase 03 | Widescreen, HUD overrides (`game/hud_overrides.ini`), 60/120 FPS pacing | Pending |
| 05 Online & Voice | Phase 03 | Phase 1 `server_host` verified; Phase 2 Katana Modem/BBA HLE + Maple Mic | Planned |

## Decisions

| Date | Decision | Options | Why | By |
|---|---|---|---|---|
| 2026-12-17 | Target USA V1.000 (`MK-51171`) as primary disc | USA / JP / EU | USA release includes full English localization and SegaNet + Microphone support | team |
| 2026-12-17 | Inline 16-byte guest RAM patch for Phase 1 `server_host` | Inline RAM patch vs. socket HLE only | Immediate, low-risk redirection of `63.251.242.131` at `0x8C10B118` before Phase 2 HLE | arch-core |
| 2026-12-17 | Use `{data}/settings.ini` under RecompLauncher | `%APPDATA%` vs. `{data}` | Meets RecompLauncher portable data rules while keeping `%APPDATA%/dreamcomp/alienfront` for standalone runs | release-ops |

## Verified Checkpoints

| Date | Port Commit | dreamcomp Commit | What Was Confirmed |
|---|---|---|---|
| 2026-12-17 | initial | submodule | `recomplauncher.json` validated against upstream Draft-07 schema; `audit.py` clean-room hook active |
