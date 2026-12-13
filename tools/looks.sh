#!/usr/bin/env bash
#
# Render the looks in docs/looks/ with the harness: the real plugin, offline,
# fed synthesised sound through earshot's feed() (no device is opened). The
# --set lines here are the ones the README lists. Each look runs --warm
# seconds of its signal at 60 fps, so the terrain holds that much history.
#
#     tools/looks.sh [BUILD_DIR]
#
set -euo pipefail
REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
RJTEST="${1:-$REPO/build}/rjtest"
OUT="$REPO/docs/looks"
CLIPS="$REPO/docs/clips/NoHopeJustFear_44"
mkdir -p "$OUT"

look() {
	local name="$1" size="$2" warm="$3"
	shift 3
	local args=( --warm "$warm" )
	# --options pass through with their value, if they take one; anything
	# else is a --set.
	while [[ $# -gt 0 ]]; do
		case "$1" in
			--over) args+=( "$1" ); shift ;;
			--*)    args+=( "$1" "$2" ); shift 2 ;;
			*)      args+=( --set "$1" ); shift ;;
		esac
	done
	"$RJTEST" --size "$size" --out "$OUT/$name.png" "${args[@]}" >/dev/null
	printf '   %-28s %s\n' "$name.png" "$size"
}

# SW Ridgeline, the source, on the harness's synthetic music (112 BPM: kick,
# snare, hats, a bass line and chords; tools/rjtest/parts/audio.inc).
look defaults                1280x720 8
# A sine sweeping 30 Hz to 12 kHz over 6 s: one peak walking across.
look sweep                   1280x720 8    --signal sweep
# The Flat detent at the top of Tilt.
look flat                    1280x720 8    "Tilt=1"
# Fill 0 against Fill 1: the far ridges show through without the fill.
look fill-0                  1280x720 8    "Fill=0"
look fill-1                  1280x720 8    "Fill=1"
# Every Colour By (Line is the default above).
look colour-height           1280x720 8    "Colour By=Height" "Palette=Ember"
look colour-frequency        1280x720 8    "Colour By=Frequency" "Palette=Neon"
look colour-age              1280x720 8    "Colour By=Age" "Palette=Ice"
look colour-clip             1280x720 8    --over "Signal=Audio" "Colour By=Clip"
# Grounds.
look ground-black            1280x720 8    "Background=Black"
look ground-paper            1280x720 8    "Background=Paper"
look ground-gradient         1280x720 8    "Background=Gradient" "Palette=Verdigris"
# Glow up.
look glow                    1280x720 8    "Glow=1" "Palette=Ember" "Colour By=Height"

# SW Ridgeline Ovr, Signal Clip Row (its default): the clip's middle row is
# the signal, one ridge a slice, its luma the height. On the harness's
# synthetic portrait (made in code, tools/rjtest/parts/pictures.inc), then on
# 1.5 s of Resolume's own Shop74/NoHopeJustFear_44.mov (1 s in, 20 fps,
# 256x144, docs/clips/NoHopeJustFear_44/; the harness scales it to the layer).
CLIP=( --clips "$CLIPS" --clip-fps 20 )
look over-portrait-input     1280x720 0    --over "Composite=Over" "Mix=0"
look over-portrait           1280x720 8    --over
look over-portrait-over      1280x720 8    --over "Composite=Over" "Colour By=Height" "Palette=Ember"
look over-clip-input         1280x720 0    --over "${CLIP[@]}" "Composite=Over" "Mix=0"
look over-clip               1280x720 6    --over "${CLIP[@]}"
# Colour By Clip: each ridge in the colours of the row it read.
look over-clip-colour        1280x720 6    --over "${CLIP[@]}" "Colour By=Clip"
# The source's Height and Detail on the clip: why the Over's are lower.
look over-clip-source-shape  1280x720 6    --over "${CLIP[@]}" "Height=0.5" "Detail=0.6667"
look over-clip-over          1280x720 6    --over "${CLIP[@]}" "Composite=Over" "Mix=0.9"
