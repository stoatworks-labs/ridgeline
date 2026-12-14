# Ridgeline user guide

Ridgeline is **sound drawn as a landscape of ridges, for [Resolume](https://resolume.com)
Arena and Avenue**, as two FFGL plugins in one download: **SW Ridgeline**, a source that
draws the music it hears as a range of hills, and **SW Ridge Over**, an effect that draws
the same terrain over your clip, and can read a line of the clip as its signal instead of
the sound.

Nothing in it is animated to the beat. Every slice of time (0.05 s by default) the sound's
spectrum becomes one ridge: a line across the frame, low notes on the left and high on the
right, as high as that frequency is loud. The newest ridge is at the front, and the older
ones recede behind it, so the picture is the last few seconds of the music as a landscape.
Each ridge is a filled silhouette, so a near ridge hides the far ones behind it.

![White ridge lines on black receding into the distance: each line one twentieth of a second of a synthetic drum-and-bass pattern, low frequencies on the left rising in rounded humps, quieter flat stretches on the right](looks/defaults.png)

*SW Ridgeline at its defaults, 8 s into the harness's synthetic music, from the offline
harness, not captured from Resolume.*

> **Before you rely on this:** it's at **v0.1.0**, the first release, and early days. Both
> plugins have been loaded into **Resolume Arena 7.29.0 on a Mac** and driven there over
> Arena's REST API: both register with the right name, id and type, every control is as
> declared with its default, the terrain lies flat in silence and rises to Arena's own
> sound analysis with a demo track playing, Freeze holds it still, Slice and Slice Sync
> lay ridges exactly as far apart as they should at Arena's frame rate and tempo, the Over
> at Mix 0 is the clip exactly, and its scan row and Colour By Clip read the clip where
> they should.
> On Windows, the release's x64 build passes the fleet's Arena gate in Arena 7.27.1 with
> software rendering and no sound device: both plugins load and register, every control
> is as declared, both render, the picture controls move the picture, and Arena's log
> stays clean; nothing was timed on Windows, and no sound reached it there.
> Everything else is measured offline on an Apple Silicon Mac, by a harness that drives the
> plugins' own classes in a headless GL context, fed synthesised sound (no audio device is
> ever opened): a sine's drawn peak against its frequency and its height against its level,
> each ridge the mean of its slice, the same terrain at 60, 118 and 144 fps, the far ridges
> hidden by the near ones, the camera against a double-precision projection, and the Over's
> rows against the clip's. Sixteen models that are wrong on purpose and 24 one-character
> changes to the shipped code are all caught, and every control of both plugins changes the
> picture. It hasn't been fed a live sound card or a camera, been in Avenue, or been through
> a whole show. Try it on a spare layer before you put it in a show.
>
> This codebase was created with AI assistance, directed and reviewed by a human author.

---

## Installing

Every download carries both plugins: **SW Ridgeline**, a source (`Ridgeline.bundle` on
macOS, `Ridgeline.dll` on Windows), and **SW Ridge Over**, an effect (`Ridgeline Over.bundle`,
`Ridgeline Over.dll`). Drop them into Resolume's effects folder and restart Resolume:

```
macOS    ~/Documents/Resolume Arena/Extra Effects/
Windows  %USERPROFILE%\Documents\Resolume Arena\Extra Effects\
```

Avenue uses the same layout under its own folder name. SW Ridgeline appears among the
sources and SW Ridge Over in the effects browser. (The effect's name is shorter than the
bundle's because Resolume's name field holds 16 characters.)

The macOS download is a universal build (Apple silicon and Intel), as a `.dmg` or a `.zip`.
It's **Developer ID-signed and notarised**, so the bundles just load. The Windows download is
an x64 installer or a `.zip`. The installer offers Arena's folder above; change it on the
folder page if you use Avenue. It isn't code-signed, so it trips SmartScreen once: **More
info** → **Run anyway**. Or skip the installer and copy the two `.dll` files out of the `.zip`
into the folder by hand.

---

## Start here

1. Put **SW Ridgeline** in a clip slot and play it. With nothing playing it draws a flat
   terrain: that is silence.
2. Give it sound. Leave **Audio Input** at *None (host FFT)* and **Audio** (Resolume's own
   control, at the bottom) on *Composition*, and play something with sound on another
   layer, or the composition's audio. The ridges rise along the spectrum, bass on the
   left. (Resolume's demo `.mov` clips are silent; their music is in the `.wav` beside
   them, such as `media/AV/Beat 001.wav`.)
