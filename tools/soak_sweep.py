#!/usr/bin/env python3
"""Automated headless/windowed soak sweep for Alien Front Online (USA, MK-51171 V1.000).

Runs alien-front-recomp.exe unthrottled across Alien Front Online's key scenarios:
  - Extended attract/demo + intro FMV loop (16:9)
  - Core Arcade tank combat at 16:9 (hud_layout=center)
  - Core Arcade tank combat at true 21:9 (3440:1440, hud_layout=center)
  - Core Arcade tank combat at true 21:9 (3440:1440, hud_layout=edges)
  - Chassis/turret rotation sweep across 0/90/180/270 headings (arena buildings/skyboxes/cullers)
  - 6x (5120x2880) internal resolution OIT stress check during active combat
  - Pause menu + offline SegaNet option fail-out + VMU save persistence check

Analyzes every 16-bit stereo 44.1 kHz WAV for mid-stream silence dropouts (> 25 ms),
sharp clicks/pops (|ds| > 16000 over < 4000 32-sample local RMS), stuck consecutive
identical 2048-frame non-silent PCM blocks, clip %, and RMS/peak dBFS (with timestamps).
Parses every log for traps, unmapped memory accesses, refused ch2/G2 DMAs, failed
textures, unseen camera callers, untranslated indirect call targets, and VMU writes.

Clean-room: contains zero hardcoded local user paths or disc data.
"""
from __future__ import annotations

import argparse
import array
import glob
import math
import os
import re
import subprocess
import sys
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def _hold(btn: str, start: int, count: int, step: int = 8) -> str:
    return ",".join(f"{btn}@{start + i * step}" for i in range(count))


# Blank VMU -> select Slot A1 -> enter name "A" -> Title -> Game Select (cursor on OPTIONS).
BOOT_TO_MAIN_MENU = ",".join(
    [
        "a@800",
        "a@980",
        "a@1160",
        "down@1240",
        "down@1270",
        "down@1300",
        "down@1330",
        "down@1360",
        "right@1410",
        "right@1440",
        "a@1500",
        "start@1900",
    ]
)

# From Game Select -> move right onto ARCADE -> M1A2 Abrams -> Stage 1 active 3D combat (~f3550).
ARCADE_COMBAT_PRESS = ",".join(
    [
        BOOT_TO_MAIN_MENU,
        _hold("right", 2100, 4),
        "a@2200",
        "a@2500",
        "a@2800",
        "a@3100",
    ]
)

# Move forward and fire primary/secondary weapons during active combat.
ARCADE_ACTION_PRESS = ",".join(
    [
        ARCADE_COMBAT_PRESS,
        _hold("up", 3700, 5),
        "a@3780",
        "b@3860",
        "a@3940",
        "a@4020",
        "b@4100",
        _hold("up", 4180, 4),
        "a@4260",
    ]
)

# Rotate chassis/turret continuously through ~0 / ~90 / ~180 / ~270 deg headings in classic mode.
ORBIT_SWEEP_PRESS = ",".join(
    [
        ARCADE_COMBAT_PRESS,
        _hold("rt", 3750, 50),   # continuous 400-frame trigger hold during shots
    ]
)

# Enter ONLINE from Game Select with server_host=offline to test offline fail-out cleanly.
OFFLINE_NET_PRESS = ",".join(
    [
        BOOT_TO_MAIN_MENU,
        _hold("left", 2100, 4),
        "a@2200",
        "a@2600",
        "a@3000",
        "b@3400",
    ]
)

