# AGENTS.md -- ridgeline

Read this before touching the analysis (`source/Spectrum.*`), the slicing in
`source/Ridgeline.cpp`, the camera (`source/Camera.*` and its GLSL twin), the terrain
shaders, or any check's bound. Every number here was measured by `rjtest` on this Mac
(Apple Silicon, Metal-backed OpenGL 4.1), at 640x360 and 320x180, unless it says
otherwise. Nothing here has been seen in Resolume.

## The model

### The grid

The spectrum lives on a fixed grid of K = 1024 points, log-spaced from 20 Hz to 20 kHz
(`spectrum::GridHz`, `GridPoint`): 9.966 octaves, 0.00974 octave a step. A ridge's
Detail points, between Low and High, are read from the grid by linear interpolation in
grid position (`audioGridPoint` in GLSL), so Low, High and Detail never re-run the
analysis. A history row is one slice's grid: `AudioHist`, RGBA32F, K wide and
kRows = 257 rows, a ring with `Head` the row being taken.

### From a device

earshot captures the device by name on its own thread and hands back a tap: the
capture resampled to the tap rate through a Kaiser sinc (cutoff 0.4 × the tap rate,
81 dB stopband, so a tone under 14 kHz at 48 kHz passes within 9e-5 of its amplitude).
The plugin reads the tap during `update()` and runs its own analysis
(`spectrum::Analyser`): a 4096-sample Hann window every 512 samples (a hop), zero-padded
to 8192. Each grid point's power is the larger of

- **peak**: the loudest padded bin near the point, its level refined by a parabola in
  log power through it and its neighbours (clamped to 1.5× the bin's own), scaled by
  4 / (Σw)² so a sine of amplitude A reads A² (−6.02 dB at A = 0.5); and
- **band**: the power of the bins the point's band covers, shared by overlap (Parseval),

so a tone reads its level and noise reads its band's power. A hop is placed in time at
its window's centre.

### From Resolume's FFT

With Audio Input None, the 64 bins of the FFGL 2 audio buffer are read with FFT Law
(Linear or Log layout, Magnitude or Power) through earshot's `HostAnalyser::binSpan` and
`share`: each bin's power, 16 m² for a magnitude m (a sine of 0.5 is m = 1/8 in Arena's
law), spread over the grid points inside its span; a point takes the larger of the
span mean and its band share. The level is whatever the host buffer says: uncalibrated
against a device.

### Slices

`progress` runs on the host clock: wall seconds over Slice, or (Slice Sync) the host's
beats over the period, re-anchored by an integer offset when the period changes, the
beat runs backwards or jumps more than 64 slices. A device's terrain is drawn at
`displayed` = PositionAt(clock − D) with **D = (2048 + 2·512) / tap rate = 64 ms at
48 kHz**: half a window and two hops, so every hop whose centre falls in a slice has
arrived before the slice is closed. Hops wait in `pending` with their time and are
taken once their time ≤ clock − D, each into the slice holding PositionAt(its time).
A slice's ridge is the **mean** of its hops. The host path has no latency: each
frame's bins go into [displayed, target), weighted by each slice's share.
`CloseTo` closes at most kRows slices a frame. Freeze clears `pending` and the record,
holds `progress = displayed` (so the release does not jump by D) and drops the sync
anchor.

### The camera

`source/Camera.h` in double, mirrored in GLSL. The world: the terrain is 2 wide (x is
frequency, −1 low to +1 high), 3 deep (z is age, 0 the newest), rising 0.6 × Height
(y). The camera sits above the front edge at Cam Height, tilted down by Tilt, and is
moved back so the front edge's centre projects to ndc y = −0.85 whatever the view;
the depression is clamped to 89°. Basis: forward f = (0, −sin θ, cos θ), up
u = (0, cos θ, sin θ), right r = x. **This is not a right-handed GL camera**: x is
frequency by definition and stays left-to-right on the screen; the handedness is
whatever that makes it. Fly Sway moves the camera's x by Sway × 2 × sin(2πt / 24 s).
**Flat** (Tilt ≥ 0.95 of its slider): ndc = (0.9 (x − sway), −0.85 + 1.1 z / 3 + 1.3 y),
orthographic, so a ridge's x is the same at every age and height.

### The draw

1. **Ground** into an RGBA16F target with two layers (the picture, and the lines'
   light for the glow).
