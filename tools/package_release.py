#!/usr/bin/env python3
"""Clean-room release packager and zero-PII verification gate for Alien Front Online: Recompiled.

Stages strictly whitelisted build outputs and documentation into dist/staging/,
verifies zero copyrighted game data and zero personal/local path leaks (ASCII & UTF-16LE),
and writes:
  - dist/alien-front-recomp-v<VERSION>-win64.zip
  - dist/SHA256SUMS.txt
"""
from __future__ import annotations

import hashlib
import os
import re
import shutil
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

FORBIDDEN_EXTENSIONS = {
    ".cue", ".bin", ".gdi", ".chd", ".iso", ".cdi",
    ".map", ".pdb", ".regs", ".dmp", ".ta", ".vram", ".ppm",
    ".pvr", ".pvm", ".afs", ".adx", ".sfd", ".vms", ".vmi", ".vmu",
}

FORBIDDEN_FILENAMES = {
    "vmu_a1.bin",
    "settings.ini",
    "local.json",
    "1st_read.bin",
    "ip.bin",
}

MAGIC_SIGNATURES = [
    (b"\x00\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\x00", "raw CD sector sync pattern"),
    (b"SEGA SEGAKATANA", "Dreamcast IP.BIN boot header"),
]


def read_project_version() -> str:
    cmake_text = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    m = re.search(r"project\s*\(\s*alien_front_recomp\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)", cmake_text, re.I)
    if not m:
        raise RuntimeError("Could not parse project VERSION from CMakeLists.txt")
    return m.group(1)


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def build_pii_patterns() -> list[tuple[bytes, str]]:
    patterns: list[tuple[bytes, str]] = []
    home_str = str(Path.home())
    raw_strings = [
        ("C:" + "/Users", "local Windows user path"),
        ("C:" + "\\Users", "local Windows user path"),
        (".pdb", "PDB symbol reference (.pdb)"),
    ]
    if home_str and len(home_str) >= 5:
        raw_strings.append((home_str.replace("\\", "/"), "local home path (POSIX)"))
        raw_strings.append((home_str.replace("/", "\\"), "local home path (Windows)"))
    username = os.environ.get("USERNAME") or os.environ.get("USER") or ""
    if username and len(username) >= 3:
        raw_strings.append((username, "local OS username"))

    for text, label in raw_strings:
        patterns.append((text.encode("ascii", errors="ignore"), f"{label} [ASCII]"))
        patterns.append((text.lower().encode("ascii", errors="ignore"), f"{label} [ASCII-lower]"))
        patterns.append((text.encode("utf-16-le", errors="ignore"), f"{label} [UTF-16LE]"))
    return patterns


def stage_whitelist(staging: Path) -> list[Path]:
    if staging.exists():
        shutil.rmtree(staging)
    staging.mkdir(parents=True, exist_ok=True)

    direct_files = [
        (ROOT / "build" / "game" / "alien-front-recomp.exe", staging / "alien-front-recomp.exe"),
        (ROOT / "build" / "game" / "SDL3.dll", staging / "SDL3.dll"),
        (ROOT / "game" / "alienfront.toml", staging / "alienfront.toml"),
        (ROOT / "game" / "hud_overrides.ini", staging / "hud_overrides.ini"),
        (ROOT / "recomplauncher.json", staging / "recomplauncher.json"),
        (ROOT / "LICENSE", staging / "LICENSE"),
        (ROOT / "dreamcomp" / "THIRD_PARTY_NOTICES.md", staging / "THIRD_PARTY_NOTICES.md"),
        (ROOT / "README.md", staging / "README.md"),
    ]

    staged_files: list[Path] = []
    for src, dst in direct_files:
        if not src.is_file():
            raise FileNotFoundError(f"Missing required release file: {src}")
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dst)
        staged_files.append(dst)

    frontend_src = ROOT / "build" / "game" / "frontend"
    frontend_dst = staging / "frontend"
    frontend_whitelist = [
        "launcher.rml",
        "dreamcomp.rcss",
        "port.rcss",
        "art.png",
    ]
    for rel in frontend_whitelist:
        src = frontend_src / rel
        if not src.is_file():
            raise FileNotFoundError(f"Missing required frontend file: {src}")
        dst = frontend_dst / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dst)
        staged_files.append(dst)

    fonts_src = frontend_src / "fonts"
    fonts_dst = frontend_dst / "fonts"
    if not fonts_src.is_dir():
        raise FileNotFoundError(f"Missing required fonts directory: {fonts_src}")
    fonts_dst.mkdir(parents=True, exist_ok=True)
    font_count = 0
    for item in sorted(fonts_src.iterdir()):
        if item.is_file() and (item.suffix.lower() == ".ttf" or item.name.endswith("-LICENSE.txt")):
            dst = fonts_dst / item.name
            shutil.copy2(item, dst)
            staged_files.append(dst)
            font_count += 1
    if font_count == 0:
        raise RuntimeError(f"No .ttf or *-LICENSE.txt files found in {fonts_src}")

    return sorted(staged_files)


