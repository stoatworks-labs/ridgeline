#include "Controls.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ridgeline
{
namespace
{
double clamp01( float v )
{
	return std::clamp( static_cast< double >( v ), 0.0, 1.0 );
}
double linear( float v, double low, double high )
{
	return low + ( high - low ) * clamp01( v );
}
float unlinear( double x, double low, double high )
{
	return static_cast< float >( std::clamp( ( x - low ) / ( high - low ), 0.0, 1.0 ) );
}
double geometric( float v, double low, double high )
{
	return low * std::pow( high / low, clamp01( v ) );
}
float ungeometric( double x, double low, double high )
{
	return static_cast< float >( std::clamp( std::log( x / low ) / std::log( high / low ), 0.0, 1.0 ) );
}
} // namespace

const std::vector< unsigned int >& HostOrder( bool effect )
{
	auto build = []( bool over ) {
		std::vector< unsigned int > order;
		for( unsigned int id = PT_INPUT; id <= PT_GRAIN; ++id )
			order.push_back( id );
		if( over )
			for( unsigned int id = PT_SIGNAL; id <= PT_MIX; ++id )
				order.push_back( id );
		order.push_back( PT_AUDIO );
		for( unsigned int id = PT_ABOUT_TEXT; id < PT_COUNT_ALL; ++id )
			order.push_back( id );
		return order;
	};
	static const std::vector< unsigned int > source = build( false ), over = build( true );
	return effect ? over : source;
}

const char* GroupOf( unsigned int id )
{
	if( id <= PT_GAIN || id == PT_AUDIO )
		return "Audio";
	if( id <= PT_FREEZE )
		return "Terrain";
	if( id <= PT_SWAY )
		return "Camera";
	if( id <= PT_GRAIN )
		return "Draw";
	if( id <= PT_MIX )
		return "Clip";
	return "About";
}

const char* NameOf( unsigned int id )
{
	switch( id )
	{
	case PT_INPUT: return "Audio Input";
	case PT_RESCAN: return "Rescan Inputs";
	case PT_CHANNEL: return "Channel";
	case PT_FFT_LAW: return "FFT Law";
	case PT_GAIN: return "Gain";
	case PT_RIDGES: return "Ridges";
	case PT_SLICE: return "Slice";
	case PT_SLICE_SYNC: return "Slice Sync";
	case PT_DETAIL: return "Detail";
	case PT_LOW: return "Low";
	case PT_HIGH: return "High";
	case PT_FLOOR: return "Floor";
	case PT_HEIGHT: return "Height";
	case PT_SMOOTH: return "Smooth";
	case PT_FREEZE: return "Freeze";
	case PT_TILT: return "Tilt";
	case PT_CAM_HEIGHT: return "Cam Height";
	case PT_FOV: return "Field of View";
	case PT_SWAY: return "Fly Sway";
	case PT_LINE_WIDTH: return "Line Width";
	case PT_FILL: return "Fill";
	case PT_GLOW: return "Glow";
	case PT_COLOUR_BY: return "Colour By";
	case PT_PALETTE: return "Palette";
	case PT_HUE: return "Hue";
	case PT_FADE: return "Fade";
	case PT_BACKGROUND: return "Background";
	case PT_GRAIN: return "Grain";
	case PT_SIGNAL: return "Signal";
	case PT_SCAN_ROW: return "Scan Row";
	case PT_COMPOSITE: return "Composite";
	case PT_MIX: return "Mix";
	case PT_AUDIO: return "Audio";
	default: return "?";
	}
}

int OptionIndex( float value, int count )
{
	return std::clamp( static_cast< int >( std::lround( value ) ), 0, count - 1 );
}

const char* ChannelName( int index )
{
	static const char* const names[] = { "L+R", "Left", "Right" };
	return names[ std::clamp( index, 0, static_cast< int >( Channel::Count ) - 1 ) ];
}

const char* FftLawName( int index )
{
	static const char* const names[] = { "Linear Mag", "Linear Power", "Log Mag", "Log Power" };
	return names[ std::clamp( index, 0, static_cast< int >( FftLaw::Count ) - 1 ) ];
}

const char* SliceSyncName( int index )
{
	static const char* const names[] = { "Off", "1/16 Beat", "1/8 Beat", "1/4 Beat", "1/2 Beat", "1 Beat" };
	return names[ std::clamp( index, 0, static_cast< int >( SliceSync::Count ) - 1 ) ];
}

double SliceSyncBeats( int index )
{
	static const double beats[] = { 0.0, 1.0 / 16.0, 1.0 / 8.0, 0.25, 0.5, 1.0 };
	return beats[ std::clamp( index, 0, static_cast< int >( SliceSync::Count ) - 1 ) ];
}

int ColourByCount( bool effect )
{
	return effect ? static_cast< int >( ColourBy::Count ) : static_cast< int >( ColourBy::Clip );
}

const char* ColourByName( int index )
{
	static const char* const names[] = { "Line", "Height", "Frequency", "Age", "Clip" };
	return names[ std::clamp( index, 0, static_cast< int >( ColourBy::Count ) - 1 ) ];
}

const char* PaletteName( int index )
{
	static const char* const names[] = { "Moon", "Ember", "Ice", "Verdigris", "Neon" };
	return names[ std::clamp( index, 0, static_cast< int >( Palette::Count ) - 1 ) ];
}

namespace
{
constexpr Rgb hex( unsigned value )
{
	return { ( ( value >> 16 ) & 255 ) / 255.0f, ( ( value >> 8 ) & 255 ) / 255.0f, ( value & 255 ) / 255.0f };
}
} // namespace

PaletteStops Stops( int palette, bool paper )
{
	//In sRGB as a designer writes them: a line colour and a ramp that read as
	//light on a dark ground; on paper each has an ink of its own.
	static const PaletteStops light[] = {
		{ hex( 0xf4f1ea ), hex( 0x5d6b80 ), hex( 0xb9c4d2 ), hex( 0xffffff ), hex( 0x020203 ), hex( 0x14171d ) },//Moon
		{ hex( 0xffb46a ), hex( 0x8a1c0a ), hex( 0xf0602a ), hex( 0xffe0a0 ), hex( 0x070201 ), hex( 0x2a0d06 ) },//Ember
		{ hex( 0xbfeaff ), hex( 0x1d4f8a ), hex( 0x45b4e6 ), hex( 0xf2fcff ), hex( 0x01040a ), hex( 0x0d2240 ) },//Ice
		{ hex( 0xbdf0d8 ), hex( 0x1d5c4c ), hex( 0x48b496 ), hex( 0xe4fff0 ), hex( 0x020806 ), hex( 0x0f2a22 ) },//Verdigris
		{ hex( 0xff5ad2 ), hex( 0x3a1cff ), hex( 0xff3ca8 ), hex( 0x5cffe8 ), hex( 0x05020a ), hex( 0x1d0833 ) },//Neon
	};
	static const PaletteStops ink[] = {
		{ hex( 0x1c1c20 ), hex( 0x7a8290 ), hex( 0x3d4450 ), hex( 0x101014 ), hex( 0xf2ecdd ), hex( 0xf2ecdd ) },//Moon
		{ hex( 0x7c1c08 ), hex( 0xd8781e ), hex( 0xb0300e ), hex( 0x5a0e04 ), hex( 0xf2ecdd ), hex( 0xf2ecdd ) },//Ember
		{ hex( 0x103a6a ), hex( 0x4a9cc8 ), hex( 0x1f5c94 ), hex( 0x0a2448 ), hex( 0xf2ecdd ), hex( 0xf2ecdd ) },//Ice
		{ hex( 0x13463a ), hex( 0x4f9c84 ), hex( 0x23705c ), hex( 0x0c3026 ), hex( 0xf2ecdd ), hex( 0xf2ecdd ) },//Verdigris
		{ hex( 0x5a0e8a ), hex( 0x2a5cff ), hex( 0xc0189a ), hex( 0x3a0a5a ), hex( 0xf2ecdd ), hex( 0xf2ecdd ) },//Neon
	};
	static_assert( sizeof( light ) / sizeof( light[ 0 ] ) == static_cast< size_t >( Palette::Count ), "one row per palette" );
	static_assert( sizeof( ink ) / sizeof( ink[ 0 ] ) == static_cast< size_t >( Palette::Count ), "one row per palette" );
	const int i = std::clamp( palette, 0, static_cast< int >( Palette::Count ) - 1 );
	return paper ? ink[ i ] : light[ i ];
}

Rgb PaperColour()
{
	return hex( 0xf2ecdd );
}

const char* BackgroundName( int index )
{
	static const char* const names[] = { "Black", "Paper", "Gradient" };
	return names[ std::clamp( index, 0, static_cast< int >( Background::Count ) - 1 ) ];
}

const char* SignalName( int index )
{
	static const char* const names[] = { "Audio", "Clip Row", "Both" };
	return names[ std::clamp( index, 0, static_cast< int >( Signal::Count ) - 1 ) ];
}

const char* CompositeName( int index )
{
	static const char* const names[] = { "Over", "Terrain Only" };
	return names[ std::clamp( index, 0, static_cast< int >( Composite::Count ) - 1 ) ];
}

double GainFromParam( float v ) { return linear( v, -24.0, 36.0 ); }
float ParamFromGain( double db ) { return unlinear( db, -24.0, 36.0 ); }
int RidgesFromParam( float v ) { return static_cast< int >( std::lround( geometric( v, 16.0, kMaxRidges ) ) ); }
float ParamFromRidges( int ridges ) { return ungeometric( ridges, 16.0, kMaxRidges ); }
double SliceFromParam( float v ) { return geometric( v, 0.02, 1.0 ); }
float ParamFromSlice( double seconds ) { return ungeometric( seconds, 0.02, 1.0 ); }
int DetailFromParam( float v ) { return static_cast< int >( std::lround( geometric( v, 64.0, 512.0 ) ) ); }
float ParamFromDetail( int points ) { return ungeometric( points, 64.0, 512.0 ); }
double LowFromParam( float v ) { return geometric( v, 20.0, 500.0 ); }
float ParamFromLow( double hz ) { return ungeometric( hz, 20.0, 500.0 ); }
double HighFromParam( float v ) { return geometric( v, 1000.0, 20000.0 ); }
float ParamFromHigh( double hz ) { return ungeometric( hz, 1000.0, 20000.0 ); }
double FloorFromParam( float v ) { return linear( v, -120.0, -24.0 ); }
float ParamFromFloor( double db ) { return unlinear( db, -120.0, -24.0 ); }
double HeightFromParam( float v ) { return clamp01( v ); }
double SmoothFromParam( float v ) { return linear( v, 0.0, kMaxSmoothOctaves ); }
float ParamFromSmooth( double octaves ) { return unlinear( octaves, 0.0, kMaxSmoothOctaves ); }
bool FlatFromParam( float v ) { return v >= kFlatFrom; }
double TiltFromParam( float v ) { return linear( std::min( 1.0f, v / kFlatFrom ), 5.0, 75.0 ); }
float ParamFromTilt( double degrees ) { return kFlatFrom * unlinear( degrees, 5.0, 75.0 ) * 0.999999f; }
double CamHeightFromParam( float v ) { return geometric( v, 0.15, 2.5 ); }
float ParamFromCamHeight( double units ) { return ungeometric( units, 0.15, 2.5 ); }
double FovFromParam( float v ) { return linear( v, 15.0, 100.0 ); }
float ParamFromFov( double degrees ) { return unlinear( degrees, 15.0, 100.0 ); }
double SwayFromParam( float v ) { return linear( v, 0.0, 0.4 ); }
float ParamFromSway( double widths ) { return unlinear( widths, 0.0, 0.4 ); }
double LineWidthFromParam( float v ) { return geometric( v, 0.5, 6.0 ); }
float ParamFromLineWidth( double pixels ) { return ungeometric( pixels, 0.5, 6.0 ); }
double FillFromParam( float v ) { return clamp01( v ); }
double GlowFromParam( float v ) { return clamp01( v ); }
double HueFromParam( float v ) { return linear( v, 0.0, 360.0 ); }
double FadeFromParam( float v ) { return v <= 0.0f ? 0.0 : geometric( v, 30.0, 0.5 ); }
float ParamFromFade( double seconds ) { return seconds <= 0.0 ? 0.0f : std::max( 1e-6f, ungeometric( seconds, 30.0, 0.5 ) ); }
double GrainFromParam( float v ) { return clamp01( v ); }
double ScanRowFromParam( float v ) { return clamp01( v ); }
double MixFromParam( float v ) { return clamp01( v ); }

std::string DisplayOf( unsigned int id, float v )
{
	char buffer[ 48 ] = {};
	switch( id )
	{
	case PT_GAIN: std::snprintf( buffer, sizeof( buffer ), "%+.1f dB", GainFromParam( v ) ); break;
	case PT_RIDGES: std::snprintf( buffer, sizeof( buffer ), "%d", RidgesFromParam( v ) ); break;
	case PT_SLICE: std::snprintf( buffer, sizeof( buffer ), "%.3f s", SliceFromParam( v ) ); break;
	case PT_DETAIL: std::snprintf( buffer, sizeof( buffer ), "%d points", DetailFromParam( v ) ); break;
	case PT_LOW: std::snprintf( buffer, sizeof( buffer ), "%.0f Hz", LowFromParam( v ) ); break;
	case PT_HIGH: std::snprintf( buffer, sizeof( buffer ), "%.0f Hz", HighFromParam( v ) ); break;
	case PT_FLOOR: std::snprintf( buffer, sizeof( buffer ), "%.0f dB", FloorFromParam( v ) ); break;
	case PT_SMOOTH: std::snprintf( buffer, sizeof( buffer ), "%.3f oct", SmoothFromParam( v ) ); break;
	case PT_TILT:
		if( FlatFromParam( v ) )
			return "Flat";
		std::snprintf( buffer, sizeof( buffer ), "%.1f\xC2\xB0", TiltFromParam( v ) );
		break;
	case PT_CAM_HEIGHT: std::snprintf( buffer, sizeof( buffer ), "%.2f", CamHeightFromParam( v ) ); break;
	case PT_SWAY: std::snprintf( buffer, sizeof( buffer ), "%.2f widths", SwayFromParam( v ) ); break;
	case PT_FOV: std::snprintf( buffer, sizeof( buffer ), "%.0f\xC2\xB0", FovFromParam( v ) ); break;
	case PT_LINE_WIDTH: std::snprintf( buffer, sizeof( buffer ), "%.2f px @1080", LineWidthFromParam( v ) ); break;
	case PT_HUE: std::snprintf( buffer, sizeof( buffer ), "%.0f\xC2\xB0", HueFromParam( v ) ); break;
	case PT_FADE:
		if( FadeFromParam( v ) <= 0.0 )
			return "Off";
		std::snprintf( buffer, sizeof( buffer ), "%.2f s", FadeFromParam( v ) );
		break;
	default: return {};
	}
	return buffer;
}

} // namespace ridgeline