DEFAULT_SCENARIOS = [
    {
        "name": "attract_extended",
        "desc": "Extended attract/demo + intro FMV loop (16:9)",
        "aspect": "16:9",
        "scale": 2,
        "max_frames": 6000,
        "press": BOOT_TO_MAIN_MENU.replace(",start@1900", ""),
        "shots": "600,1700,3200,4800,5800",
        "env": {},
        "sets": ["hud_layout=center"],
    },
    {
        "name": "arcade_16x9",
        "desc": "Core Arcade tank combat baseline (16:9, hud_layout=center)",
        "aspect": "16:9",
        "scale": 2,
        "max_frames": 4600,
        "press": ARCADE_ACTION_PRESS,
        "shots": "2650,3600,4000,4400",
        "env": {},
        "sets": ["hud_layout=center"],
    },
    {
        "name": "arcade_21x9_center",
        "desc": "Core Arcade tank combat at true 21:9 (3440:1440, hud_layout=center)",
        "aspect": "3440:1440",
        "scale": 2,
        "max_frames": 4600,
        "press": ARCADE_ACTION_PRESS,
        "shots": "2150,2650,3600,4300",
        "env": {},
        "sets": ["hud_layout=center"],
    },
    {
        "name": "arcade_21x9_edges",
        "desc": "Core Arcade tank combat at true 21:9 (3440:1440, hud_layout=edges)",
        "aspect": "3440:1440",
        "scale": 2,
        "max_frames": 4600,
        "press": ARCADE_ACTION_PRESS,
        "shots": "2150,2650,3600,4300",
        "env": {},
        "sets": ["hud_layout=edges"],
    },
    {
        "name": "arcade_orbit_sweep",
        "desc": "Chassis/turret rotation sweep across 0/90/180/270 headings (16:9)",
        "aspect": "16:9",
        "scale": 2,
        "max_frames": 4200,
        "press": ORBIT_SWEEP_PRESS,
        "shots": "3600,3820,3900,3980,4060",
        "env": {},
        "sets": ["hud_layout=center", "twin_stick_turret=0"],
    },
    {
        "name": "scale6_oit",
        "desc": "6x (5120x2880) internal resolution OIT stress check during combat",
        "aspect": "16:9",
        "scale": 6,
        "max_frames": 4400,
        "press": ARCADE_ACTION_PRESS,
        "shots": "1700,2650,3600,4050",
        "env": {},
        "sets": ["hud_layout=center"],
    },
    {
        "name": "menu_pause_vmu",
        "desc": "Pause overlay + VMU save persistence check (16:9)",
        "aspect": "16:9",
        "scale": 2,
        "max_frames": 4300,
        "press": ARCADE_COMBAT_PRESS + ",start@3750",
        "shots": "3650,3950,4150",
        "env": {},
        "sets": ["hud_layout=center"],
    },
    {
        "name": "net_offline_failout",
        "desc": "Offline SegaNet option fail-out check (server_host=offline)",
        "aspect": "16:9",
        "scale": 2,
        "max_frames": 3800,
        "press": OFFLINE_NET_PRESS,
        "shots": "2150,2450,2850,3250,3600",
        "env": {},
        "sets": ["hud_layout=center", "server_host=offline"],
    },
]