def verify_staged(staging: Path, staged_files: list[Path]) -> None:
    pii_patterns = build_pii_patterns()
    failures: list[str] = []

    for path in staged_files:
        rel = path.relative_to(staging).as_posix()
        name_lower = path.name.lower()
        ext_lower = path.suffix.lower()

        if ext_lower in FORBIDDEN_EXTENSIONS:
            failures.append(f"{rel}: forbidden extension '{ext_lower}'")
        if name_lower in FORBIDDEN_FILENAMES:
            failures.append(f"{rel}: forbidden filename '{path.name}'")

        data = path.read_bytes()
        is_pe = data.startswith(b"MZ")
        for magic, desc in MAGIC_SIGNATURES:
            if data.startswith(magic) or (not is_pe and magic in data):
                failures.append(f"{rel}: contains {desc}")

        for needle, desc in pii_patterns:
            if not needle or needle not in data:
                continue
            # Official upstream SDL3.dll carries a relative CodeView 'SDL3.pdb' entry
            # (e.g. '...\\VisualC\\SDL\\x64\\Release\\SDL3.pdb') with no user PII.
            if rel == "SDL3.dll" and needle.lower() in (b".pdb", ".pdb".encode("utf-16-le")):
                if data.count(b".pdb") == 1 and b"Release\\SDL3.pdb\x00" in data:
                    continue
            failures.append(f"{rel}: contains PII/local leak -> {desc}")

    if failures:
        print("RELEASE GATE FAILED:", file=sys.stderr)
        for msg in failures:
            print(f"  - {msg}", file=sys.stderr)
        raise SystemExit(1)


def create_zip(staging: Path, staged_files: list[Path], zip_path: Path) -> None:
    if zip_path.exists():
        zip_path.unlink()
    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for path in staged_files:
            arcname = path.relative_to(staging).as_posix()
            zf.write(path, arcname=arcname)


def main() -> int:
    version = read_project_version()
    dist_dir = ROOT / "dist"
    staging_dir = dist_dir / "staging"
    zip_name = f"alien-front-recomp-v{version}-win64.zip"
    zip_path = dist_dir / zip_name
    sums_path = dist_dir / "SHA256SUMS.txt"

    staged_files = stage_whitelist(staging_dir)
    verify_staged(staging_dir, staged_files)
    create_zip(staging_dir, staged_files, zip_path)

    zip_sha256 = sha256_file(zip_path)
    sums_path.write_text(f"{zip_sha256}  {zip_name}\n", encoding="utf-8", newline="\n")

    # Clean up temporary staging directory after zip creation
    shutil.rmtree(staging_dir, ignore_errors=True)

    print(f"Clean-room & zero-PII gate: PASS ({len(staged_files)} files verified)")
    print(f"Package: {zip_path.relative_to(ROOT).as_posix()} ({zip_path.stat().st_size:,} bytes)")
    print(f"SHA-256: {zip_sha256}")
    print("\nArchive contents:")
    with zipfile.ZipFile(zip_path, "r") as zf:
        for info in zf.infolist():
            print(f"  {info.file_size:>10,}  {info.filename}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
