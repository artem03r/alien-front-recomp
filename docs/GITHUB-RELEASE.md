# Zero-PII GitHub Publishing & Release Guide

This guide walks through publishing **Alien Front Online: Recompiled** to GitHub with zero personal information (PII), zero copyrighted game data, and working submodule + CI + RecompLauncher integration.

---

## 1. Clean-Room Compliance Policy

Per [dreamcomp/docs/LEGAL.md](../dreamcomp/docs/LEGAL.md):
- **Never commit or upload** disc images (`.cue`, `.bin`, `.gdi`, `.chd`, `.iso`), `1ST_READ.BIN`, `IP.BIN`, generated C++ (`gen/`), VMU saves (`*.vmu`, `vmu_a1.bin`), or local configs (`settings.ini`).
- **Source & Release Archives:** Only original code, configuration (`game/alienfront.toml`, `game/hud_overrides.ini`), original clean-room branding (`game/icon.*`, `game/launcher/`), and documentation are tracked in git. End users supply their own legally owned **Alien Front Online (USA, `MK-51171` V1.000)** disc image at launch.

---

## 2. Configure Zero-PII Git Identity

Before making or pushing any commits, set Git to use your GitHub `noreply` address so your personal email and local name never appear in commit metadata:

1. In GitHub **Settings -> Emails**, enable **Keep my email addresses private** and note your `<id>+<username>@users.noreply.github.com` address.
2. Configure this repository locally:

```powershell
git config user.name "<YOUR_GITHUB_USER>"
git config user.email "<id>+<YOUR_GITHUB_USER>@users.noreply.github.com"
```

3. If you already created a local commit with a different author, rewrite its author metadata before pushing:

```powershell
git commit --amend --reset-author --no-edit
```

---

## 3. Fork & Publish the `dreamcomp` Submodule (CRITICAL)

This port includes two clean-room SH-4 translator fixes on local branch `fix/sh4-delay-slot-targets` (commit `a8dacb8`) inside `dreamcomp/`:
- `dreamcomp/engine/translator/src/emit/emit.cpp`: evicts premature `blocks_` entries on delay slots (`d + 2` split).
- `dreamcomp/engine/translator/src/analysis/discover.cpp`: continues function discovery past targeted delay slots (`bt.s` -> `jmp @r0` slot).

Because `a8dacb8` is a local commit not yet on upstream `dreamcomp`, **GitHub Actions CI and `git clone --recurse-submodules` will fail** unless you fork `dreamcomp` and push that branch:

1. Fork `dreamcomp` on GitHub to `https://github.com/<YOUR_GITHUB_USER>/dreamcomp`.
2. Push `fix/sh4-delay-slot-targets` to your fork:

```powershell
git -C dreamcomp remote add fork https://github.com/<YOUR_GITHUB_USER>/dreamcomp.git
git -C dreamcomp push -u fork fix/sh4-delay-slot-targets
```

3. Update `.gitmodules` to point `dreamcomp` at your fork URL (`https://github.com/<YOUR_GITHUB_USER>/dreamcomp.git`) so fresh clones and CI fetch `a8dacb8` cleanly:

```powershell
git config -f .gitmodules submodule.dreamcomp.url https://github.com/<YOUR_GITHUB_USER>/dreamcomp.git
git submodule sync
```

4. *(Optional)* Open an upstream pull request from `<YOUR_GITHUB_USER>/dreamcomp:fix/sh4-delay-slot-targets` (`a8dacb8`) to upstream `dreamcomp` (`test_emit` 14/14 passing, logged in `dreamcomp/docs/engine-changes.md`).

---

## 4. Update `recomplauncher.json` & Re-Validate

Replace `YOUR_GITHUB_USER` in `recomplauncher.json`:

```json
"repo": "<YOUR_GITHUB_USER>/alien-front-recomp"
```

Re-validate against the official RecompLauncher Draft-07 schema:

```powershell
python -c "import json, urllib.request, jsonschema; s = json.loads(urllib.request.urlopen('https://raw.githubusercontent.com/elripalda/RecompLauncher/main/docs/recomplauncher.schema.json').read()); d = json.load(open('recomplauncher.json')); jsonschema.validate(d, s); print('VALIDATION_OK')"
```

---

## 5. Run Pre-Release Audit & Whitelist Packager

Run the clean-room audit and strict whitelist packager before tagging:

```powershell
python dreamcomp/tools/audit.py assets --repo .
python dreamcomp/tools/audit.py docs --repo .
python tools/package_release.py
```

`tools/package_release.py` stages only whitelisted release files, scans every file (ASCII and UTF-16LE) for local user paths, OS usernames, `.pdb` references, and Dreamcast disc signatures, and outputs:
- `dist/alien-front-recomp-v0.1.0-win64.zip`
- `dist/SHA256SUMS.txt`

---

## 6. Push, Tag `v0.1.0`, & Publish Release

```powershell
git add .gitmodules recomplauncher.json
git commit -m "chore: point submodule and manifest to public repo"
git remote add origin https://github.com/<YOUR_GITHUB_USER>/alien-front-recomp.git
git push -u origin main
git tag -a v0.1.0 -m "Alien Front Online: Recompiled v0.1.0"
git push origin v0.1.0
```

1. On GitHub, create a Release for tag `v0.1.0` and upload:
   - `dist/alien-front-recomp-v0.1.0-win64.zip`
   - `dist/SHA256SUMS.txt`
   - `recomplauncher.json`
2. Verify `.github/workflows/build-windows.yml` passes cleanly on `main`.
3. Submit `https://github.com/<YOUR_GITHUB_USER>/alien-front-recomp` on **recomplauncher.com** (RecompLauncher reads `recomplauncher.json` directly from the release zip).
