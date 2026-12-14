# Attributions

Ridgeline is built on other people's work. This file lists what that work is, who did
it, and what it is doing here.

It is generated — the master lists live in the `stoatworks-backend` repo and are
pushed out by `scripts/sync-attributions.py`. Edit it there, not here.

## Code we derived from other people's work

Someone else solved this first, and this project would not exist in its current form without their work.

### earshot — Stoatworks earshot

<https://github.com/stoatworks-labs/earshot>  
Licence: MIT  
Copyright: Stoatworks Labs

external/earshot/ is earshot, the fleet's shared audio front end, as a snapshot: commit 02306da taken with git archive and left unmodified, named in external/earshot/SNAPSHOT. It supplies the capture device, chosen by name with a Silent state, the resampled tap the plugin's own analysis reads, the feed() the harness drives it through, and the host-bin geometry (HostAnalyser::binSpan and share in src/HostFft.h) that maps Resolume's FFT buffer onto the ridge's log-frequency grid. It brings miniaudio with it, credited below.

### The audio wiring — Stoatworks rubens and marbling

<https://github.com/stoatworks-labs/rubens>  
Licence: MIT  
Copyright: Stoatworks Labs

source/Audio.{h,cpp} follows rubens' and marbling's AudioInput: device slots, a device selected only when the menu's value changes, one configure for the host's law and rate, RIDGELINE_NO_DEVICES for loaders and the harness, and Resolume's FFT as the fallback with FFT Law naming the law it is assumed to have. Adapted.

### The device menu — Stoatworks spasis

<https://github.com/stoatworks-labs/spasis>  
Licence: MIT  
Copyright: Stoatworks Labs

The Audio Input option whose values are device-name keys, so a composition remembers the name and never the index; a missing device shown as missing, never swapped for the default; the "(none)" spare slots and Rescan Inputs. Adapted, by way of rubens.

### The plugins' shape, the harness and the tooling — Stoatworks eddy and lorenz, from haze and ferrofluid

<https://github.com/stoatworks-labs/eddy>  
Licence: MIT  
Copyright: Stoatworks Labs

Two plugins on one OBJECT core with an isEffect flag, the table of controls in host order, the host-clock vote, the About block; the harness's rig, PNG reader and writer, cue sheets, --pipe/--film (SIGPIPE ignored, a closed stdout exits 1), --negative with its perturbation hooks, --state, --offline, --bench and the software-renderer switch; tools/verify.sh, tools/mutate.sh, tools/glslc.sh, tools/sweep.py (with its context table) and tools/looks.sh are eddy's (lorenz's, haze's and ferrofluid's before it), adapted. scripts/release-lib.sh is the fleet's, unchanged.

### The WAV reader and the feed through earshot — Stoatworks woofer

<https://github.com/stoatworks-labs/woofer>  
Licence: MIT  
Copyright: Stoatworks Labs

The harness's WAV reader and writer and the feed through earshot's feed(), by way of rubens. Adapted.

### The pass buffers and the log — Stoatworks millpond

<https://github.com/stoatworks-labs/millpond>  
Licence: MIT  
Copyright: Stoatworks Labs

source/PassBuffer.{h,cpp} (FFGLFBO with the SDK's colour-texture leak fixed) and source/Diag.{h,cpp} are millpond's, by way of eddy. Adapted.

### The GL state guard — Stoatworks vectrix, from resolume-scopes

<https://github.com/stoatworks-labs/vectrix>  
Licence: MIT  
Copyright: Stoatworks Labs

source/GLState.h is vectrix's, which lifted it from resolume-scopes' Scopes.cpp: the host's GL state captured and put back.

### The release workflow — Stoatworks eddy, mirrorball and haze

<https://github.com/stoatworks-labs/mirrorball>  
Licence: MIT  
Copyright: Stoatworks Labs

.github/workflows/ci.yml and release.yml are eddy's (mirrorball's and haze's before it): universal bundles and Windows DLLs, ATTRIBUTIONS.md in each zip, the Windows installer per user into Resolume's Extra Effects. Adapted.

## Third-party code this project uses

Libraries, SDKs and frameworks the project is built on or bundles.

### Resolume FFGL SDK

<https://github.com/resolume/ffgl>  
Licence: BSD-3-Clause  
Copyright: FreeFrame

Vendored as a git submodule at external/ffgl (third_party/ffgl in oxbow).

The plugin ABI itself. An FFGL effect or source is defined by this SDK's headers — there is no other way to be loadable by Resolume Arena and Avenue.

### GLEW — the OpenGL Extension Wrangler Library

<https://github.com/nigels-com/glew>  
Licence: BSD-3-Clause (with Mesa 3-D and Khronos components)  
Copyright: Milan Ikits, Marcelo E. Magallon and Lev Povalahev

Arrives inside the FFGL submodule at external/ffgl/deps/glew-2.1.0. Not fetched separately.

Resolves OpenGL entry points on Windows, where the system headers stop at OpenGL 1.1.

### libpng

<http://www.libpng.org/pub/png/libpng.html>  
Licence: PNG Reference Library License (libpng)  
Copyright: the PNG Reference Library authors

Arrives inside the FFGL submodule, under the SDK's CustomThumbnail sample.

Part of the upstream SDK tree rather than something these plugins call directly — listed because it is present in the checkout.

### miniaudio, inside earshot

<https://github.com/mackron/miniaudio>  
Licence: Public Domain (Unlicense) or MIT-0, at your choice  
Copyright: David Reid

Arrives inside the vendored earshot snapshot, at external/earshot/third_party/miniaudio/miniaudio.h, unmodified. Not vendored separately.

earshot's capture backend: it lists the capture devices and runs the audio callback, on CoreAudio and WASAPI. The plugin never calls miniaudio itself; it arrives only with earshot.

## Data this project ships

Measurements made by other people and carried inside the product. Each is credited the way its publisher asks, and where a licence requires its attribution to travel with the data, that text is reproduced here.

### Shop74/NoHopeJustFear_44.mov, from Resolume Arena 7's demo media — Shop74, as bundled with Resolume Arena

<https://resolume.com>  
Licence: Demo media shipped with Resolume Arena; used here only to show the effect on real footage  
Copyright: Its authors

1.5 s of it, from 1 s in, extracted with ffmpeg as 30 frames at 20 fps and 256x144 into docs/clips/NoHopeJustFear_44/, is the moving clip under SW Ridge Over in the README's looks (tools/looks.sh): the Over draws a clip's row over time, so it needs the clip moving, not a still.

## Inspirations

What this set out to be. No code, assets or binaries from any of these were used or examined — the debt is to the idea.

### The waterfall plot

The stacked-ridge "waterfall" (or "ridgeline") plot of a spectrum over time, from spectrum analysers and seismograms. Built from the idea; nothing is copied from any software, visualiser or artwork, and no preset imitates one.

## Standards and published specifications

What the implementation is measured against.

- **ITU-R BT.709** — The luma weights (0.2126, 0.7152, 0.0722) the Over's scan stores with each row (kScanFragment in source/Shaders.cpp), the ridge's height under Signal Clip Row.
- **The decibel re full scale (dBFS)** — Gain, Floor and the ridge's height: a full-scale sine reads 0 dBFS, 10 log10 of the power.
- **The Hann window** — The plugin's own analysis: a 4096-sample Hann window every 512 samples, zero-padded to 8192; the lobe and the parabola's bias that rjtest --tone's bounds rest on are derived in AGENTS.md from the window's own formula.

## Getting this wrong

If your work is here and the description is inaccurate, the licence is wrong, or you would rather not be listed — open an issue and it will be fixed.