3. Lean back with **Tilt**: at the top of its slider it snaps to **Flat**, the classic
   stacked plot seen face on.
4. Turn **Fill** down to 0 to see through the ridges as a wireframe.
5. Try **Colour By** *Height* with **Palette** *Ember*, and **Background** *Paper* for ink
   on paper.
6. Set **Slice Sync** to *1/4 Beat*: a new ridge on every quarter beat of Resolume's tempo,
   so the hills line up with the bars.
7. For your own footage, put **SW Ridge Over** on a clip. By default it reads the clip's
   middle row (**Scan Row**) as the signal: each slice that row's brightness becomes one
   ridge, so anything crossing the line is drawn as a moving range of hills. Set
   **Composite** to *Over* to draw the terrain on top of the clip.

The source's defaults: Audio Input None (host FFT), Channel L+R, FFT Law Linear Mag, Gain
0 dB, Ridges 96, Slice 0.05 s, Slice Sync Off, Detail 256 points, Low 30 Hz, High 12 kHz,
Floor −80 dB, Height 0.5, Smooth 0.05 octave, Freeze off, Tilt 25°, Cam Height 1.1, Field
of View 50°, Fly Sway 0.02, Line Width 1.6 px, Fill 1, Glow 0.2, Colour By Line, Palette
Moon, Hue 0°, Fade 8 s, Background Black, Grain 0. SW Ridge Over differs in two: Detail 128
and Height 0.3, with Signal Clip Row, Scan Row 0.5, Composite Terrain Only and Mix 1.

---

## The Audio group

- **Audio Input**: where the sound comes from. *None (host FFT)* (the default) reads
  Resolume's own sound analysis, the FFT that Resolume hands every audio-reactive plugin,
  so it hears whatever the plugin's **Audio** setting points at (*Composition*, the
  layer, or the clip). *System default* or a device by name captures a sound card
  directly and runs Ridgeline's own, finer analysis. A composition remembers the device
  by name: a missing device shows as missing, never swapped for another.
- **Rescan Inputs**: lists the sound cards again, after you plug one in.
- **Channel**: *L+R*, *Left* or *Right*, from a stereo device.
- **FFT Law**: how Resolume's FFT is assumed to be scaled (*Linear Mag*, *Linear Power*,
  *Log Mag*, *Log Power*). It only matters with Audio Input None. Linear Mag is the law
  the fleet measured in Arena; the others change how tall the same sound stands.
- **Gain**: −24 to +36 dB, before the levels are drawn.

**From a sound card** the picture runs 64 ms behind the sound: each ridge waits until every
piece of analysis that belongs to its slice has arrived. **From Resolume's FFT** there is no
added delay, but the analysis is coarser (64 bins), and its level is whatever Resolume's
buffer says, so Gain and Floor are yours to set by eye.

On macOS a host that has been refused the microphone gets silence, not an error. If the
terrain lies flat with a device selected, check System Settings → Privacy & Security →
Microphone.

## The Terrain group

- **Ridges**: how many ridges are drawn, 16 to 256 (96: 4.8 s of history at the default
  Slice).
- **Slice**: how much time one ridge holds, 0.02 to 1 s. **It's wall time, never a frame**:
  a host at 60, 120 or 144 fps lays ridges the same distance apart. Each ridge is the
  average of everything heard during its slice, not the last frame's.
- **Slice Sync**: *Off*, or a ridge on every *1/16*, *1/8*, *1/4*, *1/2* or *1 Beat* of
  Resolume's tempo. Change the tempo and new ridges follow it; the ridges already drawn
  keep their spacing.
- **Detail**: points across each ridge, 64 to 512 (256; the Over 128).
- **Low** and **High**: the range drawn across the frame, 20–500 Hz and 1–20 kHz, on a
  log scale (an octave is the same width anywhere).
- **Floor**: the level drawn at height 0, −120 to −24 dB. 0 dBFS is the top.
- **Height**: how tall a full-scale sound stands (0.5; the Over 0.3).
- **Smooth**: blurs each ridge across frequency, 0 to a third of an octave.
- **Freeze**: holds the terrain where it is: no new ridges, no scroll. On release it
  carries on from the moment it stopped, with no jump.

## The Camera group

- **Tilt**: how steeply the camera looks down, 5° to 75°. **The top of the slider is
  Flat**: the stacked plot face on, with no perspective.
- **Cam Height**: how high the camera stands above the terrain.
- **Field of View**: 15° to 100°.
- **Fly Sway**: drifts the camera slowly from side to side, once every 24 s. The flight
  forward is the terrain's own scroll.

