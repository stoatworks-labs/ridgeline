#pragma once

#include "StoatworksAboutLinks.h"

#include <string>
#include <vector>

/**
    The host's parameters, and what they mean in the terrain's units.

    Every ranged parameter the host sees is 0..1, because `SetParamInfo` clamps
    an `FF_TYPE_STANDARD` default into 0..1 before `SetParamRange` could widen
    it. The conversions live in Controls.cpp, one function per control, each
    with its inverse where a default or the harness needs it. Option
    parameters hold the element's index (an option's range reads back 0..1
    whatever its count, so nothing here trusts the range) -- except Audio
    Input, whose elements' values are earshot device keys (a device is
    remembered by name, rubens' and spasis' rule).

    Units. Time is WALL time: every rate here (Slice, the scroll, Fly Sway,
    Fade) is per second of the host's clock, never per frame; Arena on this
    Mac renders at ~120 fps. Frequency in Hz, levels in dB re a full-scale
    sine, Smooth in octaves, the camera in degrees and terrain widths (the
    terrain is 2 units wide and kDepth deep), Line Width in pixels of a
    1080-line frame.
*/
namespace ridgeline
{
/**
    Every control either plugin has, by what it is -- NOT by the index a host
    sees. Each plugin declares its own subset, densely, in the order of
    `HostOrder()`, with the About block LAST in both.

    Resolume stores a saved parameter by NAME, so the order here may change; a
    NAME may not. Option ELEMENTS are stored by index and are append-only.
*/
enum ParamId : unsigned int
{
	// -- Audio ---------------------------------------------------------------
	PT_INPUT = 0,///< the device menu (earshot device keys)
	PT_RESCAN,
	PT_CHANNEL,
	PT_FFT_LAW,
	PT_GAIN,

	// -- Terrain -------------------------------------------------------------
	PT_RIDGES,
	PT_SLICE,
	PT_SLICE_SYNC,
	PT_DETAIL,
	PT_LOW,
	PT_HIGH,
	PT_FLOOR,
	PT_HEIGHT,
	PT_SMOOTH,
	PT_FREEZE,

	// -- Camera --------------------------------------------------------------
	PT_TILT,
	PT_CAM_HEIGHT,
	PT_FOV,
	PT_SWAY,

	// -- Draw ----------------------------------------------------------------
	PT_LINE_WIDTH,
	PT_FILL,
	PT_GLOW,
	PT_COLOUR_BY,
	PT_PALETTE,
	PT_HUE,
	PT_FADE,
	PT_BACKGROUND,
	PT_GRAIN,

	// -- Clip (the Over only) ------------------------------------------------
	PT_SIGNAL,
	PT_SCAN_ROW,
	PT_COMPOSITE,
	PT_MIX,

	// -- Resolume's FFT buffer (FF_USAGE_FFT): the host fallback's input ------
	PT_AUDIO,

