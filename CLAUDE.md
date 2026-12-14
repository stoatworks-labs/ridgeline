# ridgeline

An audio waterfall drawn as a landscape, for Resolume Arena/Avenue, as FFGL
plugins. Every slice of wall time (Slice, 0.05 s by default) the log-frequency
power spectrum, averaged over the slice, becomes one ridge: a line across the frame
whose height is the level in dB above Floor. Ridges recede by age, the newest at the
front, each a filled silhouette in the ground colour with an antialiased edge, drawn
oldest first in one instanced draw: a near ridge hides the far ones by painter's order,
with no depth test. A camera looks back over the terrain from above its front edge
(Tilt, Cam Height, Field of View, Fly Sway); Tilt's top is a flat 2-D stacked plot.
Two registrations from one core:

| display name | id | type | bundle |
| --- | --- | --- | --- |
| `SW Ridgeline` | `RJ01` | source | `Ridgeline.bundle`, `com.stoatworks.ffgl.ridgeline` |
| `SW Ridge Over` | `RJ02` | effect | `Ridgeline Over.bundle`, `com.stoatworks.ffgl.ridgeline-over` |

The Over's FFGL name is `SW Ridge Over` (as coralline's is `SW Coral Over`) because `SW Ridgeline Over` is 17
characters and the field holds 16. In the Over a scan line of the clip (Scan Row) can
be the signal (Signal Clip Row, its default): each slice stores the row's colours and
luma (`texelFetch`, never filtered) and the ridge's height is the luma. Composite Over /
Terrain Only, Mix 0 is the clip bit for bit.

Audio as rubens and marbling: earshot snapshot `02306da` in `external/earshot/`
(never edited), a device menu by name, Resolume's FFT buffer as the fallback (FFT Law).
C++17 + GLSL 4.10, CMake MODULE → universal `.bundle` (macOS) + Windows `.dll`. MIT.
Run in Resolume Arena 7.29.0 on macOS, and the release's Windows DLLs pass the fleet's
Arena gate in Arena 7.27.1 (README, Status); public at
github.com/stoatworks-labs/ridgeline and registered with the fleet.

Read `AGENTS.md` before touching `source/Spectrum.*`, the slicing in
`source/Ridgeline.cpp` (`progress`, `displayed`, `pending`, `CloseTo`), `Camera.*`,
the terrain shaders, or any check's bound.

## Commands (CMake)
- Configure: `cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 -DRIDGELINE_BUILD_TOOLS=ON`
  (fast dev build; the shipped bundle is universal: `tools/verify.sh` builds that)
- Build: `cmake --build build`. `cmake --install build` copies both bundles into
  Resolume's Extra Effects -- don't run it from an agent session.
- Render offline: `./build/rjtest --warm 8 --out /tmp/frame.png --set "Colour By=Height" --set "Palette=Ember"`
  (`--warm T` feeds T seconds of the signal at 60 fps first; `--signal music|sweep|tone|clicks|band|chords|stereo|silence`,
  or `--wav PATH`; `--host-fft` feeds Resolume's 64 bins instead of a device)
- The Over: `./build/rjtest --over [--clip f.png | --clips DIR --clip-fps 20] --warm 6 --out /tmp/over.png`
  (a clip is scaled to `--size`, as a host scales it to the layer)
- List parameters: `./build/rjtest --list [--over]`
- Video frames (the fleet's format): `./build/rjtest [--over] --pipe [--wav f.wav] [--script cues] < clip.rgba > out.rgba`,
  or `--film N`; raw RGBA, top row first, 60 fps, a transport at `--bpm` (120).
- A WAV of the harness's music: `./build/rjtest --write-wav /tmp/music.wav 10`
- The looks in `docs/looks/`: `tools/looks.sh` (under a minute)
- The harness is `tools/rjtest/main.cpp` plus `tools/rjtest/parts/*.inc`, all
  tracked: a clean clone builds it.

## Verify
- Everything: `tools/verify.sh` (fresh universal Release build in `build-verify/`,
  oxbow probe and selftest with `RIDGELINE_NO_DEVICES=1`, every check at 640x360 and
  320x180, the software renderer, --set refusals, the pipe, the sweep, negatives,
  mutants, bench). `OXBOW=/path/to/oxbow` for the host probe.
- Analysis: `--offline --tone --law --silence --slice --average --sync --freeze`
- Picture and host: `--hidden --camera --state`
- The Over: `--mix0 --scan --paint`
- `--negative` (16 wrong models, all must fail), `--bench` (720p/1080p/4K)
- `python3 tools/sweep.py` (both plugins; `--no-context` to check the table)
- `tools/mutate.sh` (24 one-character mutants), `tools/glslc.sh` (13 shaders)
- `RJTEST_RENDERER=software ./build/rjtest --hidden` runs on Apple's software renderer.

## Notes
- No step of verification opens an audio device: the harness sets
  `RIDGELINE_NO_DEVICES=1` itself and feeds earshot through `feed()`; test audio is
  synthesised (`tools/rjtest/parts/audio.inc`), never recorded.
- Defaults are assigned before any `SetParamInfo` (the SDK pushes declared
  defaults into every instance). The Over's Height (0.3), Detail (128) differ from
  the source's (0.5, 256).
- Every rate is per second of wall time: the slicing runs on the host clock, never
  per frame; Fly Sway's period and Fade's τ are seconds.
- A device hop is placed at its window's centre and the terrain runs 64 ms behind the
  clock (half a 4096 window and two hops at 48 kHz) so every hop centred in a slice has
  arrived before the slice closes. The host-FFT path has no latency and weights each
  frame's bins by the share of the slice it covers.
- The harness feeds a frame's samples before the frame's SetTime: on the terrain's
  clock a hop lands 1/fps earlier than its sample index says (`--average` allows it).
- The camera basis is not a right-handed GL camera: x is frequency by definition
  (`Camera.h`). Tilt above 0.95 of its slider is Flat.
- The scan row is `texelFetch`ed at column (k (W − 1) + 511) / 1023; a Scan Row
  change only moves the rows opened after it.
- GitHub Actions: `ci.yml` and `release.yml` run on the public repo (a `v*` tag publishes
  the release). If it is ever made private, delete them first.
- `source/StoatworksAbout.h` and `ATTRIBUTIONS.md` are generated by stoatworks-backend's
  `sync-about.py` and `sync-attributions.py`: never edit them here.
- `docs/USER-GUIDE.md` is the user guide's only source; the site page and
  `docs/USER-GUIDE.pdf` are built from it (website `scripts/build_guides.py ridgeline`).
- No band, album or record-sleeve name anywhere, and no preset imitating a known
  artwork: the stacked-ridge plot is a general plotting style.

## Not done yet
- Never in Avenue, never on a live device or camera, never on a Windows GPU or with
  sound on Windows.
- Stereo split terrains, a lit 3-D surface mesh, MIDI, the browser demo (spec: not in
  0.1.0).

## Diagnostics
- `~/Library/Logs/ridgeline/ridgeline.YYYY-MM-DD.log` (Windows `%LOCALAPPDATA%\ridgeline\logs\`; or `RIDGELINE_LOG_DIR`): GL vendor,
  shader compile failures, device selection, slice-sync anchors.