def analyze_wav(wav_path: Path) -> dict:
    empty = {
        "ok": False,
        "dur_s": 0.0,
        "peak_db": -99.0,
        "rms_db": -99.0,
        "dropouts": 0,
        "dropout_ts": [],
        "clicks": 0,
        "click_ts": [],
        "stuck_blocks": 0,
        "clip_pct": 0.0,
    }
    if not wav_path.is_file() or wav_path.stat().st_size < 44:
        return empty
    with wave.open(str(wav_path), "rb") as wf:
        ch = wf.getnchannels()
        sr = wf.getframerate()
        sw = wf.getsampwidth()
        nframes = wf.getnframes()
        raw = wf.readframes(nframes)
    if sw != 2 or nframes == 0:
        return empty
    samples = array.array("h")
    samples.frombytes(raw)
    if sys.byteorder != "little":
        samples.byteswap()
    total = len(samples)
    peak = 0
    sum_sq = 0.0
    clips = 0
    first_active = -1
    last_active = -1
    for i, s in enumerate(samples):
        a = -s if s < 0 else s
        if a > peak:
            peak = a
        if a >= 32767:
            clips += 1
        sum_sq += float(s) * float(s)
        if a > 0:
            fi = i // ch
            if first_active < 0:
                first_active = fi
            last_active = fi
    rms = math.sqrt(sum_sq / total) if total else 0.0
    peak_db = 20.0 * math.log10(peak / 32768.0) if peak > 0 else -99.0
    rms_db = 20.0 * math.log10(rms / 32768.0) if rms > 0 else -99.0
    clip_pct = 100.0 * clips / total if total else 0.0

    # Mid-stream silence dropouts: all-zero runs > 25 ms between first & last active frame.
    dropouts = 0
    dropout_ts: list[str] = []
    dropout_thresh = max(1, int(sr * 0.025))
    if first_active >= 0 and last_active > first_active:
        zero_run = 0
        run_start = 0
        for fi in range(first_active, last_active + 1):
            base = fi * ch
            if samples[base] == 0 and (ch == 1 or samples[base + 1] == 0):
                if zero_run == 0:
                    run_start = fi
                zero_run += 1
            else:
                if zero_run > dropout_thresh:
                    dropouts += 1
                    if len(dropout_ts) < 10:
                        dropout_ts.append(f"{run_start/sr:.2f}s({1000.0*zero_run/sr:.0f}ms)")
                zero_run = 0

    # Sharp clicks/pops: |s[n] - s[n-1]| > 16000 with surrounding 32-sample RMS < 4000.
    clicks = 0
    click_ts: list[str] = []
    win = 32
    n_c = total // ch
    for c_idx in range(ch):
        for i in range(win, n_c - win):
            idx = i * ch + c_idx
            diff = abs(samples[idx] - samples[idx - ch])
            if diff > 16000:
                sq = 0.0
                for j in range(i - win, i):
                    v = samples[j * ch + c_idx]
                    sq += float(v) * float(v)
                if math.sqrt(sq / win) < 4000.0:
                    clicks += 1
                    if len(click_ts) < 10:
                        click_ts.append(f"{i/sr:.2f}s(c{c_idx},d={diff})")

    # Stuck/faulty BGM loop blocks: consecutive identical 2048-frame non-silent PCM blocks.
    stuck_blocks = 0
    blk_frames = 2048
    blk_bytes = blk_frames * ch * sw
    prev_blk = None
    zero_blk = b"\x00" * blk_bytes
    for off in range(0, len(raw) - blk_bytes + 1, blk_bytes):
        blk = raw[off : off + blk_bytes]
        if blk != zero_blk and blk == prev_blk:
            stuck_blocks += 1
        prev_blk = blk

    return {
        "ok": True,
        "dur_s": nframes / float(sr),
        "peak_db": peak_db,
        "rms_db": rms_db,
        "dropouts": dropouts,
        "dropout_ts": dropout_ts,
        "clicks": clicks,
        "click_ts": click_ts,
        "stuck_blocks": stuck_blocks,
        "clip_pct": clip_pct,
    }


def parse_log(text: str) -> dict:
    def find_int(pat: str) -> str:
        m = re.search(pat, text)
        return m.group(1) if m else "?"

    traps = find_int(r"traps:\s*(\d+)")
    unmapped = find_int(r"unmapped memory accesses:\s*(\d+)")
    refused_ch2 = find_int(r"ch2 DMA:.*?(\d+)\s*refused")
    refused_g2 = find_int(r"G2 DMA:.*?(\d+)\s*refused")
    key_ons = find_int(r"mixer:\s*(\d+)\s*key-ons")
    nonzero = find_int(r"(\d+)\s+of\s+\d+\s+samples non-zero")
    rt = find_int(r"\(([0-9.]+x real time)\)")
    tex_fail = find_int(r"textures\s+\d+\s+decoded,\s*(\d+)\s+failed")
    vmu_writes = find_int(r"memory card:.*?(\d+)\s+block writes")
    untrans_counts: dict[str, int] = {}
    ut_start = text.find("untranslated call targets:")
    if ut_start != -1:
        ut_end = text.find("unmapped memory accesses:", ut_start)
        ut_section = text[ut_start:ut_end] if ut_end != -1 else text[ut_start:]
        for m in re.finditer(r"^\s*(0x[0-9a-fA-F]+)\s+called from\s+(0x[0-9a-fA-F]+)", ut_section, re.M):
            addr = m.group(1).lower()
            untrans_counts[addr] = untrans_counts.get(addr, 0) + 1
        for m in re.finditer(r"^\s*(0x[0-9a-fA-F]+)\s+r\d+\s+x(\d+)", ut_section, re.M):
            addr = m.group(1).lower()
            untrans_counts[addr] = untrans_counts.get(addr, 0) + int(m.group(2))
    unmapped_addrs = re.findall(r"^\s*(0x[0-9a-fA-F]+\s+r\d+\s+x\d+)", text, re.M)
    cam_callers = sorted(set(re.findall(r"(?:njSetCamera|cam)\s+caller\s+pr=(0x[0-9A-Fa-f]+)", text)))
    crash = bool(re.search(r"crash:|exception 0x|fatal", text, re.I))
    return {
        "traps": traps,
        "unmapped": unmapped,
        "unmapped_addrs": unmapped_addrs,
        "refused_ch2": refused_ch2,
        "refused_g2": refused_g2,
        "key_ons": key_ons,
        "nonzero": nonzero,
        "rt": rt,
        "tex_fail": tex_fail,
        "vmu_writes": vmu_writes,
        "untrans": sorted(untrans_counts.items(), key=lambda kv: (-kv[1], kv[0])),
        "cam_callers": cam_callers,
        "crash": crash,
    }