	// -- The Stoatworks About block: a text line, then one button per link.
	PT_ABOUT_TEXT,
	PT_COUNT_ALL = PT_ABOUT_TEXT + 1 + stoatworks::about::kButtonCount
};

/// The ids a plugin declares, in the order the host sees them.
const std::vector< unsigned int >& HostOrder( bool effect );
const char* GroupOf( unsigned int id );
const char* NameOf( unsigned int id );

/// An option's element index from whatever the host sent (index, rounded).
int OptionIndex( float value, int count );

//---------------------------------------------------------------------------
// The device menu: element 0 the host's FFT, element 1 the system default,
// then devices by name, then spares, kInputSlots in all (spasis's shape,
// copied from rubens).
//---------------------------------------------------------------------------
constexpr int kInputSlots           = 16;
constexpr const char* kHostFftLabel = "None (host FFT)";
constexpr const char* kDefaultLabel = "System default";
constexpr const char* kEmptySlot    = "(none)";
/// Resolume's FFT buffer: 64 bins.
constexpr int kHostBins = 64;

enum class Channel
{
	Both = 0,///< (L + R) / 2
	Left,
	Right,
	Count
};
const char* ChannelName( int index );

/// How Resolume's FFT bins are read (earshot's HostBins). Arena 7.29.0's were
/// measured (earshot's AGENTS.md, "Resolume's 64 bins, measured"): Linear
/// Mag, the default, 64 bins of the engine's Nyquist (375 Hz each at 48 kHz).
/// The rest stay for hosts nobody has measured. Rubens' names and order.
enum class FftLaw
{
	LinearMagnitude = 0,
	LinearPower,
	LogMagnitude,
	LogPower,
	Count
};
const char* FftLawName( int index );

enum class SliceSync
{
	Off = 0,
	Sixteenth,///< a ridge every 1/16 beat
	Eighth,
	Quarter,
	Half,
	Beat,
	Count
};
const char* SliceSyncName( int index );
/// The period in beats (0 for Off).
double SliceSyncBeats( int index );

enum class ColourBy
{
	Line = 0, ///< the palette's line colour
	Height,   ///< the palette across the ridge's height, floor to top
	Frequency,///< the palette across the ridge, Low to High
	Age,      ///< the palette from the newest ridge to the oldest
	Clip,     ///< the Over only: the clip's colour where the point was read
	Count
};
int ColourByCount( bool effect );
const char* ColourByName( int index );

enum class Palette
{
	Moon = 0,///< white lines; graphite on paper
	Ember,
	Ice,
	Verdigris,
	Neon,
	Count
};
const char* PaletteName( int index );
struct Rgb
{
	float r, g, b;
};
/// The line colour, three stops for the Colour By ramps (t = 0, 0.5, 1) and
/// two for the Gradient ground; `paper` gives the ink versions.
struct PaletteStops
{
	Rgb line, low, mid, high;
	Rgb groundBottom, groundTop;
};
PaletteStops Stops( int palette, bool paper );
/// The paper the Paper background is: a warm white.
Rgb PaperColour();

enum class Background
{
	Black = 0,
	Paper,   ///< lines in ink on a warm white
	Gradient,///< the palette's two ground tones, bottom to top
	Count
};
const char* BackgroundName( int index );

enum class Signal
{
	Audio = 0,///< the spectrum, as the source
	ClipRow,  ///< one row of the clip each slice: its luma is the height
	Both,     ///< the larger of the two
	Count
};
const char* SignalName( int index );

enum class Composite
{
	Over = 0,   ///< the terrain over the clip; the silhouettes are the clip
	TerrainOnly,///< the terrain on its Background
	Count
};
const char* CompositeName( int index );

//---------------------------------------------------------------------------
// The mappings. Each Param... is the inverse of its ...FromParam, for the
// defaults and the harness.
//---------------------------------------------------------------------------

/// Gain: -24 to +36 dB, linear, added to every level before Floor.
double GainFromParam( float v );
float ParamFromGain( double db );
/// Ridges: 16 to 256, geometric, a whole number.
constexpr int kMaxRidges = 256;
int RidgesFromParam( float v );
float ParamFromRidges( int ridges );
/// Slice: 0.02 to 1 s a ridge, geometric.
double SliceFromParam( float v );
float ParamFromSlice( double seconds );
/// Detail: 64 to 512 points across, geometric, a whole number.
int DetailFromParam( float v );
float ParamFromDetail( int points );
/// Low: 20 to 500 Hz, geometric. High: 1 to 20 kHz, geometric.
double LowFromParam( float v );
float ParamFromLow( double hz );
double HighFromParam( float v );
float ParamFromHigh( double hz );
/// Floor: the level drawn at zero height, -120 to -24 dB, linear.
double FloorFromParam( float v );
float ParamFromFloor( double db );
/// Height: 0 to 1, the fraction of kMaxHeight a 0 dB ridge rises.
double HeightFromParam( float v );
/// Smooth: a Gaussian across frequency, sigma 0 to 1/3 octave, linear.
constexpr double kMaxSmoothOctaves = 1.0 / 3.0;
double SmoothFromParam( float v );
float ParamFromSmooth( double octaves );
/// Tilt: the view's pitch below the horizon, 5 to 75 degrees, linear over
/// the slider's first 95%; the last 5% (from kFlatFrom) is the flat,
/// orthographic stacked plot.
constexpr float kFlatFrom = 0.95f;
bool FlatFromParam( float v );
double TiltFromParam( float v );
float ParamFromTilt( double degrees );
/// Cam Height: 0.15 to 2.5 terrain units, geometric.
double CamHeightFromParam( float v );
float ParamFromCamHeight( double units );
/// Field of View: the vertical angle, 15 to 100 degrees, linear.
double FovFromParam( float v );
float ParamFromFov( double degrees );
/// Fly Sway: the camera's side-to-side drift, 0 to 0.4 terrain widths,
/// linear, once every kSwayPeriod seconds.
constexpr double kSwayPeriod = 24.0;
double SwayFromParam( float v );
float ParamFromSway( double widths );
/// Line Width: 0.5 to 6 px of a 1080-line frame, geometric, scaled to the raster.
double LineWidthFromParam( float v );
float ParamFromLineWidth( double pixels );
/// Fill: the silhouettes' opacity, 0 to 1.
double FillFromParam( float v );
/// Glow: 0 to 1.
double GlowFromParam( float v );
/// Hue: 0 to 360 degrees of hue rotation.
double HueFromParam( float v );
/// Fade: 0 is none; above it a ridge's line fades to the ground with age as
/// exp( -age / tau ), tau 30 s down to 0.5 s, geometric.
double FadeFromParam( float v );///< tau in seconds, 0 for none
float ParamFromFade( double seconds );
/// Grain: 0 to 1, film grain's amplitude (0.12 in levels at 1).
double GrainFromParam( float v );
/// Scan Row: 0 is the clip's top row, 1 its bottom.
double ScanRowFromParam( float v );
/// Mix: 0 (the clip, exactly) to 1.
double MixFromParam( float v );

/// What the host shows in the slider instead of a bare 0..1, where the value
/// has a unit. Empty when it has none.
std::string DisplayOf( unsigned int id, float value );

} // namespace ridgeline