The camera is placed so the front ridge stays at the same height on screen whatever the
Tilt, Cam Height and Field of View.

## The Draw group

- **Line Width**: 0.5 to 6 pixels of a 1080-line frame, scaled to the output size.
- **Fill**: how solid each ridge's silhouette is. 1 hides what is behind it; 0 is a
  wireframe, every ridge showing through.
- **Glow**: a soft bloom round the lines, 0 to 1.
- **Colour By**: *Line* (one colour), *Height* (by how loud), *Frequency* (across the
  spectrum) or *Age* (newest to oldest). The Over adds *Clip*.
- **Palette**: *Moon*, *Ember*, *Ice*, *Verdigris* or *Neon*. **Hue** turns it round the
  colour wheel, 0–360°.
- **Fade**: *Off*, or the time it takes an old ridge's line to sink into the ground, 30 s
  down to 0.5 s.
- **Background**: *Black*, *Paper* (the lines become ink) or a *Gradient*.
- **Grain**: a fine film grain, 0 to 1.

## SW Ridge Over: your clip as the signal

Everything above works the same on the Over; the **Clip** group adds:

- **Signal**: *Clip Row* (the default), *Audio*, or *Both* (the higher of the two). Under
  Clip Row each slice reads one row of the clip across the picture, and the ridge's height
  is that row's brightness. Over time the terrain becomes a slit-scan landscape of the
  clip.
- **Scan Row**: which row is read, 0 the top, 1 the bottom (0.5). A change moves only the
  ridges read after it.
- **Composite**: *Terrain Only* (the default: the terrain on its Background) or *Over* (the
  terrain laid on the clip, its silhouettes showing the clip).
- **Mix**: 0 is your clip exactly; 1 is all Composite.
- **Colour By Clip**: each ridge in the colours of the row it read, at the moment it read
  it. Palette and Hue don't apply to it.

The audio controls (Gain, Low, High, Floor, Smooth) act on the spectrum, so on the Over they
need Signal *Audio* or *Both*.

**If only the middle of the row rises**, the clip is smaller than the composition and
Resolume is showing it unscaled (its Resize is *Original*), so the effect sees black either
side. Set the clip's Resize to *Fit* or *Fill*.

### Flashing

Broadcast and web guidance for photosensitive epilepsy draws the line at three flashes a
second over a large part of the picture. At its **defaults Ridgeline never came near it**,
on either plugin: no flashes on the harness's music, and none with Gain at its top. No
control at its extreme crosses it on its own either: Slice at its shortest (0.02 s), Height
1, Line Width 6 px, Glow 1 and Fade 0.5 s each measured at most half a flash a second.
**All five together do**: the source reached 4 flashes a second (4.5 on Paper), and Slice
Sync on every 1/16 beat with the rest at the top 4. Fill 0, Colour By Height or Age, or a slower Slice brought it back under. On the
Over, the defaults and Composite Over with Colour By Clip stayed under the line on all of
Resolume's 33 demo clips (where they came near it, the clip did on its own); Signal Both
with those five at the top crossed it on 30 of the 33 (all 33 with Gain at the top). If your audience might include people
with photosensitive epilepsy, don't run the shortest Slice with the tallest, thickest,
glowing lines and the shortest Fade at once.

---

## Recipes

These are the looks the README shows, each the defaults plus the settings named.

- **Night ridges**: the defaults, with music.
- **Stacked plot**: Tilt at the top of its slider (Flat).
- **Wireframe**: Fill 0.
- **Heat**: Colour By Height, Palette Ember, Glow 1.
- **Spectrum**: Colour By Frequency, Palette Neon.
- **Afterimage**: Colour By Age, Palette Ice.
- **Ink on paper**: Background Paper.
- **Verdigris dusk**: Background Gradient, Palette Verdigris.
- **On the beat**: Slice Sync 1/4 Beat.
- **Slit-scan hills** (the Over): the defaults on a moving clip.
- **Painted hills** (the Over): Colour By Clip.
- **Hills on the picture** (the Over): Composite Over, Mix 0.9.

---

## How it works