def convert_ppms(run_dir: Path) -> list[str]:
    outs: list[str] = []
    try:
        from PIL import Image
    except ImportError:
        return outs
    for ppm in sorted(glob.glob(str(run_dir / "screenshot-*.ppm"))):
        png = ppm[:-4] + ".png"
        Image.open(ppm).save(png)
        Path(ppm).unlink(missing_ok=True)
        outs.append(png)
    return outs


def main() -> int:
    ap = argparse.ArgumentParser(
        description="Automated soak sweep for Alien Front Online (USA, MK-51171 V1.000)."
    )
    ap.add_argument("--exe", default=str(ROOT / "build" / "game" / "alien-front-recomp.exe"))
    ap.add_argument("--config", default=str(ROOT / "game" / "alienfront.toml"))
    ap.add_argument("--disc", required=True, help="Path to USA Alien Front Online (.cue/.gdi/.chd)")
    ap.add_argument("--out-dir", required=True, help="Directory for logs, temp VMU, and screenshots")
    ap.add_argument("--only", default="", help="Comma-separated scenario names to run")
    ap.add_argument("--extra-path", default="", help="Extra PATH entries (e.g. Vulkan/LLVM bin dirs)")
    ap.add_argument("--suggest-config", action="store_true", help="Emit --suggest-config TOML per run")
    ap.add_argument("--keep-wav", action="store_true", help="Keep raw audio.wav files after analysis")
    ap.add_argument("--timeout", type=int, default=420, help="Per-scenario timeout in seconds")
    args = ap.parse_args()

    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    only_set = {s.strip() for s in args.only.split(",") if s.strip()}

    scenarios = [s for s in DEFAULT_SCENARIOS if not only_set or s["name"] in only_set]
    if not scenarios:
        print("No matching scenarios.", file=sys.stderr)
        return 2

    rows = []
    all_untrans: dict[str, int] = {}

    for sc in scenarios:
        name = sc["name"]
        run_dir = out_dir / name
        run_dir.mkdir(parents=True, exist_ok=True)
        env = os.environ.copy()
        if args.extra_path:
            env["PATH"] = args.extra_path + os.pathsep + env.get("PATH", "")
        for k, v in sc["env"].items():
            env[k] = v

        vmu_path = run_dir / "vmu.bin"
        vmu_path.unlink(missing_ok=True)
        wav_path = run_dir / "audio.wav"
        wav_path.unlink(missing_ok=True)
        cmd = [
            args.exe,
            "--config",
            args.config,
            "--disc",
            args.disc,
            "--vmu",
            str(vmu_path),
            "--settings",
            str(run_dir / "settings.ini"),
            "--wav",
            str(wav_path),
            "--no-launcher",
            "--window",
            "--no-audio",
            "--unthrottled",
            "--scale",
            str(sc["scale"]),
            "--aspect",
            sc["aspect"],
            "--max-frames",
            str(sc["max_frames"]),
            "--screenshot-at",
            sc["shots"],
        ]
        if args.suggest_config:
            cmd += ["--suggest-config", str(run_dir / "suggest.toml")]
        if sc["press"]:
            cmd += ["--press", sc["press"]]
        for kv in sc["sets"]:
            cmd += ["--set", kv]

        print(f"[soak] Running {name}: {sc['desc']} ...", flush=True)
        proc = subprocess.run(
            cmd,
            cwd=str(run_dir),
            env=env,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            errors="replace",
            timeout=args.timeout,
        )
        (run_dir / "log.txt").write_text(proc.stdout, encoding="utf-8")
        info = parse_log(proc.stdout)
        audio = analyze_wav(wav_path)
        if not args.keep_wav:
            wav_path.unlink(missing_ok=True)
        info["audio"] = audio
        info["vmu_size"] = vmu_path.stat().st_size if vmu_path.is_file() else 0
        pngs = convert_ppms(run_dir)
        for addr, cnt in info["untrans"]:
            all_untrans[addr] = all_untrans.get(addr, 0) + cnt
        rows.append((name, proc.returncode, info, pngs))
        print(
            f"  -> exit={proc.returncode} crash={info['crash']} rt={info['rt']} "
            f"traps={info['traps']} unmapped={info['unmapped']} "
            f"dma={info['refused_ch2']}/{info['refused_g2']} tex_fail={info['tex_fail']} "
            f"vmu={info['vmu_size']}B(w={info['vmu_writes']}) "
            f"keyons={info['key_ons']} audio(dur={audio['dur_s']:.1f}s peak={audio['peak_db']:.1f}dB "
            f"rms={audio['rms_db']:.1f}dB drops={audio['dropouts']}{audio['dropout_ts'][:4]} "
            f"clicks={audio['clicks']}{audio['click_ts'][:4]} "
            f"stuck={audio['stuck_blocks']} clip={audio['clip_pct']:.3f}%) "
            f"untrans={len(info['untrans'])} shots={len(pngs)}",
            flush=True,
        )

    lines = [
        "# Alien Front Online Automated Soak Summary",
        "",
        "| Scenario | Exit | RT | Traps | Unmapped | Refused ch2/G2 | Tex Fail | VMU | Key-ons | Audio (drop/clk/stuck/clip% / RMS) | Untranslated |",
        "|---|---:|---:|---:|---:|---:|---:|---|---:|---|---|",
    ]
    for name, rc, info, _ in rows:
        ut = ", ".join(f"{a}x{c}" for a, c in info["untrans"][:5])
        if len(info["untrans"]) > 5:
            ut += f" (+{len(info['untrans']) - 5})"
        ut = ut or "none"
        au = info["audio"]
        au_s = (
            f"{au['dropouts']}/{au['clicks']}/{au['stuck_blocks']}/{au['clip_pct']:.3f}% ({au['rms_db']:.1f}dB, pk {au['peak_db']:.1f}dB)"
            if au["ok"]
            else "n/a"
        )
        lines.append(
            f"| `{name}` | {rc} | {info['rt']} | {info['traps']} | {info['unmapped']} | "
            f"{info['refused_ch2']}/{info['refused_g2']} | {info['tex_fail']} | "
            f"{info['vmu_size']}B (w={info['vmu_writes']}) | {info['key_ons']} | {au_s} | {ut} |"
        )
    lines += [
        "",
        "## Audio Event Timestamps",
        "",
    ]
    for name, _, info, _ in rows:
        au = info["audio"]
        if au["dropout_ts"] or au["click_ts"]:
            lines.append(f"- `{name}`: drops={au['dropout_ts']} clicks={au['click_ts']}")
    lines += [
        "",
        "## Aggregate Untranslated Indirect Call Targets",
        "",
        f"`{dict(sorted(all_untrans.items(), key=lambda kv: (-kv[1], kv[0])))}`",
    ]
    summary_path = out_dir / "summary.md"
    summary_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"[soak] Summary written to {summary_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
