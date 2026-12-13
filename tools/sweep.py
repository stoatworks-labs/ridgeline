#!/usr/bin/env python3
"""Move every parameter of both plugins and fail if any made no difference.

**This is the only thing in the repo that catches a dead control**, and it is
not a theoretical risk. A GLSL uniform whose name does not match the C++ is
silently ignored -- `glGetUniformLocation` returns -1 and `glUniform` on -1 is
a documented no-op -- so a slider can be stone dead while everything compiles,
links, loads and renders. The measurement checks will not catch it: they only
exercise the settings they set themselves.

Both registrations are swept: SW Ridgeline on its own defaults with the
harness's music fed through earshot's feed(), SW Ridgeline Ovr on the
harness's portrait (its default Signal is the clip's row; the music is fed
too). Palette and Hue are overridden by Colour By Clip, which is not either
plugin's default, so they need no entry.

## The frozen context

Every render is the same run: 320x180, 3 s of the music at 60 fps (`--warm
3`), a 120 BPM transport, then the frame written. The harness is
deterministic -- the sound is synthesised by sample index, the clock is
synthetic, the grain is hashed on it -- so the same settings give the same
picture bit for bit, and "no difference" means bit for bit. The sweep proves
its own noise floor is zero before it starts: the base is rendered twice and
must match exactly.

## The context table

Some controls only act when something else is true, by design:

- the audio controls need audio: the music is fed in every render;
- Channel needs a stereo signal (`--signal stereo`: 300 Hz left, 3 kHz right);
- FFT Law needs Resolume's FFT as the source (`--host-fft`: no device, the
  music's 64 bins written into the buffer);
- Slice Sync needs a transport: every render has one (`--bpm 120`, in the
  base), so it needs no entry;
- in the Over, the sound's controls (Channel, FFT Law, Gain, Low, High,
  Floor, Smooth) act on the spectrum, and the Over's default Signal is the
  clip's row: they are swept with Signal Audio.

Mix acts in both Composites; Scan Row acts with the Over's default Signal
(Clip Row). The table was checked by emptying it once (`--no-context`): the
controls that then go dead are exactly the ones it names, and AGENTS.md lists
them.

Not swept: Audio Input and Rescan Inputs act on audio devices, and no step of
verification may open one (the harness sets RIDGELINE_NO_DEVICES=1); the
Audio buffer is the host's to write; the About block never touches a pixel.

Usage::

    tools/sweep.py [--build BUILD_DIR] [--verbose] [--no-context] [--jobs N]
"""

import argparse
import concurrent.futures
import os
import pathlib
import re
import subprocess
import sys
import tempfile
import zlib

REPO = pathlib.Path(__file__).resolve().parent.parent

BASE = ["--size", "320x180", "--warm", "3", "--bpm", "120"]

CONTEXT = {
    "Channel": ([], ["--signal", "stereo"]),
    "FFT Law": ([], ["--host-fft"]),
}

# The Over's default Signal is the clip's row: the sound's controls act with
# Signal Audio (Both would do as well).
SOUND = "Signal=Audio"
OVER_CONTEXT = {
    "Channel": ([SOUND], ["--signal", "stereo"]),
    "FFT Law": ([SOUND], ["--host-fft"]),
    "Gain":    ([SOUND], []),
    "Low":     ([SOUND], []),
    "High":    ([SOUND], []),
    "Floor":   ([SOUND], []),
    "Smooth":  ([SOUND], []),
}

NOT_SWEPT = {"Audio Input", "Rescan Inputs", "Audio"}

# The values every non-option parameter is swept across. The awkward numbers
# are load-bearing: a parameter the picture is periodic in (an angle) can
# land 0, 0.5 and 1 on identical frames and report a working slider as dead.
SWEEP_VALUES = [0.0, 0.137, 0.611, 1.0]

SKIP_KINDS = {"event", "text", "other"}


def read_png(path):
    """Decode our own writer's PNG to raw bytes: 8-bit RGBA, filter 0."""
    data = path.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG")
    pos, idat = 8, b""
    while pos < len(data):
        length = int.from_bytes(data[pos:pos + 4], "big")
        if data[pos + 4:pos + 8] == b"IDAT":
            idat += data[pos + 8:pos + 8 + length]
        pos += 12 + length
    return zlib.decompress(idat)