Every slice, the sound's power spectrum is put on a fixed grid of 1024 points, log-spaced
from 20 Hz to 20 kHz. From a sound card, Ridgeline runs its own analysis: a 4096-sample
Hann window every 512 samples, and each grid point takes the larger of the loudest nearby
peak (refined by a parabola, so a pure tone reads its true level) and the power of the band
it covers (so noise reads its band's power). A ridge is the mean of every analysis window
centred in its slice. From Resolume's FFT, each of the 64 bins' power is shared onto the
grid points its band covers.

The history is a texture of rows, one a slice. The terrain is drawn in one instanced draw,
oldest ridge first: two triangles a segment fill down to the baseline in the ground's
colour, and a line whose edge is antialiased from its exact distance to the segment. The
near ridges are drawn last, so they hide the far ones by painter's order, with no depth
test. Between slices the terrain scrolls by the fraction of a slice elapsed, so it moves the
same at any frame rate. The camera is a perspective projection placed so the front edge
stays put; Flat is an orthographic one.

For the Over, each slice reads the scan row of the clip exactly (no filtering) and stores
its colours and brightness (Rec. 709 luma) with the slice, so an old ridge keeps the row it
read.

---

## Performance

Measured by the offline harness on an Apple M4 Max, GPU milliseconds a frame:

| | 720p | 1080p | 4K |
| --- | --- | --- | --- |
| SW Ridgeline, defaults | 1.21 | 1.63 | 2.02 |
| SW Ridgeline, 256 ridges, Detail 512 | 2.69 | 1.57 | 3.75 |
| SW Ridgeline, 256, Line Width 6 | 2.27 | 1.78 | 5.07 |
| SW Ridge Over, defaults | 1.68 | 1.67 | 2.32 |

Every row fits a 120 fps frame on that Mac. Frames this cheap are mostly fixed overhead,
so the rows are noisy at the half-millisecond level. Nothing was timed inside Resolume, and
nothing was timed on Windows.

---

## If it looks wrong

**The terrain lies flat.** It hears silence. With Audio Input None, the plugin's **Audio**
setting must point at something with sound: *Local* hears only the plugin's own clip, which
for a source has none, so use *Composition* and play sound on another layer. Resolume's
demo `.mov` clips are silent: their music is the matching `.wav`. With a device, check the
microphone permission (above).

**Only the bass moves.** Resolume's FFT is coarse at the top: raise Gain, lower Floor, or
use a sound card.

**The ridges are a solid wall.** Height is too high for the sound, or Floor too low. On the
Over, a busy clip row piles up at the source's settings: that's why the Over defaults to
Height 0.3 and Detail 128.

**FFT Law does nothing.** It only applies with Audio Input None.

**Channel does nothing.** It needs a stereo sound card; Resolume's FFT is one channel.

**Slice Sync does nothing.** It needs Resolume's transport playing. Without one it keeps its
own 120 BPM.

**Palette and Hue do nothing.** Colour By is Clip (the Over), which takes the clip's colours.

**The Over's Gain, Low, High, Floor or Smooth do nothing.** Signal is Clip Row: those act on
the sound. Use Signal Audio or Both.

**Only the middle of the row rises on the Over.** Set the clip's Resize to *Fit* (above).

**The plugin draws nothing.** That's what a shader that won't compile looks like. The log has
the error:

```
macOS    ~/Library/Logs/ridgeline/ridgeline.YYYY-MM-DD.log
Windows  %LOCALAPPDATA%\ridgeline\logs\ridgeline.YYYY-MM-DD.log
```

---

## Known limits

- **One terrain**: no stereo split into two terrains, no lit 3-D mesh, no MIDI.
- **Resolume's FFT is uncalibrated**: its level is whatever Resolume's buffer says, read
  through FFT Law. Which law matches Arena's buffer exactly was not measured.
- **A sound card's picture is 64 ms late**, the price of every ridge holding its whole slice.
- **Never fed a live sound card or a camera**, never in Avenue, never through a whole show.
- **No presets, no browser demo**, and no OpenFX version.
- **The inspector shows slider positions** for some controls; this guide gives the ranges.

---

## About

The last group, **About**, has the plugin's name, version, licence and maker, and buttons that
open the project page, this user guide, the source on GitHub and the support page in your
browser.

## Links

- Project page: [stoatworks-labs.com/software/ridgeline](https://stoatworks-labs.com/software/ridgeline/)
- Source: [github.com/stoatworks-labs/ridgeline](https://github.com/stoatworks-labs/ridgeline)
- User guide: [stoatworks-labs.com/software/ridgeline/guide](https://stoatworks-labs.com/software/ridgeline/guide/)

## Reporting something

If something's wrong, shout at
[github.com/stoatworks-labs/ridgeline/issues](https://github.com/stoatworks-labs/ridgeline/issues).
A screenshot, which plugin, where the sound comes from (Audio Input and Resolume's Audio
setting), Slice, Colour By and Background, and the log are usually enough.