2. **Terrain**: one `glDrawArraysInstanced( GL_TRIANGLES, 0, 12 (Points − 1),
   Ridges + 1 )`, instance 0 the oldest, premultiplied blending (ONE,
   ONE_MINUS_SRC_ALPHA). Per segment, two fill triangles down to the baseline in the
   ground's colour × Fill, then a line quad padded by half the width + 1 px; the line's
   fragment shader computes its distance to the segment and covers
   clamp(half + 0.5 − d, 0, 1) × min(1, 2 half). **Each line pixel is drawn by the one
   segment of the ridge nearest it** (the shader discards where the previous or next
   segment is nearer; a tie goes to the earlier): without that, the padded quads of
   neighbouring segments overlap at every joint and blend twice, and the line comes out
   dotted. The oldest ridge fades out over its last slice; Fade mixes a line into the
   ground as exp(−age / τ).
3. **Glow**: the lines' light, half resolution, a separable Gaussian of σ =
   max(0.75, 0.004 × height) half-res pixels, added × Glow.
4. **Composite** with grain (PCG, hashed on the frame); the Over's output is
   (1 − Mix) clip + Mix terrain, alpha the same way.

### The Over's scan

Each frame, the rows the frame opened (the one being taken and any that opened and
closed inside the frame) are written into `ClipHist` (RGBA32F, K × kRows): column k of
the clip's scan row is `texelFetch`ed at (k (W − 1) + 511) / 1023, stored with its
Rec. 709 luma. A closed row keeps what it read; a Scan Row change moves only the rows
read after it. The ridge's height under Clip Row is its own row's luma at each Detail
point; Colour By Clip takes its own row's colour at the nearest column.

## Decisions

- **The Over is `SW Ridge Over`.** The spec's `SW Ridgeline Over` is 17 characters;
  FFGL's name field holds 16 and is not null-terminated, so a host would read a
  truncation. Allan chose `SW Ridge Over` (2026-12-13) over the first build's
  `SW Ridgeline Ovr`, after coralline's `SW Coral Over`. The bundle,
  `Ridgeline Over.bundle`, keeps the longer name.
- **Smooth is a width, not a rate.** The spec calls it "a per-second attenuation across
  frequency (a Gaussian in octaves)"; there is nothing per second in smoothing a single
  ridge across frequency, so Smooth is the Gaussian's σ in octaves (0 to 1/3; 0.05).
- **Newest at the front, receding.** The spec has the newest ridge at the front and also
  "ridges come toward [the camera]"; both cannot hold. The newest is at the front, and
  between slices the terrain scrolls *away* (z = (ridge + phase) × spacing): the flight
  is the scroll, backwards.
- **Tilt's detent.** Tilt maps 5°–75° over the first 0.95 of the slider and is Flat
  above it, so 75° is reachable (`ParamFromTilt(75)` is 0.95 × 0.999999) and Flat is a
  distinct position, not the end of a range.
- **64 ms behind.** A device's picture runs D = 64 ms behind its sound, the price of
  every slice holding every hop centred in it. The host path has no latency.
- **The host path is uncalibrated.** Its level is Resolume's buffer read through FFT
  Law (Linear Mag assumed by default, as rubens). It is not matched to the device path.
- **The defaults, by looking** (`docs/looks/`): 96 ridges (64 looked a touch cleaner on
  the music but 96 holds 4.8 s, a bar and a half at 120 BPM), Slice 0.05 s, 30 Hz–12 kHz,
  Floor −80 dB, Height 0.5, Smooth 0.05 octave, Tilt 25°, Cam Height 1.1, FOV 50°, Fly
  Sway 0.02, Line Width 1.6 px, Fill 1, Glow 0.2, Colour By Line, Moon, Fade 8 s, Black.
  FOV 40 and Cam Height 1.0 cropped the front edge; Sway 0.06 swung the terrain off the
  frame's edge. **The Over** first defaulted to Colour By Clip at the source's Height
  and Detail; on the clip that piled into a dark wall (a clip row is far busier than a
  spectrum, and its luma lifts every point), so it is Colour By Line, Height 0.3, Detail
  128. Colour By Clip remains, one setting away.
- **The harness scales a clip to the layer** (`--size`), bilinear, as a host scales a
  clip to its layer; without `--size` the output takes the clip's size.
- **Test audio is synthesised only** (`tools/rjtest/parts/audio.inc`): a 112 BPM
  pattern of kick, snare, hats, bass and chords, a sweep, clicks, band noise, a stereo
  pair; `--write-wav` writes it out, `--wav` reads one back.

## Traps hit here

