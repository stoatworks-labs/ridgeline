# ridgeline

> **AI-assisted project.** This codebase was created with [Claude](https://claude.com/claude-code)
> (Anthropic), directed and reviewed by a human author. It has run once in **Resolume
> Arena 7.29.0 on macOS**, never in Avenue. On Windows, in Arena 7.27.1 on software
> rendering (the fleet's gate, on the release's own x64 DLLs), both plugins load, register
> and render, every control as declared (see [Status](#status)).
> Everything below is measured by an offline harness, `rjtest`, that drives the real
> plugin class through the same `ProcessOpenGL` a host calls, in a headless GL context on
> a synthetic clock, fed synthesised sound through earshot's `feed()` (no audio device is
> ever opened), at 640x360 and 320x180 on this Mac's GPU and on Apple's software
> renderer, and by a host-shaped loader (oxbow) that reads both registrations back the
> way a host does and renders through them. `rjtest --tone` holds a sine's drawn peak to
> its frequency and its height to its level; `--average` requires each ridge to be the
> mean of the analysis hops centred in its slice; `--slice` and `--sync` require the same
> terrain at 60, 118 and 144 fps; `--hidden` counts the far ridge's pixels inside the near
> one's silhouette (0 with Fill, all of them without); `--camera` holds the drawn terrain
> to a double-precision projection. `rjtest --negative` re-runs the checks against
> deliberately wrong models and fails if any of them *passes*; `tools/mutate.sh` changes
> one character of the shipped code at a time and fails if no check notices. A control
> sweep fails if any parameter of either plugin does nothing.

An audio waterfall drawn as a landscape, for Resolume Arena/Avenue, as two FFGL plugins
from one core: **SW Ridgeline**, a source, and **SW Ridge Over**, an effect that can
read a scan line of the clip as its signal.

![White ridge lines on black receding into the distance: each line one twentieth of a second of a synthetic drum-and-bass pattern, low frequencies on the left rising in rounded humps, quieter flat stretches on the right](docs/looks/defaults.png)

<sub>SW Ridgeline at its defaults, 8 s into the harness's synthetic music (112 BPM: kick,
snare, hats, a bass line and chords, made in code). Rendered by the plugin's offline
harness (`rjtest`), not captured from Resolume.</sub>

<!-- downloads:start -->

## Download

**[v0.1.0](https://github.com/stoatworks-labs/ridgeline/releases/tag/v0.1.0)** — prebuilt for macOS and Windows. Pick your platform:

<details>
<summary><b>macOS</b> — Universal (Apple Silicon + Intel)</summary>

| Build | Download | Size |
| --- | --- | --- |
| Universal (Apple Silicon + Intel) · .dmg disk image | [`ridgeline-0.1.0-macos-universal.dmg`](https://github.com/stoatworks-labs/ridgeline/releases/download/v0.1.0/ridgeline-0.1.0-macos-universal.dmg) | 1.2 MB |
| Universal (Apple Silicon + Intel) · .zip archive | [`ridgeline-macos-universal.zip`](https://github.com/stoatworks-labs/ridgeline/releases/latest/download/ridgeline-macos-universal.zip) | 1.1 MB |

</details>

<details>
<summary><b>Windows</b> — x64</summary>

| Build | Download | Size |
| --- | --- | --- |
| x64 · .exe installer | [`ridgeline-0.1.0-windows-x86_64-setup.exe`](https://github.com/stoatworks-labs/ridgeline/releases/download/v0.1.0/ridgeline-0.1.0-windows-x86_64-setup.exe) | 380 KB |
| x64 · .zip archive | [`ridgeline-windows-x86_64.zip`](https://github.com/stoatworks-labs/ridgeline/releases/latest/download/ridgeline-windows-x86_64.zip) | 510 KB |

</details>

All builds, checksums and release notes: [github.com/stoatworks-labs/ridgeline/releases](https://github.com/stoatworks-labs/ridgeline/releases).

macOS builds are signed and notarised and open normally. The Windows builds are unsigned, so SmartScreen warns once.

<!-- downloads:end -->

## Video

> **Photosensitivity warning:** at some settings these plugins can flash with the music.
> Measured frame by frame, nothing in the video goes over three flashes a second.

[![Ridgeline: sound drawn as a landscape of ridges, for Resolume](docs/video-thumb.png)](https://www.youtube.com/watch?v=BIOAfxG-UqQ)

## The one idea

**A spectrogram drawn as a landscape.** Every slice of time (Slice, 0.05 s by default,
wall time, never per frame) the sound's power spectrum, on a log-frequency axis from Low
to High, becomes one ridge: a line across the frame whose height is the level in dB above
Floor. Ridges recede by age, the newest at the front, and between slices the terrain
scrolls toward the camera by the fraction of a slice elapsed, so it moves the same at any
frame rate. Each ridge is a filled silhouette in the ground's colour with an antialiased
edge, and the ridges are drawn oldest first in one instanced draw: **a near ridge hides
the far ones behind it by painter's order**, with no depth test.

- **A ridge is the mean of its slice**, not the last frame: from a device, the mean of
  every analysis hop (a 4096-sample Hann window every 512 samples) whose window is
  centred in the slice; from Resolume's FFT, every frame's bins weighted by the share of
  the slice the frame covers.
- **The spectrum** is held on a fixed grid of 1024 log-spaced points from 20 Hz to
  20 kHz: each point the larger of the loudest bin's parabola-interpolated peak and the
  power of the bins its band covers, so a pure tone reads its level and noise reads its
  band's power. Smooth blurs it across frequency with a Gaussian in octaves; Detail
  points between Low and High are read from it.
- **The camera** stands above the terrain's front edge, looking back over it (Tilt, Cam
  Height, Field of View), placed so the front edge sits at the same height on the screen
  whatever the view; Fly Sway drifts it side to side, once every 24 s. The terrain's own
  scroll is the flight. The top of Tilt (above 0.95 of the slider) is **Flat**: the
  classic stacked plot, orthographic.

### The Over

**SW Ridge Over** draws the same terrain over a clip, and the clip can be the
signal: with **Signal Clip Row** (its default) each slice reads one row of the clip
(Scan Row, the middle by default) across the picture, and the ridge's height is the
row's luma (Rec. 709). Over time the terrain becomes a slit-scan landscape of the clip:
someone walking through the scan line is drawn as a moving range of hills. Signal
**Audio** draws the spectrum instead, **Both** the higher of the two.

Each slice stores the row it read, its colours and luma, exactly (`texelFetch`, never
filtered), at the moment the slice was taken: **Colour By Clip** paints each ridge in
the colours of its own row. A Scan Row change moves only the rows read after it.
**Composite** Over lays the terrain on the clip (the silhouettes are the clip itself);
Terrain Only draws it on the Background. **Mix 0 returns the clip bit for bit.**

The Over's defaults differ from the source's in two places, chosen by looking: Height
0.3 and Detail 128 (against 0.5 and 256), because a clip's row is far busier than a
spectrum, and at the source's settings it piles into a wall
([over-clip-source-shape](docs/looks/over-clip-source-shape.png) against
[over-clip](docs/looks/over-clip.png)).

### Name

The Over registers as **SW Ridge Over**: `SW Ridgeline Over` would be 17 characters and
FFGL's name field holds 16 (coralline's Over is `SW Coral Over` for the same reason). The bundle keeps the longer name, `Ridgeline Over.bundle`.

## Looks

All rendered by `tools/looks.sh` with the harness, at 1280x720, from the settings listed
there; every image was looked at. The source's are fed the harness's synthetic music.

| | |
| --- | --- |
| ![defaults](docs/looks/defaults.png) | ![sweep](docs/looks/sweep.png) |
| **defaults**: 96 ridges, 0.05 s, 30 Hz–12 kHz, white on black | **sweep**: a sine sweeping 30 Hz to 12 kHz over 8 s; the newest at the front, near the top of the range |
| ![flat](docs/looks/flat.png) | ![glow](docs/looks/glow.png) |
| **flat**: Tilt at its top, the stacked plot | **glow**: Glow 1, Colour By Height, Ember |
| ![fill-1](docs/looks/fill-1.png) | ![fill-0](docs/looks/fill-0.png) |
| **Fill 1**: near ridges hide far ones | **Fill 0**: the wireframe, every ridge showing |
| ![colour-height](docs/looks/colour-height.png) | ![colour-frequency](docs/looks/colour-frequency.png) |
| **Colour By Height**, Ember | **Colour By Frequency**, Neon |
| ![colour-age](docs/looks/colour-age.png) | ![colour-clip](docs/looks/colour-clip.png) |
| **Colour By Age**, Ice | **Colour By Clip** (the Over, Signal Audio, on the portrait) |
| ![ground-paper](docs/looks/ground-paper.png) | ![ground-gradient](docs/looks/ground-gradient.png) |
| **Paper** (the lines are ink) | **Gradient**, Verdigris |

Black ground: [ground-black](docs/looks/ground-black.png) (the defaults).

The Over, Signal Clip Row, on the harness's synthetic portrait (made in code), then on
1.5 s of Resolume's own `Shop74/NoHopeJustFear_44.mov` (from 1 s in, 20 fps, 256x144,
extracted with ffmpeg into [docs/clips/NoHopeJustFear_44/](docs/clips/NoHopeJustFear_44/);
the harness scales it to the layer):

| | |
| --- | --- |
| ![over-portrait-input](docs/looks/over-portrait-input.png) | ![over-portrait](docs/looks/over-portrait.png) |
| the portrait | **its middle row as terrain** (defaults) |
| ![over-clip-input](docs/looks/over-clip-input.png) | ![over-clip](docs/looks/over-clip.png) |
| the clip | **its middle row as terrain** (defaults) |
| ![over-clip-colour](docs/looks/over-clip-colour.png) | ![over-clip-over](docs/looks/over-clip-over.png) |
| **Colour By Clip** | **Composite Over**, Mix 0.9 |

Also [over-portrait-over](docs/looks/over-portrait-over.png) (Composite Over on the
portrait) and [over-clip-source-shape](docs/looks/over-clip-source-shape.png) (the
source's Height and Detail on the clip).

## Controls

Every control is 0..1 to the host; the ranges below are what it maps to.

- **Audio:** Audio Input (*None (host FFT)*, *System default*, then devices by name, spare
  *(none)* slots; None), Rescan Inputs (event), Channel (*L+R, Left, Right*; L+R), FFT Law
  (*Linear Mag, Linear Power, Log Mag, Log Power*: the law Resolume's FFT buffer is
  assumed to have; Linear Mag), Gain (−24 to +36 dB; 0 dB).
- **Terrain:** Ridges (16–256, geometric; 96), Slice (0.02–1 s, geometric; 0.05 s), Slice
  Sync (*Off, 1/16, 1/8, 1/4, 1/2, 1 Beat*; Off), Detail (64–512 points a ridge,
  geometric; 256, the Over 128), Low (20–500 Hz, geometric; 30 Hz), High (1–20 kHz,
  geometric; 12 kHz), Floor (−120 to −24 dB; −80 dB, the level drawn at height 0;
  0 dBFS is the top), Height (0–1 of the terrain's full rise, 0.3 of its width; 0.5, the Over 0.3), Smooth
  (0–1/3 octave, the Gaussian's σ; 0.05 octave), Freeze (toggle: no new slices, no
  scroll, the terrain held; off).
- **Camera:** Tilt (5–75°, then Flat at the top of the slider; 25°), Cam Height (0.15–2.5
  in the terrain's units, which is 2 wide and 3 deep, geometric; 1.1), Field of View (15–100°; 50°), Fly Sway (0–0.4 widths,
  a 24 s period; 0.02).
- **Draw:** Line Width (0.5–6 px of a 1080-line frame, scaled to the raster, geometric;
  1.6), Fill (the silhouette's opacity: 1 hides what is behind, 0 is the wireframe; 1),
  Glow (0–1; 0.2), Colour By (*Line, Height, Frequency, Age*; the Over adds *Clip*; Line),
  Palette (*Moon, Ember, Ice, Verdigris, Neon*; Moon), Hue (0–360°; 0), Fade (Off, then
  a time constant from 30 s down to 0.5 s, geometric: a ridge's line fades into the
  ground as exp(−age/τ); 8 s), Background (*Black, Paper, Gradient*; Black), Grain (0–1; 0).
- **Clip** (the Over only): Signal (*Audio, Clip Row, Both*; Clip Row), Scan Row (0 is
  the top row, 1 the bottom; 0.5), Composite (*Over, Terrain Only*; Terrain Only), Mix (0
  is the clip exactly; 1).

Some controls act only in a context, by design: the audio controls need sound (Gain,
Low, High, Floor and Smooth act on the spectrum, so in the Over they need Signal Audio or
Both); Channel needs a stereo source; FFT Law needs Resolume's FFT as the source (Audio
Input None); Slice Sync needs a transport for the host's beats (without one it keeps its
own 120 BPM); Palette and Hue are overridden by Colour By Clip; Mix shows only below 1.

## Audio

As rubens and marbling, on the earshot snapshot `02306da` (`external/earshot/`, never
edited):

- **A device** (Audio Input): earshot captures it by name and hands the plugin a
  resampled tap; the plugin runs its own analysis on it (the Hann 4096 window, a hop of
  512, an 8192-point FFT) and runs the terrain **64 ms behind the clock** (half a
  window and two hops at 48 kHz), so every hop centred in a slice has arrived before the
  slice closes. The picture is late by that much against the sound.
- **No device** (None, the default): Resolume's FFT parameter (the FFGL 2 buffer, 64
  bins), each bin's power shared onto the grid points its band covers (earshot's
  host-bin geometry), FFT Law the assumed law. No latency is added. The level is
  uncalibrated: it is whatever Resolume's buffer says, read through the law.
- **Silence** is a flat ridge at the floor, exactly.

A composition remembers the device by name: a missing device is shown as missing, never
swapped for the default. On macOS a host refused the microphone gets silence, not an
error: if the terrain lies flat, check System Settings → Privacy & Security → Microphone.

## Status

**v0.1.0, 2026-12-13, and honestly early.** Run once in Resolume Arena 7.29.0 on macOS
(below); never loaded in Avenue, never fed a live device or a camera. On Windows, the
release's own x64 DLLs pass the fleet's Arena gate in Arena 7.27.1 with software rendering
(below); nothing was timed on Windows, and no sound reached it. A host-shaped loader (oxbow) reads both
plugins' names, ids and types from the universal bundles and renders through them, with
`RIDGELINE_NO_DEVICES=1`. Everything below was measured on macOS (Apple Silicon,
Metal-backed OpenGL 4.1) at 640x360 and 320x180, on the GPU and again on Apple's software
renderer; the derivations and every number are in [AGENTS.md](AGENTS.md).

| Check | Measured |
| --- | --- |
| `--offline` | names ≤ 16 characters (the longest 16); every mapping back and forth to 0 of 4e-6; one window of a 997.65 Hz sine 0.0047 dB off (bound 0.0138); the four laws −6.02060 dB; the camera's front edge to 4.4e-16 |
| `--tone` | sines at 99.76, 997.65 and 6012.23 Hz: level 0.00006, 0.0050 and 0.00087 dB off (bound 0.0146); drawn heights within 3.4e-6, 5.0e-6 and 1.3e-5 of the grid's (bounds 6.0e-5 to 1.2e-4); drawn peaks 0.0023, 0.0042 and 0.0017 octave off (bound one Detail step, 0.0195) |
| `--law` | each FFT Law reads a sine of 0.5 at −6.02060 dB, its plateau inside its bin; a sine through the host feed drawn in its bin at its height to 1e-4 |
| `--silence` | zeros from a device: 0 of 263168 powers nonzero, the picture a terrain of zeros, both rasters |
| `--slice` | clicks every 0.5 s at Slice 0.1 s land 5 ridges apart at 60, 118 and 144 fps; the scroll is (t − 64 ms)/Slice to 1e-6 |
| `--average` | a tone from halfway through a 1 s slice reads −3.006 dB against −2.937 (bound 0.448); at Slice 0.02 s, 13 slices across the onset each the mean of its hops to 7.6e-5 of the power (bound 1.9e-4) |
| `--sync` | 1/4 beat at 100 BPM: 39 slices in 6 s, 0 frames off the beat grid at 60, 118 and 144 fps; with no transport, its own 120 BPM |
| `--freeze` | 0 of 60 frozen frames differ (source and Over) under loud music; on release 9 slices in 0.5 s |
| `--hidden` | far ridge at 0.368 height inside a full one: 0 of its pixels show with Fill 1, all 424 columns (212 at 320x180) with Fill 0 |
| `--camera` | 315 terrain points at four views within 2.1e-6 ndc of the double projection (bounds 3.6e-6 to 7.9e-5); Flat within 6e-8, x the same at every depth and height; a spike's apex within 0.19 px |
| `--state` | the host's GL state comes back as it went in, both plugins; a resize mid-run keeps the history |
| `--mix0` | Mix 0 is the clip in every pixel and alpha: 2 Composites × 3 Backgrounds × 3 Signals × 2 rasters, worst 0 |
| `--scan` | 30 rows over 29 slices, a Scan Row change among them: 0 differ from the clip's row; 7680 drawn heights each its own ridge's row's luma to 6e-6 |
| `--paint` | Colour By Clip: 7680 points, 0 not the clip's pixel exactly, both rasters |
| `--negative` | 16 wrong models, all caught |
| `tools/mutate.sh` | 24 one-character mutants, all caught |
| `tools/sweep.py` | 26 + 30 parameters, all live |
| `--bench` | the defaults: 1.21 / 1.63 / 2.02 ms a frame at 720p / 1080p / 4K (the Over 1.68 / 1.67 / 2.32); 256 ridges at Detail 512: 1.57 ms at 1080p, 3.75 at 4K; the worst row, Line Width 6 at 4K, 5.07 ms |

### In Resolume Arena 7.27.1, on Windows (2026-12-14)

The v0.1.0 release's own x64 DLLs (`ridgeline-windows-x86_64.zip`, built by release.yml on
windows-2022 with MSVC), through the fleet's Arena gate (plugin-bench's arenaprobe, on a
Windows VM with Mesa llvmpipe software rendering and no sound device, 320x240 grabs): 15
checks passed, none failed, four skipped. Both plugins load and register as RJ01 source
and RJ02 effect; all 34 and 39 controls (Arena's count, with its Audio routing and, on the
Over, Opacity) arrive with the declared name, order, type, range and default; both render.
With no sound the source is a flat terrain and the Over draws the still clip's row, so
every picture control was judged on the frozen terrain (Freeze on, Fly Sway 0, Grain 0):
13 of the source's and 20 of the Over's move the picture; Hue (both) and Scan Row (the
Over) read inconclusive against it, not dead. Skipped: the controls that shape the sound
(12 on the source, 9 on the Over: the gate has no sound), and Rescan Inputs, Slice and
Slice Sync (an event, and two controls that act only on ridges taken after a change, which
a frozen picture never takes; Arena on macOS measured both, below). Arena's log stays
clean and Arena survives the run. Nothing on a Windows GPU, and nothing was timed. The
first run of the gate lost Arena's REST connection under a heavily loaded VM host; the
second, unchanged, passed.

### In Resolume Arena 7.29.0, on macOS (2026-12-13)

Both plugins from commit `85298db` (universal bundles, signed ad hoc), driven over Arena's
REST API in a new composition of their own, read off the composition monitor at 1920x1080:

- **Registration:** SW Ridgeline shows its 32 controls and SW Ridge Over its 36 (33 and 37
  in the release, which adds the User guide button), plus
  Arena's own (Audio; the Over's Opacity), every default the harness's. Arena's log has no
  warning or error from either.
- **Silence:** with nothing playing, the source draws the flat terrain, the same as the
  harness's silent frame by eye.
- **Resolume's sound analysis moves it:** with Arena's `Beat 001.wav` playing on another
  layer and Audio on Composition, ridges rise along the low half of the spectrum. On Audio
  Local (the source's own clip, which has no sound) it stays flat. FFT Law changes the
  terrain while it runs: the median skyline moves 30 to 40 px between laws, against 6 px
  between two runs of the same law.
- **Freeze:** 0 pixels change over 2 s with the loop playing, source and Over alike.
- **Slice and Slice Sync, exact:** on a clip that flips black and white every second, the
  Over's bands repeat every 248 px at Slice 0.05 s, and every 124 px at 0.1 s
  (expected 124). At 120 BPM, 1/4 Beat gives 99 px (expected 99) and 1 Beat 25 px
  (expected 25). At 60 BPM, 1/4 Beat gives 50 px (expected 50), and ridges drawn before
  the tempo change keep their spacing. On the running source, a frame changes 4.7 on
  average in 0.25 s at Slice 1 s, against 20.0 at 0.05 s.
- **The Over:**
  - Mix 0 is the clip exactly: 0 of 2,073,600 pixels differ from the bypassed effect.
  - Colour By Clip on a red, green and blue card colours each third its own colour, and
    green (the brightest by luma) stands tallest, then red, then blue.
  - Scan Row 0.25 on a card whose top half is white raises the terrain 51 px above Scan
    Row 0.75.
  - A clip opened with Arena's Resize *Original* reaches the effect unscaled in the
    middle of the frame, so only that part of the row rises. With *Fit* the whole row
    rises.
- **Every control in context:** on a frozen terrain, 21 of the source's controls and 18
  of the Over's change the picture. Gain, Low, High, Floor, Smooth and Signal change the
  Over's too on Signal Audio. That leaves the ones the context table names: Slice and
  Slice Sync (measured above), FFT Law (it acts as sound arrives, measured above) and
  Channel. Channel needs a stereo device, and none was opened.
- Arena's preferences and compositions were byte-identical afterwards.

Not tested in Arena: a capture device (Audio Input, Rescan Inputs, Channel) and the
microphone prompt; Avenue; Windows.

### Not in 0.1.0

- Stereo split terrains, a lit 3-D surface mesh, MIDI, the browser demo.

## Build

C++17 + GLSL 4.10, CMake, FFGL 2.1 (SDK vendored as a submodule pinned at `b1afaf9`).
macOS builds are universal (arm64 + x86_64); Windows needs GLEW via vcpkg.

    git clone --recursive <this repo>
    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build
    cmake --install build          # both bundles into Resolume's Extra Effects

## Building and testing

    cmake -B build -DCMAKE_BUILD_TYPE=Release -DRIDGELINE_BUILD_TOOLS=ON && cmake --build build
    ./build/rjtest --out /tmp/frame.png                  the source at its defaults, 6 s of music in
    ./build/rjtest --warm 8 --signal sweep --out s.png   ... on a sine sweep (or --wav f.wav)
    ./build/rjtest --host-fft --out h.png                ... through Resolume's FFT instead of a device
    ./build/rjtest --over --out /tmp/over.png            the Over, on the harness's portrait
    ./build/rjtest --over --clips DIR --clip-fps 20 --out o.png   ... on a folder of PNG frames
    ./build/rjtest --list [--over]                       every control, kind and default
    ./build/rjtest --offline                             names, mappings, one window, the laws, the camera (no GL)
    ./build/rjtest --tone --law --silence --slice --average --sync --freeze
    ./build/rjtest --hidden --camera --state
    ./build/rjtest --mix0 --scan --paint                 the Over
    ./build/rjtest --negative                            the checks, against wrong models
    ./build/rjtest --bench                               ms a frame, 720p to 4K
    python3 tools/sweep.py                               no control of either plugin is dead
    tools/mutate.sh                                      one-character mutants, each must be caught
    tools/verify.sh                                      all of it, from a fresh universal build

<!-- attributions:start -->
This project is built on other people's work — see [ATTRIBUTIONS.md](ATTRIBUTIONS.md).
<!-- attributions:end -->

## Licence

MIT.

The stacked-ridge "waterfall" plot is a general way of drawing a spectrum over time; no
artwork is copied or imitated, and no preset frames one. The FFGL SDK is Resolume's
(BSD-3-Clause); earshot is Stoatworks Labs' (MIT), with miniaudio inside it.
