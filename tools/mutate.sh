#!/usr/bin/env bash
#
# Mutation testing: change ONE character of the shipped code and require that
# a check fails. A check that still passes against a mutant was not looking
# at the code it claims to cover -- and a harness that compiled its own copy
# of the shaders would pass every GLSL mutant here.
#
# Each mutant is a copy of the tree in a temporary directory (the FFGL SDK is
# and the earshot snapshot are symlinked, not copied), built arm64-only, with only the named check run,
# under a time limit: a mutant that hangs the GPU or loops is a failure of the
# mutant run, reported, never a pass.
#
#     tools/mutate.sh
#
set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

# A time limit per check. GNU timeout is not on stock macOS; coreutils'
# gtimeout (Homebrew or MacPorts) is, and without either the checks run
# unbounded and say so.
LIMIT=180
TIMEOUT=""
for candidate in timeout gtimeout /opt/homebrew/bin/gtimeout /opt/local/bin/gtimeout; do
	if command -v "$candidate" >/dev/null 2>&1; then
		TIMEOUT="$candidate"
		break
	fi
done
[[ -n "$TIMEOUT" ]] || printf 'no timeout/gtimeout: the mutants run without a time limit\n'

# The scan's rounding (+ 511) cannot be mutated by one: at the harness's widths
# (640 and 320) k (W - 1) never lands on 511 or 512 mod 1023, so 510, 511 and
# 512 round alike there -- an equivalent mutant, not a gap in --scan.
#
# file | the exact text | its one-character mutant | the check that must fail | what it is
MUTANTS=(
	"source/Shaders.cpp|return clamp( ( db - FloorDb ) / ( -FloorDb ), 0.0, 1.0 );|return clamp( ( db + FloorDb ) / ( -FloorDb ), 0.0, 1.0 );|--tone|GLSL: the height above the floor, - -> +"
	"source/Shaders.cpp|const float kDbPerLog2 = 3.0102999566398120;|const float kDbPerLog2 = 4.0102999566398120;|--tone|GLSL: dB from log2, 3.01 -> 4.01"
	"source/Shaders.cpp|return t > 0.0 ? mix( ha, hb, t ) : ha;|return t > 1.0 ? mix( ha, hb, t ) : ha;|--tone|GLSL: the grid read without interpolation, 0 -> 1"
	"source/Shaders.cpp|int r = Head - 1 - ridge;|int r = Head + 1 - ridge;|--tone|GLSL: the ring's row of a ridge, - -> +"
	"source/Shaders.cpp|float y = d.y * CosT + d.z * SinT;|float y = d.y * CosT - d.z * SinT;|--camera|GLSL: the camera's up axis, + -> -"
	"source/Shaders.cpp|kFlatDepth * p.z / kDepth + kFlatRise * p.y|kFlatDepth * p.z / kDepth - kFlatRise * p.y|--camera|GLSL: Flat's heights downwards, + -> -"
	"source/Shaders.cpp|vec2 b0 = toPixels( project( worldPoint( ridge, seg, 0.0 ) ) );|vec2 b0 = toPixels( project( worldPoint( ridge, seg, 1.0 ) ) );|--hidden|GLSL: a silhouette's corner at the top, not the baseline, 0 -> 1"
	"source/Shaders.cpp|int col = ( k * ( ClipSize.x - 1 ) + 511 ) / 1023;|int col = ( k * ( ClipSize.x + 1 ) + 511 ) / 1023;|--scan|GLSL: the scan's column scale, the clip's width - 1 -> + 1"
	"source/Shaders.cpp|vec3( 0.2126, 0.7152, 0.0722 )|vec3( 0.2126, 0.7153, 0.0722 )|--scan|GLSL: the luma's green weight, 0.7152 -> 0.7153"
	"source/Shaders.cpp|return ClipLive != 0 ? Head : rowOf( ridge );|return ClipLive == 0 ? Head : rowOf( ridge );|--scan|GLSL: every ridge from the row being read, ! -> ="
	"source/Shaders.cpp|int k = int( floor( u * float( kGridLast ) + 0.5 ) );|int k = int( floor( u * float( kGridLast ) + 0.4 ) );|--paint|GLSL: the clip colour's column rounded wrong, 0.5 -> 0.4"
	"source/Shaders.cpp|fragColour = vec4( ( 1.0 - MixAmount ) * clip.rgb|fragColour = vec4( ( 1.0 - MixAmount ) * clip.rgg|--mix0|GLSL: the clip's blue read from its green, b -> g"
	"source/Ridgeline.cpp|const double step = now - lastNow;|const double step = now + lastNow;|--slice|C++: the frame's time a sum, not a difference, - -> +"
	"source/Ridgeline.cpp|double next = progress + dt / sliceSeconds;|double next = progress + dt * sliceSeconds;|--slice|C++: Slice multiplies, / -> *"
	"source/Ridgeline.cpp|static_cast< double >( analyser.Pushed() - h.centre ) / rate;|static_cast< double >( analyser.Pushed() + h.centre ) / rate;|--average|C++: a hop's age, - -> +"
	"source/Ridgeline.cpp|sum[ k ] += w * power[ k ];|sum[ k ] -= w * power[ k ];|--average|C++: the slice's sum subtracts, + -> -"
	"source/Ridgeline.cpp|( barsCounted + hostBarPhase ) * 4.0 : ownBeats;|( barsCounted + hostBarPhase ) * 3.0 : ownBeats;|--sync|C++: four beats a bar, 4 -> 3"
	"source/Ridgeline.cpp|const bool frozen   = params[ PT_FREEZE ] > 0.5f;|const bool frozen   = params[ PT_FREEZE ] < 0.5f;|--freeze|C++: Freeze inverted, > -> <"
	"source/Spectrum.cpp|power[ j ]     = 16.0 * m * m;|power[ j ]     = 15.0 * m * m;|--law|C++: the host's sine law, 16 -> 15"
	"source/Spectrum.cpp|const double peakScale = 4.0 / ( windowSum * windowSum );|const double peakScale = 3.0 / ( windowSum * windowSum );|--tone|C++: the peak's scale, 4 -> 3"
	"source/Spectrum.cpp|const double l  = l0 + 0.5 * d * ( lp - lm )|const double l  = l0 + 0.6 * d * ( lp - lm )|--tone|C++: the parabola's slope term, 0.5 -> 0.6"
	"source/Camera.cpp|const double alpha      = std::atan( -kFrontNdc * s.tanHalf );|const double alpha      = std::atan( +kFrontNdc * s.tanHalf );|--offline|C++: the front edge's placement, - -> +"
	"source/Controls.cpp|double SliceFromParam( float v ) { return geometric( v, 0.02, 1.0 ); }|double SliceFromParam( float v ) { return geometric( v, 0.03, 1.0 ); }|--offline|C++: Slice's range, 0.02 -> 0.03"
	"source/Audio.cpp|right[ k ] : 0.5f * ( left[ k ] + right[ k ] );|right[ k ] : 0.4f * ( left[ k ] + right[ k ] );|--tone|C++: L+R's mix, 0.5 -> 0.4"
)