- **Dotted lines.** Each segment's line quad is padded past its ends, so at every joint
  two quads cover the same pixels and premultiplied blending composites the line over
  itself: regular dark specks where coverage summed past 1 and the ground showed between.
  Glow was not the cause (the specks were there at Glow 0). Fixed by nearest-segment
  ownership in the fragment shader.
- **A check that could not see.** `--hidden` first put the far ridge 8 ridges behind the
  near one; the bisection for "halfway up the near silhouette" bottomed out at height 0,
  so the far line sat 8 px under the near one's top. A silhouette whose lower-left half
  was missing (a mutant) still passed. It now uses the ridge directly behind, requires
  0.05 < height < 0.95, and measures the margin to the nearer edge.
- **A rounding mutant that is not one.** (k (W − 1) + 511) / 1023 and + 512 differ only
  where k (W − 1) ≡ 511 (mod 1023); at W = 640 (gcd 3) and 320 (gcd 11) that never
  happens. The scan's mutant changes the scale instead; `--scan` gives every column its
  own blue, so a neighbouring column cannot pass for the right one.
- **The hop's time was untested.** Adding a hop's age instead of subtracting it moved
  each hop ~20 ms and every check passed. `--average` now runs a mirror analyser (the
  plugin's own class) on the feed and requires each of 13 slices of 0.02 s across an
  onset to be the mean of the hops centred in it.
- **The harness feeds a frame's samples before the frame.** On the terrain's clock a hop
  lands 1/fps earlier than its sample index says; `--average`'s share is 0.5 + 1/fps,
  confirmed at 30, 60 and 144 fps (0.095, 0.047, 0.056 dB off, all inside the bound).
- **Tilt 75 was Flat.** Before the detent, the slider's top was both 75° and Flat.
- **Apple logs a sampler bound to texture 0** as "unloadable" even when the shader
  never reads it (the probe's point texture in mode 0). It binds a real texture now.
- **`--clips` overrode `--size`**, so the first clip looks came out at 256x144. Clips
  are scaled to `--size` now.
- **zsh does not word-split `$VAR`**: a harness argument list kept in a variable must be
  an array (`"${ARGS[@]}"`).
- **A short warm-up draws the empty history.** With fewer seconds fed than the terrain
  holds, the back ridges are zero-height lines at the baseline, which at 1280x720 read
  as a solid band in the palette's floor colour. The looks warm up longer than
  Ridges × Slice.

## Verified (by the harness, on this Mac's GPU, both rasters 640x360 and 320x180)

- `--offline` (no GL): every name ≤ 16 characters (the Over's longest, 16); every
  mapping to its value and back within 4e-6 (measured 0); Ridges and Detail whole
  numbers; Tilt 5°–75° under the detent, Flat at its top; one window of a 997.65 Hz
  sine of 0.5 reads −6.02 dB at its own grid point, 0.0047 dB off (bound 0.0138, the
  parabola's alone); a window of zeros reads exactly 0; each FFT Law reads −6.02060 dB;
  the front edge's centre at ndc (0, −0.85) for every Tilt and FOV under the overhead
  limit, worst 4.4e-16.
- `--tone`: sines of 0.5 at 99.76, 997.65 and 6012.23 Hz (grid points 238, 579, 845)
  from a device feed. Loudest at their own grid point; level 0.00006, 0.0050 and 0.00087
  dB off. **Bound 0.0146 dB**: the parabola's worst on the Hann lobe, evaluated exactly
  in the harness (0.0138), + the tap's ripple (9e-5: 0.0008 dB) + the negative-frequency
  image's sidelobe + float storage. Drawn heights (the probe) within 3.4e-6, 4.95e-6 and
  1.28e-5 of the grid read in double (bounds 6.0e-5, 4.4e-5, 1.2e-4: float rounding of
  the interpolation and the dB map at each point). Drawn peaks 0.0023, 0.0042 and
  0.0017 octave from the tone (bound one Detail step, 0.0195 octave).
- `--law`: Resolume's buffer with one bin of a sine of 0.5 in each law: −6.02060 dB
  (bound 1e-4, float), plateaus of 59 grid points (Linear, bin 2, [750, 1125) Hz) and 16
  (Log, bin 35, [966, 1079) Hz), every point inside its bin. End to end through the
  harness's stand-in for the host's FFT (a Hann DFT of 1024 samples at the bin centres,
  magnitude / 4): a sine at 937.5 Hz drawn in bin 2 at height 0.924743, as expected.
- `--silence`: 2 s of zeros from a device: 0 nonzero powers of 263168, the picture
  equal to a terrain of zeros, bit for bit.
- `--slice`: a click every 0.5 s at Slice 0.1 s lands 5 ridges apart, 8 clicks, at 60,
  118 and 144 fps; the terrain's position is (t − 64 ms) / Slice within 1e-6 at each.
- `--average`: Slice 1 s, a sine from t = 1.5 s: [0, 1) exactly 0; [2, 3) −6.0156 dB;
  [1, 2) −3.0059 dB under a full one against −2.9373 expected (share 0.5085), error
  0.069 dB, **bound 0.448 dB**: four hops straddle the onset on each side and a slice's
  count is whole, five hops of the tone's 46. Hop by hop at Slice 0.02 s: 13 slices
  across the onset each the mean of the mirror's hops centred in it, worst 7.6e-5 of the
  power (bound 1.9e-4: the tap's ripple twice, as power, + float).
- `--sync`: Slice Sync 1/4 beat on a 100 BPM transport for 6 s: 39 slices at 60, 118
  and 144 fps, 0 of 320, 704 and 856 frames off the beat grid; no transport, 1/2 beat:
  15 slices in 3.98 s at its own 120 BPM.
- `--freeze`: under loud music, 0 of 60 frozen frames differ from the first (source and
  Over); released, 9 slices in 0.5 s (10 ± 1).
- `--hidden`: ridge 3 (red) at height 0.368, halfway up ridge 2 (green, full height),
  62.8 px (31.4 px) from its nearer edge: 0 red pixels with Fill 1; with Fill 0, 424 of
  423 columns (212 of 211).
- `--camera`: 315 terrain points (279 at the steepest) read back through the probe
  against `Camera.h` in double at Tilt 25/FOV 40/Height 1.0, 5/15/0.15, 74/100/2.5 and
  45/70/0.4: worst 1.99e-7, 1.84e-6, 7.3e-8, 2.11e-6 ndc (bounds 1.35e-5, 6.7e-5,
  3.6e-6, 7.9e-5: 32 float roundings of the terms' magnitudes). Flat: 5.96e-8 (bound
  7.5e-6), x the same at every depth and height. A one-point spike at 0 dB on the
  front ridge: its topmost lit pixel 0.19/0.14 px (0.16/0.18 px) from the apex's
  projection (bound 1.5 px: half a line and a pixel of rounding).
- `--state`: after 3 frames with Glow and Grain, the host's viewport, program,
  framebuffer, vertex array, clear and blend colours, blend, unpack alignment and texture
  units come back as they went in, no GL error, both plugins; a resize from 640x360 to
  320x180 mid-run (frozen across it) keeps all 18 ridges.
- `--mix0`: Mix 0, Grain 0.5, Glow 0.5, the music on: every pixel and alpha the clip,
  worst 0, for 2 Composites × 3 Backgrounds × 3 Signals at both rasters (36 cases).
- `--scan`: the portrait moving, every column a distinct blue, Signal Clip Row, Scan Row
  0.5 then 0.2 at frame 60: 30 rows written over 29 slices, 0 differ from the clip's row
  as read (rgb exact), luma within 6e-8 (4 half-ULPs); 7680 drawn heights each its own
  ridge's row's luma within 6e-6 (bound 3e-4 of the step + 1e-6).
- `--paint`: Colour By Clip: 7680 points, 0 not the clip's pixel exactly.
- `--negative`: 16 wrong models, each fails its check. In the plugin (test flags):
  slices by frame count (`--slice`), Detail points spaced linearly in Hz (`--tone`), a
  ridge its slice's last hop (`--average`), ridges drawn front to back (`--hidden`),
  every FFT Law read as Linear Mag (`--law`), a 1e-10 dither on every power
  (`--silence`), the scroll running on under Freeze (`--freeze`), Slice Sync deaf to the
  host (`--sync`), the scan row read filtered and every ridge drawn or coloured from
  the row being read now (`--scan` and `--paint`, two each). In the expectations:
  the clip 1/4096 brighter (`--mix0`), one slice more (`--sync`), every level 0.05 dB
  higher (`--tone`), a Field of View 0.1% wider (`--camera`).
- `tools/mutate.sh`: 24 one-character mutants (12 GLSL, 12 C++), each caught by the
  check named beside it.
- `tools/sweep.py`: 26 parameters of the source and 30 of the Over, each swept over 0,
  0.137, 0.611 and 1 (an option over its elements), in a frozen context: 320x180, 3 s of
  the music at 60 fps, a 120 BPM transport, the base rendered twice and identical (noise
  floor 0). All live.

### The sweep's context table

With the table emptied (`--no-context`), exactly these go dead, and the table names
exactly these:

| control | why | its context |
| --- | --- | --- |
| Channel (both) | the music is the same in both channels | `--signal stereo`: 300 Hz left, 3 kHz right |
| FFT Law (both) | it acts only on Resolume's FFT | `--host-fft`: the music's 64 bins |
| Gain, Low, High, Floor, Smooth (Over) | they act on the spectrum; the Over's default Signal is the clip's row | Signal Audio |

Always on in the base, so needing no entry: the music (every audio control needs
sound), the transport (Slice Sync), Glow (0.2), Colour By Line (Palette and Hue are
overridden only by Colour By Clip, not a default).

### Software renderer

`RJTEST_RENDERER=software`, the same checks, all passing (times on this Mac):
silence 55 s, freeze 68 s, hidden 1 s, camera 3 s, state 16 s, mix0 72 s, scan 28 s,
paint 29 s. tone, law, slice, average and sync measure the analysis on the CPU and are
left to the GPU run.

### Cost

`rjtest --bench`, glFinish both sides, 60 frames at 60 fps after 2 s of the music,
ms a frame (Detail 512 except the defaults rows). The defaults sit well inside the
8.3 ms of a 120 fps frame at 1080p.

| row | 720p | 1080p | 4K |
| --- | --- | --- | --- |
| source, the defaults | 1.21 | 1.63 | 2.02 |
| source, 64 ridges | 1.52 | 1.69 | 2.25 |
| source, 128 ridges | 1.80 | 1.50 | 2.68 |
| source, 256 ridges | 2.69 | 1.57 | 3.75 |
| source, 256, Glow 1, Smooth 1 | 2.22 | 1.55 | 3.26 |
| source, 256, Line Width 6 | 2.27 | 1.78 | 5.07 |
| Over, the defaults | 1.68 | 1.67 | 2.32 |
| Over, 256, Composite Over | 1.53 | 2.30 | 4.01 |

The rows are noisy at the 0.5 ms level (720p is sometimes slower than 1080p): the
GPU's clock ramps, and a frame this cheap is mostly fixed overhead.

## Assumed, not verified

- Resolume's FFT buffer: 64 bins, Linear Mag by default, a sine of 0.5 read as 1/8.
  That is earshot's measured law (rubens). In Arena 7.29.0 the four laws give four
  different terrains, but which one matches Arena's buffer was not measured.
- A real capture device: only `feed()` was driven. The device menu, Rescan Inputs and
  the microphone permission are rubens' code, untested in this repo.
- Arena's clock: observed once in Arena 7.29.0 on macOS. Slice and Slice Sync bands were
  exact at 0.05 s, 0.1 s, 1/4 and 1 Beat at 120 BPM and 1/4 Beat at 60 BPM (README, Status).
- **Windows** compiles in release.yml (windows-2022, MSVC, GLEW from vcpkg; first time
  clean, no warnings, 2026-12-14); the CMake's WIN32 branch is eddy's. The shipped DLLs
  passed plugin-bench's Arena gate (`arena/gate.sh ridgeline v0.1.0`, expect file
  `arena/expect/ridgeline.json`) on win-lab, 2026-12-14: 15 passed, 0 failed, 4 skipped,
  in Arena 7.27.1 on Mesa llvmpipe with no sound device; a Windows GPU, Windows timing and
  sound on Windows are still assumed.

## Would this hold on another rasteriser, at another raster?

- Every check runs at 640x360 and 320x180 on the GPU, and every check that draws
  (silence, freeze, hidden, camera, state, mix0, scan, paint) also passes on Apple's
  software renderer. The analysis checks (tone's level, law, slice, average, sync) are
  CPU-side.
- Nothing the checks hold depends on texture filtering: history and clip rows are
  `texelFetch`ed and interpolated in the shader, so the bounds are float-rounding bounds
  derived from the values involved, not this GPU's behaviour.
- The line's coverage is analytic (distance to the segment), not the rasteriser's line
  rules; `--hidden` and the spike's apex allow a pixel of rounding and half a line, and
  the hidden check's margin is required to exceed half a line + 2 px at both rasters.
- What another rasteriser may change: the exact pixels a fill triangle's edge covers
  (top-left rule), which can move an antialiased line edge by a pixel where it meets
  a silhouette; and the glow's half-resolution rounding at odd sizes. Neither is
  measured by a check that holds exact pixels.