def render(harness, out, over, settings, raw, verbose):
    args = [str(harness), "--out", str(out)] + BASE
    if over:
        args.append("--over")
    args += raw
    for setting in settings:
        args += ["--set", setting]
    if verbose:
        print("   ", " ".join(args))
    result = subprocess.run(args, capture_output=True, text=True)
    if result.returncode != 0:
        raise RuntimeError(f"rjtest failed ({' '.join(args)}): {result.stderr.strip()}")
    return read_png(out)


LIST_LINE = re.compile(r"^(\d+)\s+(.{16})\s+(\S+)\s+(\S+)(?:\s+.*?)?(?:\s+\((.*)\))?$")


def parameters(harness, over):
    """(name, kind, option count) for every parameter, in host order, up to
    the About block (a text line and link buttons that never touch a pixel)."""
    args = [str(harness), "--list"] + (["--over"] if over else [])
    result = subprocess.run(args, capture_output=True, text=True)
    if result.returncode != 0:
        raise RuntimeError(f"rjtest --list failed: {result.stderr.strip()}")
    found = []
    for line in result.stdout.splitlines()[1:]:
        m = LIST_LINE.match(line)
        if not m:
            raise RuntimeError(f"cannot read --list line: {line!r}")
        name, kind = m.group(2).strip(), m.group(3)
        if name == "About":
            break
        options = len(m.group(5).split(", ")) if m.group(5) else 0
        found.append((name, kind, options))
    return found


def sweep_one(harness, over, name, kind, options, use_context, verbose, tmp):
    settings, raw = [], []
    if use_context:
        table = dict(CONTEXT)
        if over:
            table.update(OVER_CONTEXT)
        settings, raw = table.get(name, ([], []))
    values = list(range(options)) if kind == "option" else SWEEP_VALUES
    frames = []
    for i, v in enumerate(values):
        out = tmp / f"{'over' if over else 'source'}-{re.sub(r'[^A-Za-z]', '_', name)}-{i}.png"
        frames.append(render(harness, out, over, settings + [f"{name}={v}"], raw, verbose))
    distinct = len(set(frames))
    return name, kind, distinct


def sweep(harness, over, use_context, verbose, tmp, jobs):
    label = "SW Ridgeline Ovr" if over else "SW Ridgeline"
    todo = [(n, k, o) for n, k, o in parameters(harness, over) if k not in SKIP_KINDS and n not in NOT_SWEPT]
    dead = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
        results = list(pool.map(lambda p: sweep_one(harness, over, p[0], p[1], p[2], use_context, verbose, tmp), todo))
    for name, kind, distinct in results:
        if distinct < 2:
            dead.append(f"{name} ({kind})")
            print(f"  DEAD {label}: {name}")
        elif verbose:
            print(f"  ok   {label}: {name} ({distinct} distinct pictures)")
    return len(todo), dead


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", default="build")
    parser.add_argument("--verbose", action="store_true")
    parser.add_argument("--no-context", action="store_true",
                        help="sweep with the context table emptied, to check the table")
    parser.add_argument("--jobs", type=int, default=max(1, min(8, (os.cpu_count() or 2) // 2)))
    args = parser.parse_args()

    harness = pathlib.Path(args.build)
    harness = (harness if harness.is_absolute() else REPO / harness) / "rjtest"
    if not harness.exists():
        print(f"no rjtest at {harness} -- build first", file=sys.stderr)
        return 2

    failed = False
    with tempfile.TemporaryDirectory() as tmp:
        tmp = pathlib.Path(tmp)
        for over in (False, True):
            label = "SW Ridgeline Ovr" if over else "SW Ridgeline"
            a = render(harness, tmp / "base-a.png", over, [], [], args.verbose)
            b = render(harness, tmp / "base-b.png", over, [], [], args.verbose)
            if a != b:
                print(f"sweep {label}: the base rendered twice differs -- the noise floor is not zero")
                return 1
            checked, dead = sweep(harness, over, not args.no_context, args.verbose, tmp, args.jobs)
            if dead:
                failed = True
                print(f"sweep {label}: {checked} parameters, {len(dead)} made no difference:")
                for entry in dead:
                    print(f"  - {entry}")
            else:
                print(f"sweep {label}: {checked} parameters, all live (the base twice: identical, noise floor 0)")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