caught=0
for entry in "${MUTANTS[@]}"; do
	IFS='|' read -r file original mutant check what <<<"$entry"
	tree="$WORK/tree"
	rm -rf "$tree"
	mkdir -p "$tree/external"
	cp -R "$REPO/source" "$REPO/tools" "$REPO/cmake" "$REPO/CMakeLists.txt" "$tree/"
	ln -s "$REPO/external/ffgl" "$tree/external/ffgl"
	ln -s "$REPO/external/earshot" "$tree/external/earshot"

	python3 - "$tree/$file" "$original" "$mutant" <<'PY'
import sys, pathlib
path, original, mutant = pathlib.Path(sys.argv[1]), sys.argv[2].replace("\\n", "\n"), sys.argv[3].replace("\\n", "\n")
text = path.read_text()
if text.count(original) != 1:
    sys.exit(f"mutation target found {text.count(original)} times in {path}: '{original}'")
if sum(a != b for a, b in zip(original, mutant)) != 1 or len(original) != len(mutant):
    sys.exit("a mutant must differ by exactly one character")
path.write_text(text.replace(original, mutant))
PY

	printf '\n== mutant: %s\n' "$what"
	cmake -S "$tree" -B "$tree/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 -DRIDGELINE_BUILD_TOOLS=ON >/dev/null
	if ! cmake --build "$tree/build" --target rjtest -j"$(sysctl -n hw.ncpu)" >"$WORK/build.log" 2>&1; then
		# A mutant the compiler refuses is not one a check caught.
		printf '   FAIL  the mutant does not build -- pick one the compiler accepts\n'
		continue
	fi
	status=0
	if [[ -n "$TIMEOUT" ]]; then
		"$TIMEOUT" "$LIMIT" "$tree/build/rjtest" "$check" >"$WORK/log" 2>&1 || status=$?
	else
		"$tree/build/rjtest" "$check" >"$WORK/log" 2>&1 || status=$?
	fi
	if [[ "$status" -eq 0 ]]; then
		printf '   FAIL  %s still PASSES -- the check does not cover this code\n' "$check"
	elif [[ "$status" -eq 124 ]]; then
		printf '   FAIL  %s ran past %d s against the mutant -- a hang, not a catch\n' "$check" "$LIMIT"
	else
		printf '   ok    %s fails against the mutant:\n' "$check"
		{ grep -E '^  FAIL' "$WORK/log" || true; } | head -2 | cut -c1-160 | sed 's/^/        /'
		caught=$(( caught + 1 ))
	fi
done

printf '\nmutants: %d, caught: %d\n' "${#MUTANTS[@]}" "$caught"
[[ "$caught" -eq "${#MUTANTS[@]}" ]]
