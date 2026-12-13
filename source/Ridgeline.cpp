#include "Ridgeline.h"

#include "Diag.h"
#include "GLState.h"
#include "Shaders.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

using namespace ffglex;

namespace ridgeline
{
namespace
{
constexpr double kPi = 3.14159265358979323846;

std::string glStringOrUnknown( GLenum name )
{
	const GLubyte* value = glGetString( name );
	return value ? reinterpret_cast< const char* >( value ) : "unknown";
}

double wallSeconds()
{
	using namespace std::chrono;
	static const steady_clock::time_point start = steady_clock::now();
	return duration_cast< duration< double > >( steady_clock::now() - start ).count();
}

constexpr int kClockVotes = 4;
/// Host seconds. A bigger forward step, or any backward one, is a jump -- a
/// clip trigger or a scrub -- and no time passes across it.
constexpr double kMaxFrameDelta = 1.0;
/// A slice boundary is crossed when the position passes it by this; the
/// positions are sums of doubles, and 0.1 s slices at 1/120 s frames would
/// otherwise land a hair short of a boundary they should reach exactly.
constexpr double kBoundaryEpsilon = 1.0e-9;
/// Slice Sync: a jump of more than this many slices at once is a new place
/// in the host's transport, not time passing: the grid is re-anchored.
constexpr double kSyncJump = 64.0;
/// How long the (time, position) record runs back, seconds.
constexpr double kRecordSeconds = 2.0;

GLint location( FFGLShader& shader, const char* name )
{
	return glGetUniformLocation( shader.GetGLID(), name );
}
void setInt( FFGLShader& shader, const char* name, int value )
{
	glUniform1i( location( shader, name ), value );
}
void setUint( FFGLShader& shader, const char* name, unsigned int value )
{
	glUniform1ui( location( shader, name ), value );
}
void setFloat( FFGLShader& shader, const char* name, double value )
{
	glUniform1f( location( shader, name ), static_cast< float >( value ) );
}
void setVec2( FFGLShader& shader, const char* name, double x, double y )
{
	glUniform2f( location( shader, name ), static_cast< float >( x ), static_cast< float >( y ) );
}
void setIvec2( FFGLShader& shader, const char* name, int x, int y )
{
	glUniform2i( location( shader, name ), x, y );
}
void setVec3( FFGLShader& shader, const char* name, double x, double y, double z )
{
	glUniform3f( location( shader, name ), static_cast< float >( x ), static_cast< float >( y ), static_cast< float >( z ) );
}
void setColour( FFGLShader& shader, const char* name, const Rgb& c )
{
	setVec3( shader, name, c.r, c.g, c.b );
}
void setMat3( FFGLShader& shader, const char* name, const double m[ 9 ] )
{
	float f[ 9 ];
	for( int i = 0; i < 9; ++i )
		f[ i ] = static_cast< float >( m[ i ] );
	glUniformMatrix3fv( location( shader, name ), 1, GL_TRUE, f );
}

void bindUnit( int unit, GLuint texture )
{
	glActiveTexture( static_cast< GLenum >( GL_TEXTURE0 + unit ) );
	glBindTexture( GL_TEXTURE_2D, texture );
	glActiveTexture( GL_TEXTURE0 );
}

/// Unbind units 0 .. count-1 and leave unit 0 active.
void unbindUnits( int count )
{
	for( int unit = count - 1; unit >= 0; --unit )
	{
		glActiveTexture( static_cast< GLenum >( GL_TEXTURE0 + unit ) );
		glBindTexture( GL_TEXTURE_2D, 0 );
	}
	glActiveTexture( GL_TEXTURE0 );
}

void drawInto( PassBuffer& buffer )
{
	glBindFramebuffer( GL_FRAMEBUFFER, buffer.GetGLID() );
	glViewport( 0, 0, static_cast< GLsizei >( buffer.GetWidth() ), static_cast< GLsizei >( buffer.GetHeight() ) );
}

/// Rodrigues' rotation about the grey axis: a hue turn that keeps grey grey.
void hueMatrix( double degrees, double m[ 9 ] )
{
	const double a = degrees * kPi / 180.0, c = std::cos( a ), s = std::sin( a ), k = 1.0 / std::sqrt( 3.0 );
	const double t = 1.0 - c;
	const double u[ 3 ] = { k, k, k };
	for( int r = 0; r < 3; ++r )
		for( int col = 0; col < 3; ++col )
			m[ r * 3 + col ] = ( r == col ? c : 0.0 ) + t * u[ r ] * u[ col ];
	m[ 1 ] -= s * u[ 2 ];
	m[ 2 ] += s * u[ 1 ];
	m[ 3 ] += s * u[ 2 ];
	m[ 5 ] -= s * u[ 0 ];
	m[ 6 ] -= s * u[ 1 ];
	m[ 7 ] += s * u[ 0 ];
}

GLuint makeLayerTexture( int width, int height, GLint filter )
{
	GLuint t = 0;
	glGenTextures( 1, &t );
	glBindTexture( GL_TEXTURE_2D, t );
	glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, nullptr );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
	glBindTexture( GL_TEXTURE_2D, 0 );
	return t;
}
} // namespace

static_assert( PT_COUNT_ALL - PT_ABOUT_TEXT == stoatworks::about::kParamCount,
               "the About run no longer matches StoatworksAbout.h" );

//---------------------------------------------------------------------------
RidgelinePlugin::RidgelinePlugin( bool effect ) :
	isEffect( effect ),
	hostOrder( HostOrder( effect ) ),
	hostPower( spectrum::kGrid, 0.0f ),
	raw( static_cast< size_t >( kRows ) * spectrum::kGrid, 0.0f ),
	smoothed( static_cast< size_t >( kRows ) * spectrum::kGrid, 0.0f ),
	dirtyRows( kRows, 1 ),
	sum( spectrum::kGrid, 0.0 ),
	lastAnalysis( spectrum::kGrid, 0.0f )
{
	SetMinInputs( isEffect ? 1 : 0 );
	SetMaxInputs( isEffect ? 1 : 0 );
	SetTimeSupported( true );

	std::fill( std::begin( idToHost ), std::end( idToHost ), -1 );
	for( size_t i = 0; i < hostOrder.size(); ++i )
		idToHost[ hostOrder[ i ] ] = static_cast< int >( i );

	//-------------------------------------------------------------------
	// Defaults FIRST, every one, before a single declaration: the SDK's
	// instantiate sweep pushes the DECLARED defaults into every instance.
	// Chosen by looking (docs/looks/, AGENTS.md "Defaults").
	//
	// The source: white ridges on black, a ridge every 1/20 s, 96 of them
	// (4.8 s of sound), seen from a little above.
	// The Over: the clip's own rows as the terrain, white on black, lower and
	// coarser than the source's: a clip's row is far busier than a spectrum,
	// and at the source's 0.5 and 256 points it piles into a wall
	// (docs/looks/over-clip.png against over-clip-source-shape.png).
	//-------------------------------------------------------------------
	params[ PT_INPUT ]       = 0.0f;
	params[ PT_RESCAN ]      = 0.0f;
	params[ PT_CHANNEL ]     = static_cast< float >( Channel::Both );
	params[ PT_FFT_LAW ]     = static_cast< float >( FftLaw::LinearMagnitude );
	params[ PT_GAIN ]        = ParamFromGain( 0.0 );
	params[ PT_RIDGES ]      = ParamFromRidges( 96 );
	params[ PT_SLICE ]       = ParamFromSlice( 0.05 );
	params[ PT_SLICE_SYNC ]  = static_cast< float >( SliceSync::Off );
	params[ PT_DETAIL ]      = ParamFromDetail( isEffect ? 128 : 256 );
	params[ PT_LOW ]         = ParamFromLow( 30.0 );
	params[ PT_HIGH ]        = ParamFromHigh( 12000.0 );
	params[ PT_FLOOR ]       = ParamFromFloor( -80.0 );
	params[ PT_HEIGHT ]      = isEffect ? 0.3f : 0.5f;
	params[ PT_SMOOTH ]      = ParamFromSmooth( 0.05 );
	params[ PT_FREEZE ]      = 0.0f;
	params[ PT_TILT ]        = ParamFromTilt( 25.0 );
	params[ PT_CAM_HEIGHT ]  = ParamFromCamHeight( 1.1 );
	params[ PT_FOV ]         = ParamFromFov( 50.0 );
	params[ PT_SWAY ]        = ParamFromSway( 0.02 );
	params[ PT_LINE_WIDTH ]  = ParamFromLineWidth( 1.6 );
	params[ PT_FILL ]        = 1.0f;
	params[ PT_GLOW ]        = 0.2f;
	params[ PT_COLOUR_BY ]   = static_cast< float >( ColourBy::Line );
	params[ PT_PALETTE ]     = static_cast< float >( Palette::Moon );
	params[ PT_HUE ]         = 0.0f;
	params[ PT_FADE ]        = ParamFromFade( 8.0 );
	params[ PT_BACKGROUND ]  = static_cast< float >( Background::Black );
	params[ PT_GRAIN ]       = 0.0f;
	params[ PT_SIGNAL ]      = static_cast< float >( Signal::ClipRow );
	params[ PT_SCAN_ROW ]    = 0.5f;
	params[ PT_COMPOSITE ]   = static_cast< float >( Composite::TerrainOnly );
	params[ PT_MIX ]         = 1.0f;

	auto option = [ this ]( unsigned int host, const char* name, float value, int count, auto nameOf ) {
		SetOptionParamInfo( host, name, static_cast< unsigned int >( count ), value );
		for( int i = 0; i < count; ++i )
			SetParamElementInfo( host, static_cast< unsigned int >( i ), nameOf( i ), static_cast< float >( i ) );
	};
	for( unsigned int host = 0; host < hostOrder.size(); ++host )
	{
		const unsigned int id = hostOrder[ host ];
		const char* name      = NameOf( id );
		switch( id )
		{
		case PT_INPUT:
		{
			//The device menu (spasis's shape, earshot's keys). The range covers
			//the keys (23 bits) for any host that clamps an option to it.
			SetOptionParamInfo( host, name, kInputSlots, 0.0f );
			const auto& slots = audio.Slots();
			for( int i = 0; i < kInputSlots; ++i )
				SetParamElementInfo( host, static_cast< unsigned int >( i ), slots[ static_cast< size_t >( i ) ].label.c_str(),
				                     slots[ static_cast< size_t >( i ) ].value );
			SetParamRange( host, 0.0f, 8388608.0f );
			break;
		}
		case PT_CHANNEL: option( host, name, params[ id ], static_cast< int >( Channel::Count ), ChannelName ); break;
		case PT_FFT_LAW: option( host, name, params[ id ], static_cast< int >( FftLaw::Count ), FftLawName ); break;
		case PT_SLICE_SYNC: option( host, name, params[ id ], static_cast< int >( SliceSync::Count ), SliceSyncName ); break;
		case PT_COLOUR_BY: option( host, name, params[ id ], ColourByCount( isEffect ), ColourByName ); break;
		case PT_PALETTE: option( host, name, params[ id ], static_cast< int >( Palette::Count ), PaletteName ); break;
		case PT_BACKGROUND: option( host, name, params[ id ], static_cast< int >( Background::Count ), BackgroundName ); break;
		case PT_SIGNAL: option( host, name, params[ id ], static_cast< int >( Signal::Count ), SignalName ); break;
		case PT_COMPOSITE: option( host, name, params[ id ], static_cast< int >( Composite::Count ), CompositeName ); break;
		case PT_RESCAN: SetParamInfo( host, name, FF_TYPE_EVENT, false ); break;
		case PT_FREEZE: SetParamInfo( host, name, FF_TYPE_BOOLEAN, false ); break;
		case PT_AUDIO:
			//Resolume's FFT: an audio-source picker, 64 bins written every
			//frame. The fallback's only input.
			SetBufferParamInfo( host, name, kHostBins, FF_USAGE_FFT );
			for( int i = 0; i < kHostBins; ++i )
				SetParamElementInfo( host, static_cast< unsigned int >( i ), "", 0.0f );
			break;
		case PT_ABOUT_TEXT: SetParamInfo( host, "About", FF_TYPE_TEXT, stoatworks::about::defaultText() ); break;
		default:
			if( id > PT_ABOUT_TEXT )
				SetParamInfo( host, stoatworks::about::buttons()[ id - PT_ABOUT_TEXT - 1 ].label, FF_TYPE_EVENT, false );
			else
				SetParamInfo( host, name, FF_TYPE_STANDARD, params[ id ] );
			break;
		}
		SetParamGroup( host, GroupOf( id ) );
	}
}

//---------------------------------------------------------------------------
FFResult RidgelinePlugin::InitGL( const FFGLViewportStruct* vp )
{
	diag::init();
	diag::info( std::string( "GL vendor=" ) + glStringOrUnknown( GL_VENDOR ) + " renderer="
	            + glStringOrUnknown( GL_RENDERER ) + " version=" + glStringOrUnknown( GL_VERSION ) );

	using namespace shaders;
	const std::string quadVertex    = Assemble( false, { kQuadVertex } );
	const std::string terrainVertex = Assemble( isEffect, { kGround, kTerrain, kTerrainVertex } );
	struct Stage
	{
		FFGLShader* shader;
		const std::string* vertex;
		std::string fragment;
		const char* name;
		bool needed;
	};
	const Stage stages[] = {
		{ &groundShader, &quadVertex, Assemble( isEffect, { kGround, kGroundFragment } ), "ground", true },
		{ &terrainShader, &terrainVertex, Assemble( isEffect, { kGround, kTerrainFragment } ), "terrain", true },
		{ &blurShader, &quadVertex, Assemble( false, { kBlurFragment } ), "blur", true },
		{ &compositeShader, &quadVertex, Assemble( isEffect, { kHash, kGround, kCompositeFragment } ), "composite", true },
		{ &probeShader, &quadVertex, Assemble( isEffect, { kTerrain, kProbeFragment } ), "probe", true },
		{ &scanShader, &quadVertex, Assemble( false, { kScanFragment } ), "scan", isEffect },
	};
	for( const Stage& stage : stages )
	{
		if( !stage.needed || stage.shader->Compile( stage.vertex->c_str(), stage.fragment.c_str() ) )
			continue;
		diag::error( std::string( "the " ) + stage.name + " shader failed to compile - the plugin will do nothing" );
		FFGLLog::LogToHost( "Ridgeline: shader failed to compile" );
		DeInitGL();
		return FF_FAIL;
	}
	if( !quad.Initialise() )
	{
		diag::error( "quad geometry failed to initialise" );
		DeInitGL();
		return FF_FAIL;
	}
	glGenVertexArrays( 1, &emptyVao );
	historyUploaded = false;
	diag::info( isEffect ? "initialised (Over)" : "initialised (source)" );
	return CFFGLPlugin::InitGL( vp );
}

//---------------------------------------------------------------------------
void RidgelinePlugin::UpdateClock()
{
	const double wallNow = wallSeconds();
	if( wallStart < 0.0 )
		wallStart = wallNow;
	const double rawTime = hostTime;

	//Resolume sends milliseconds through SetTime and harnesses send seconds:
	//vote on the unit against the wall clock (rosette's code, via eddy), and
	//run on the wall clock until it is settled.
	if( clockScale == 0.0 && rawTime >= 0.0 && lastRawTime >= 0.0 && lastWallTime >= 0.0 )
	{
		const double hostDelta = rawTime - lastRawTime;
		const double wallDelta = wallNow - lastWallTime;
		if( hostDelta > 0.0 && wallDelta >= 0.0005 )
		{
			const double ratio = hostDelta / wallDelta;
			if( ratio > 0.1 && ratio < 10.0 )
				++secondsVotes;
			else if( ratio > 100.0 && ratio < 10000.0 )
				++millisVotes;
			if( secondsVotes >= kClockVotes || millisVotes >= kClockVotes )
			{
				clockScale  = millisVotes > secondsVotes ? 0.001 : 1.0;
				settledJump = true;
				diag::info( clockScale < 1.0 ? "host clock is in milliseconds" : "host clock is in seconds" );
			}
		}
	}
	if( rawTime >= 0.0 )
		lastRawTime = rawTime;
	lastWallTime = wallNow;
	now          = ( rawTime >= 0.0 && clockScale != 0.0 ) ? rawTime * clockScale : wallNow - wallStart;
}

//---------------------------------------------------------------------------
// The history.
//---------------------------------------------------------------------------
void RidgelinePlugin::Accumulate( const float* power, double w )
{
	if( w <= 0.0 )
		return;
	if( ( testFlags & kTestLastHop ) != 0 )
	{
		//The negative: the ridge is whatever came last.
		for( int k = 0; k < spectrum::kGrid; ++k )
			sum[ k ] = power[ k ];
		weight = 1.0;
	}
	else
	{
		for( int k = 0; k < spectrum::kGrid; ++k )
			sum[ k ] += w * power[ k ];
		weight += w;
	}
	std::copy( power, power + spectrum::kGrid, lastAnalysis.begin() );
}

void RidgelinePlugin::CloseSlice()
{
	//The ridge being taken becomes ridge 0: the mean of every analysis frame
	//in its slice (a slice with none holds the last analysis).
	float* row = raw.data() + static_cast< size_t >( head ) * spectrum::kGrid;
	for( int k = 0; k < spectrum::kGrid; ++k )
		row[ k ] = weight > 0.0 ? static_cast< float >( sum[ k ] / weight ) : lastAnalysis[ k ];
	if( ( testFlags & kTestNoiseFloor ) != 0 )
		for( int k = 0; k < spectrum::kGrid; ++k )
			row[ k ] += 1.0e-10f;
	dirtyRows[ static_cast< size_t >( head ) ] = 1;
	head = ( head + 1 ) % kRows;
	++sliceIndex;
	++frameState.closedThisFrame;
	std::fill( sum.begin(), sum.end(), 0.0 );
	weight = 0.0;
}

double RidgelinePlugin::PositionAt( double t ) const
{
	if( record.empty() )
		return displayed;
	if( t >= record.back().first )
		return record.back().second;
	if( t <= record.front().first )
		return record.front().second;
	//The record is short (a frame each, two seconds): a scan from the back.
	for( size_t i = record.size() - 1; i > 0; --i )
	{
		const auto& a = record[ i - 1 ];
		const auto& b = record[ i ];
		if( t >= a.first )
		{
			const double span = b.first - a.first;
			return span > 0.0 ? a.second + ( b.second - a.second ) * ( t - a.first ) / span : b.second;
		}
	}
	return record.front().second;
}

void RidgelinePlugin::CloseTo( double position )
{
	//More slices than the ring holds at once (a long Slice Sync jump): the
	//ones that would be overwritten in this same frame are skipped.
	const long long target = static_cast< long long >( std::floor( position + kBoundaryEpsilon ) );
	if( target - sliceIndex > kRows )
		sliceIndex = target - kRows;
	while( target > sliceIndex )
		CloseSlice();
}

void RidgelinePlugin::Advance( double dt, bool device )
{
	const bool frozen   = params[ PT_FREEZE ] > 0.5f;
	frameState.closedThisFrame = 0;
	frameState.hopsThisFrame   = 0;
	frameState.fromDevice      = device;
	frameState.tapSamples      = static_cast< int >( tapSamples.size() );
	clockTime += dt;

	//-------------------------------------------------------------------
	// The analysis: hops from a device, placed in time by their windows'
	// centres; or the host's bins, for this frame.
	//-------------------------------------------------------------------
	if( device )
	{
		const int rate = audio.TapRate();
		if( audio.Generation() != analysedGeneration || rate != analysedRate || analyser.Rate() != rate )
		{
			analyser.Start( rate );
			analysedGeneration = audio.Generation();
			analysedRate       = rate;
			pending.clear();
		}
		hops.clear();
		analyser.Push( tapSamples.data(), static_cast< int >( tapSamples.size() ), hops );
		frameState.hopsThisFrame = static_cast< int >( hops.size() );
		for( spectrum::Hop& h : hops )
		{
			const double age = static_cast< double >( analyser.Pushed() - h.centre ) / rate;
			pending.push_back( { clockTime - age, std::move( h.power ) } );
		}
	}
	else
	{
		pending.clear();
		analysedGeneration = 0xffffffffu;
	}

	if( frozen )
	{
		//Freeze: nothing is taken, nothing scrolls, the camera holds. The tap
		//is still read (and its hops dropped), so the terrain resumes from
		//the sound of the moment it is released.
		pending.clear();
		if( ( testFlags & kTestFreezeScrolls ) != 0 )
		{
			//The negative: the scroll runs on under Freeze.
			const double s = SliceFromParam( params[ PT_SLICE ] );
			displayed      = std::min( displayed + dt / s, static_cast< double >( sliceIndex ) + 0.999999 );
		}
		//The terrain holds where it is drawn: the clock's lead over it (the
		//analysis's latency) is given back, so the release does not jump.
		progress = displayed;
		record.clear();
		lastSyncValid = false;
		frameState.progress = displayed;
		frameState.phase    = std::max( 0.0, displayed - static_cast< double >( sliceIndex ) );
		return;
	}
	swayPhase += dt;

	//-------------------------------------------------------------------
	// Where the terrain is: slices elapsed. Off: wall seconds over Slice.
	// Synced: the host's beats over the period, on the beat grid (an integer
	// offset keeps the count running across a re-anchor).
	//-------------------------------------------------------------------
	const double sliceSeconds = SliceFromParam( params[ PT_SLICE ] );
	const int sync            = OptionIndex( params[ PT_SLICE_SYNC ], static_cast< int >( SliceSync::Count ) );
	const double period       = SliceSyncBeats( sync );
	ownBeats += dt * 120.0 / 60.0;
	double next = progress + dt / sliceSeconds;
	if( period > 0.0 )
	{
		const bool hostTempo = beatSeen && ( testFlags & kTestSyncOwnClock ) == 0;
		const double beats   = hostTempo ? ( barsCounted + hostBarPhase ) * 4.0 : ownBeats;
		const double raw     = beats / period;
		double q             = raw + syncOffset;
		if( !lastSyncValid || period != lastPeriod || q < progress - 1.0e-9 || q - progress > kSyncJump )
		{
			syncOffset = std::ceil( progress - raw - 1.0e-9 );
			q          = raw + syncOffset;
			diag::info( "slice sync anchored to the beat grid" );
		}
		lastSyncValid = true;
		lastPeriod    = period;
		next          = q;
	}
	else
		lastSyncValid = false;
	progress = std::max( progress, next );
	record.emplace_back( clockTime, progress );
	while( !record.empty() && record.front().first < clockTime - kRecordSeconds )
		record.pop_front();

	//-------------------------------------------------------------------
	// The terrain's own position runs behind by the analysis's latency (a
	// window's half and two hops), so that every hop centred in a slice has
	// arrived before the slice is closed. The host's bins have none here.
	//-------------------------------------------------------------------
	const double delay = device ? ( spectrum::kWindow / 2 + 2 * spectrum::kHop ) / static_cast< double >( std::max( 1, audio.TapRate() ) ) : 0.0;
	const double target = std::max( displayed, PositionAt( clockTime - delay ) );

	if( device )
	{
		size_t used = 0;
		for( ; used < pending.size() && pending[ used ].first <= clockTime - delay; ++used )
		{
			const double at = std::max( displayed, PositionAt( pending[ used ].first ) );
			CloseTo( at );
			Accumulate( pending[ used ].second.data(), 1.0 );
		}
		pending.erase( pending.begin(), pending.begin() + static_cast< long >( used ) );
		CloseTo( target );
	}
	else
	{
		//This frame's bins cover [ displayed, target ): each slice gets them
		//weighted by its share of the interval.
		spectrum::HostToGrid( bins, binCount, static_cast< FftLaw >( OptionIndex( params[ PT_FFT_LAW ], static_cast< int >( FftLaw::Count ) ) ),
		                      audio.HostRate(), faults, hostPower.data() );
		double from = displayed;
		while( from < target )
		{
			const double edge = static_cast< double >( sliceIndex + 1 );
			const double to   = std::min( target, edge );
			Accumulate( hostPower.data(), to - from );
			from = to;
			if( to + kBoundaryEpsilon >= edge )
				CloseSlice();
			else
				break;
		}
		CloseTo( target );
	}
	displayed = target;

	frameState.progress     = displayed;
	frameState.phase        = std::clamp( displayed - static_cast< double >( sliceIndex ), 0.0, 1.0 );
	frameState.sliceIndex   = sliceIndex;
	frameState.sliceSeconds = sliceSeconds;
	frameState.head         = head;
}

void RidgelinePlugin::UploadHistory()
{
	//The live row: the running mean, every frame.
	{
		float* row = raw.data() + static_cast< size_t >( head ) * spectrum::kGrid;
		for( int k = 0; k < spectrum::kGrid; ++k )
			row[ k ] = weight > 0.0 ? static_cast< float >( sum[ k ] / weight ) : lastAnalysis[ k ];
		if( ( testFlags & kTestNoiseFloor ) != 0 )
			for( int k = 0; k < spectrum::kGrid; ++k )
				row[ k ] += 1.0e-10f;
		dirtyRows[ static_cast< size_t >( head ) ] = 1;
	}
	const double sigma = SmoothFromParam( params[ PT_SMOOTH ] );
	if( std::fabs( sigma - smoothedSigma ) > 1.0e-6 )
	{
		smoothedSigma = sigma;
		allDirty      = true;
	}
	if( !historyUploaded )
		allDirty = true;
	//Rows of floats are 4-byte aligned whatever the host's unpack state; the
	//host's alignment is put back.
	GLint hostAlignment = 4;
	glGetIntegerv( GL_UNPACK_ALIGNMENT, &hostAlignment );
	glPixelStorei( GL_UNPACK_ALIGNMENT, 4 );
	glBindTexture( GL_TEXTURE_2D, audioHist.TextureID() );
	for( int r = 0; r < kRows; ++r )
	{
		if( !allDirty && dirtyRows[ static_cast< size_t >( r ) ] == 0 )
			continue;
		const size_t at = static_cast< size_t >( r ) * spectrum::kGrid;
		spectrum::SmoothRow( raw.data() + at, smoothed.data() + at, smoothedSigma );
		if( !allDirty )
			glTexSubImage2D( GL_TEXTURE_2D, 0, 0, r, spectrum::kGrid, 1, GL_RED, GL_FLOAT, smoothed.data() + at );
		dirtyRows[ static_cast< size_t >( r ) ] = 0;
	}
	if( allDirty )
		glTexSubImage2D( GL_TEXTURE_2D, 0, 0, 0, spectrum::kGrid, kRows, GL_RED, GL_FLOAT, smoothed.data() );
	glBindTexture( GL_TEXTURE_2D, 0 );
	glPixelStorei( GL_UNPACK_ALIGNMENT, hostAlignment );
	allDirty        = false;
	historyUploaded = true;
}

//---------------------------------------------------------------------------
// GL targets. The history's textures are fixed-size and never follow the
// raster: a resize redraws the same terrain.
//---------------------------------------------------------------------------
bool RidgelinePlugin::EnsureTargets( int width, int height )
{
	const GLuint before = audioHist.TextureID();
	if( !audioHist.Ensure( spectrum::kGrid, kRows, GL_R32F, PassBuffer::Sampling::Nearest ) )
		return false;
	if( audioHist.TextureID() != before )
		historyUploaded = false;
	if( isEffect && !clipHist.Ensure( spectrum::kGrid, kRows, GL_RGBA32F, PassBuffer::Sampling::Nearest ) )
		return false;
	if( width != layerW || height != layerH || layerFbo == 0 )
	{
		ReleaseLayer();
		layerPicture = makeLayerTexture( width, height, GL_NEAREST );
		layerLines   = makeLayerTexture( width, height, GL_LINEAR );
		glGenFramebuffers( 1, &layerFbo );
		glBindFramebuffer( GL_FRAMEBUFFER, layerFbo );
		glFramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, layerPicture, 0 );
		glFramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, layerLines, 0 );
		const GLenum attachments[ 2 ] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };
		glDrawBuffers( 2, attachments );
		const bool complete = glCheckFramebufferStatus( GL_FRAMEBUFFER ) == GL_FRAMEBUFFER_COMPLETE;
		if( !complete )
		{
			diag::error( "the layer's framebuffer is incomplete" );
			ReleaseLayer();
			return false;
		}
		layerW = width;
		layerH = height;
	}
	const int hw = std::max( 1, width / 2 ), hh = std::max( 1, height / 2 );
	return glowTmp.Ensure( hw, hh, GL_RGBA16F, PassBuffer::Sampling::Linear )
	       && glow.Ensure( hw, hh, GL_RGBA16F, PassBuffer::Sampling::Linear );
}

void RidgelinePlugin::ReleaseLayer()
{
	if( layerFbo != 0 )
		glDeleteFramebuffers( 1, &layerFbo );
	for( GLuint* t : { &layerPicture, &layerLines } )
		if( *t != 0 )
			glDeleteTextures( 1, t );
	layerFbo = layerPicture = layerLines = 0;
	layerW = layerH = 0;
}

//---------------------------------------------------------------------------
// The uniforms the terrain's functions read (kGround and kTerrain), for the
// draw and the probe alike.
//---------------------------------------------------------------------------
void RidgelinePlugin::SetTerrainUniforms( FFGLShader& s, int width, int height )
{
	const bool paper  = OptionIndex( params[ PT_BACKGROUND ], static_cast< int >( Background::Count ) ) == static_cast< int >( Background::Paper );
	const int palette = OptionIndex( params[ PT_PALETTE ], static_cast< int >( Palette::Count ) );
	const PaletteStops stops = Stops( palette, paper );
	const int ridges  = RidgesFromParam( params[ PT_RIDGES ] );
	const int points  = DetailFromParam( params[ PT_DETAIL ] );
	const double low  = LowFromParam( params[ PT_LOW ] ), high = HighFromParam( params[ PT_HIGH ] );
	const camera::Setup& cam = frameState.camera;

	setInt( s, "Ground", GroundMode() );
	setColour( s, "PaperTone", PaperColour() );
	setColour( s, "GroundBottom", stops.groundBottom );
	setColour( s, "GroundTop", stops.groundTop );
	setVec2( s, "Raster", width, height );

	setInt( s, "AudioHist", 0 );
	setInt( s, "Rows", kRows );
	setInt( s, "Head", head );
	setInt( s, "Ridges", ridges );
	setInt( s, "Points", points );
	setFloat( s, "GridLow", spectrum::GridPoint( low ) );
	setFloat( s, "GridHigh", spectrum::GridPoint( high ) );
	setFloat( s, "LowHz", low );
	setFloat( s, "HighHz", high );
	setInt( s, "LinearAxis", ( testFlags & kTestLinearAxis ) != 0 ? 1 : 0 );
	setFloat( s, "GainDb", GainFromParam( params[ PT_GAIN ] ) );
	setFloat( s, "FloorDb", FloorFromParam( params[ PT_FLOOR ] ) );
	setFloat( s, "Rise", camera::kMaxHeight * HeightFromParam( params[ PT_HEIGHT ] ) );
	setFloat( s, "Phase", frameState.phase );
	setFloat( s, "Spacing", camera::kDepth / ridges );
	setInt( s, "Signal", isEffect ? OptionIndex( params[ PT_SIGNAL ], static_cast< int >( Signal::Count ) ) : 0 );
	setInt( s, "Flat", cam.flat ? 1 : 0 );
	setVec3( s, "CamPos", cam.position[ 0 ], cam.position[ 1 ], cam.position[ 2 ] );
	setFloat( s, "SinT", cam.sinT );
	setFloat( s, "CosT", cam.cosT );
	setFloat( s, "TanHalf", cam.tanHalf );
	setFloat( s, "Aspect", cam.aspect );
	setFloat( s, "Sway", cam.sway );

	int colourMode = OptionIndex( params[ PT_COLOUR_BY ], ColourByCount( isEffect ) );
	if( testRidgeA != kNoTestRidge || testRidgeB != kNoTestRidge )
		colourMode = 9;
	setInt( s, "ColourMode", colourMode );
	setColour( s, "LineColour", stops.line );
	setColour( s, "RampLow", stops.low );
	setColour( s, "RampMid", stops.mid );
	setColour( s, "RampHigh", stops.high );
	double turn[ 9 ];
	hueMatrix( HueFromParam( params[ PT_HUE ] ), turn );
	setMat3( s, "HueTurn", turn );
	setInt( s, "TestRidgeA", testRidgeA );
	setInt( s, "TestRidgeB", testRidgeB );
	if( isEffect )
	{
		setInt( s, "ClipHist", 1 );
		setInt( s, "ClipLive", ( testFlags & kTestClipLive ) != 0 ? 1 : 0 );
	}
}

int RidgelinePlugin::GroundMode() const
{
	if( isEffect && OptionIndex( params[ PT_COMPOSITE ], static_cast< int >( Composite::Count ) ) == static_cast< int >( Composite::Over ) )
		return 3;
	return OptionIndex( params[ PT_BACKGROUND ], static_cast< int >( Background::Count ) );
}

//---------------------------------------------------------------------------
// The Over's scan: the clip's row into the rows of ClipHist this frame
// opened (the row being taken, and any that opened and closed inside it).
//---------------------------------------------------------------------------
void RidgelinePlugin::ScanRows( const FFGLTextureStruct* input, int first, int count )
{
	const int clipW = static_cast< int >( input->Width ), clipH = static_cast< int >( input->Height );
	const int fromTop = std::clamp( static_cast< int >( std::floor( ScanRowFromParam( params[ PT_SCAN_ROW ] ) * clipH ) ), 0, clipH - 1 );
	glBindFramebuffer( GL_FRAMEBUFFER, clipHist.GetGLID() );
	ScopedShaderBinding bind( scanShader.GetGLID() );
	FFGLShader& s = scanShader;
	bindUnit( 0, input->Handle );
	setInt( s, "ClipIn", 0 );
	setIvec2( s, "ClipSize", clipW, clipH );
	setInt( s, "ScanRowGL", clipH - 1 - fromTop );
	setInt( s, "Filtered", ( testFlags & kTestClipFiltered ) != 0 ? 1 : 0 );
	//The rows, as at most two runs of the ring.
	count = std::min( count, kRows );
	while( count > 0 )
	{
		const int run = std::min( count, kRows - first );
		glViewport( 0, first, spectrum::kGrid, run );
		quad.Draw();
		count -= run;
		first = ( first + run ) % kRows;
	}
	unbindUnits( 1 );
}

//---------------------------------------------------------------------------
FFResult RidgelinePlugin::ProcessOpenGL( ProcessOpenGLStruct* pgl )
{
	if( pgl == nullptr || !compositeShader.IsReady() )
		return FF_FAIL;
	const FFGLTextureStruct* input = nullptr;
	if( isEffect )
	{
		if( pgl->numInputTextures < 1 || pgl->inputTextures[ 0 ] == nullptr )
			return FF_FAIL;
		input = pgl->inputTextures[ 0 ];
	}

	ScopedGLState restore;
	const GLint* hostViewport = restore.saved.viewport;
	const int width           = input ? static_cast< int >( input->Width ) : hostViewport[ 2 ];
	const int height          = input ? static_cast< int >( input->Height ) : hostViewport[ 3 ];
	if( width <= 0 || height <= 0 )
		return FF_FAIL;
	glDisable( GL_BLEND );
	glDisable( GL_DEPTH_TEST );
	glDisable( GL_CULL_FACE );
	glDisable( GL_SCISSOR_TEST );
	frameState.width  = width;
	frameState.height = height;

	//-------------------------------------------------------------------
	// Time: the host's, as real elapsed seconds, frame to frame, in double.
	//-------------------------------------------------------------------
	UpdateClock();
	if( settledJump )
	{
		lastNow     = -1.0;
		settledJump = false;
	}
	double dt = 0.0;
	if( lastNow >= 0.0 )
	{
		const double step = now - lastNow;
		if( step >= 0.0 && step <= kMaxFrameDelta )
			dt = step;
	}
	lastNow = now;
	if( ( testFlags & kTestPerFrameClock ) != 0 && dt > 0.0 )
		dt = 1.0 / 60.0;//the bug: every frame is a sixtieth

	//-------------------------------------------------------------------
	// The sound: a device's tap, or the host's 64 bins.
	//-------------------------------------------------------------------
	if( !testBins )
	{
		binCount = 0;
		const int host = idToHost[ PT_AUDIO ];
		if( const ParamInfo* info = FindParamInfo( static_cast< FFUInt32 >( host ) ) )
		{
			binCount = static_cast< int >( std::min< size_t >( info->elements.size(), kHostBins ) );
			for( int i = 0; i < binCount; ++i )
				bins[ i ] = info->elements[ static_cast< size_t >( i ) ].value;
		}
	}
	faults.wrongLaw = ( testFlags & kTestWrongLaw ) != 0;
	audio.SetHostRate( hostRate.load( std::memory_order_relaxed ) );
	const Channel channel = static_cast< Channel >( OptionIndex( params[ PT_CHANNEL ], static_cast< int >( Channel::Count ) ) );
	const FftLaw law      = static_cast< FftLaw >( OptionIndex( params[ PT_FFT_LAW ], static_cast< int >( FftLaw::Count ) ) );
	const bool device     = audio.Pull( now, bins, binCount, channel, law, tapSamples );

	const int headBefore = head;
	Advance( dt, device );

	//-------------------------------------------------------------------
	// The camera.
	//-------------------------------------------------------------------
	const double swayX = SwayFromParam( params[ PT_SWAY ] ) * camera::kWidth * std::sin( 2.0 * kPi * swayPhase / kSwayPeriod );
	frameState.sway    = swayX;
	frameState.camera  = camera::Make( FlatFromParam( params[ PT_TILT ] ), TiltFromParam( params[ PT_TILT ] ),
	                                   CamHeightFromParam( params[ PT_CAM_HEIGHT ] ), FovFromParam( params[ PT_FOV ] ), swayX,
	                                   static_cast< double >( width ) / height );

	if( !EnsureTargets( width, height ) )
		return FF_FAIL;
	UploadHistory();

	if( isEffect && params[ PT_FREEZE ] <= 0.5f )
	{
		const int opened = head - headBefore + ( head < headBefore ? kRows : 0 );
		if( opened > 0 )
			ScanRows( input, ( headBefore + 1 ) % kRows, opened );
		else
			ScanRows( input, head, 1 );
	}

	//-------------------------------------------------------------------
	// The ground, then the terrain over it, back to front.
	//-------------------------------------------------------------------
	glBindFramebuffer( GL_FRAMEBUFFER, layerFbo );
	glViewport( 0, 0, width, height );
	{
		ScopedShaderBinding bind( groundShader.GetGLID() );
		FFGLShader& s = groundShader;
		setInt( s, "Ground", GroundMode() );
		const bool paper = GroundMode() == 1;
		const PaletteStops stops = Stops( OptionIndex( params[ PT_PALETTE ], static_cast< int >( Palette::Count ) ), paper );
		setColour( s, "PaperTone", PaperColour() );
		setColour( s, "GroundBottom", stops.groundBottom );
		setColour( s, "GroundTop", stops.groundTop );
		setVec2( s, "Raster", width, height );
		if( isEffect )
		{
			bindUnit( 2, input->Handle );
			setInt( s, "ClipIn", 2 );
		}
		quad.Draw();
		unbindUnits( 3 );
	}
	{
		const int ridges = RidgesFromParam( params[ PT_RIDGES ] );
		const int points = DetailFromParam( params[ PT_DETAIL ] );
		ScopedShaderBinding bind( terrainShader.GetGLID() );
		FFGLShader& s = terrainShader;
		SetTerrainUniforms( s, width, height );
		bindUnit( 0, audioHist.TextureID() );
		if( isEffect )
		{
			bindUnit( 1, clipHist.TextureID() );
			bindUnit( 2, input->Handle );
			setInt( s, "ClipIn", 2 );
		}
		setFloat( s, "LineHalf", 0.5 * LineWidthFromParam( params[ PT_LINE_WIDTH ] ) * height / 1080.0 );
		setFloat( s, "SliceSeconds", frameState.sliceSeconds > 0.0 ? frameState.sliceSeconds : SliceFromParam( params[ PT_SLICE ] ) );
		setFloat( s, "FadeTau", FadeFromParam( params[ PT_FADE ] ) );
		setInt( s, "BackToFront", ( testFlags & kTestFrontToBack ) != 0 ? 0 : 1 );
		setFloat( s, "Fill", FillFromParam( params[ PT_FILL ] ) );
		glEnable( GL_BLEND );
		glBlendFunc( GL_ONE, GL_ONE_MINUS_SRC_ALPHA );
		glBindVertexArray( emptyVao );
		glDrawArraysInstanced( GL_TRIANGLES, 0, 12 * ( points - 1 ), ridges + 1 );
		glBindVertexArray( 0 );
		glDisable( GL_BLEND );
		unbindUnits( 3 );
	}

	//-------------------------------------------------------------------
	// The glow: the lines' light, blurred at half resolution.
	//-------------------------------------------------------------------
	const double glowAmount = GlowFromParam( params[ PT_GLOW ] );
	if( glowAmount > 0.0 )
	{
		const double sigma = std::max( 0.75, 0.004 * height );//half-res pixels
		const int taps     = static_cast< int >( std::ceil( 2.5 * sigma ) );
		auto blur = [ & ]( GLuint from, PassBuffer& to, double sx, double sy ) {
			drawInto( to );
			ScopedShaderBinding bind( blurShader.GetGLID() );
			bindUnit( 0, from );
			setInt( blurShader, "Source", 0 );
			setVec2( blurShader, "Step", sx, sy );
			setInt( blurShader, "Radius", taps );
			setFloat( blurShader, "Sigma", sigma );
			quad.Draw();
			unbindUnits( 1 );
		};
		blur( layerLines, glowTmp, 2.0 / width, 0.0 );
		blur( glowTmp.TextureID(), glow, 0.0, 1.0 / glow.GetHeight() );
	}

	//-------------------------------------------------------------------
	// The picture, into the host's framebuffer.
	//-------------------------------------------------------------------
	glBindFramebuffer( GL_FRAMEBUFFER, pgl->HostFBO );
	glViewport( hostViewport[ 0 ], hostViewport[ 1 ], hostViewport[ 2 ], hostViewport[ 3 ] );
	{
		ScopedShaderBinding bind( compositeShader.GetGLID() );
		FFGLShader& s = compositeShader;
		bindUnit( 0, layerPicture );
		bindUnit( 1, glow.TextureID() );
		setInt( s, "Picture", 0 );
		setInt( s, "Glow", 1 );
		setVec2( s, "ViewOrigin", hostViewport[ 0 ], hostViewport[ 1 ] );
		setVec2( s, "Raster", width, height );
		setInt( s, "Ground", GroundMode() );
		setColour( s, "PaperTone", PaperColour() );
		setFloat( s, "GlowAmount", glowAmount );
		setFloat( s, "Grain", GrainFromParam( params[ PT_GRAIN ] ) );
		setUint( s, "GrainSeed", static_cast< unsigned int >( static_cast< long long >( std::floor( now * 24.0 ) ) & 0x7fffffff ) );
		if( isEffect )
		{
			bindUnit( 2, input->Handle );
			setInt( s, "ClipIn", 2 );
			setFloat( s, "MixAmount", MixFromParam( params[ PT_MIX ] ) );
		}
		quad.Draw();
		unbindUnits( 3 );
	}
	return FF_SUCCESS;
}

//---------------------------------------------------------------------------
// The harness's reads. Each draws with the uniforms of the last frame.
//---------------------------------------------------------------------------
void RidgelinePlugin::SetHostBinsForTest( const float* values, int count )
{
	testBins = values != nullptr;
	binCount = std::clamp( count, 0, kHostBins );
	for( int i = 0; i < kHostBins; ++i )
		bins[ i ] = ( values != nullptr && i < binCount ) ? values[ i ] : 0.0f;
}

void RidgelinePlugin::LoadHistoryForTest( const std::vector< float >& powers )
{
	if( powers.size() != raw.size() )
		return;
	raw = powers;
	std::fill( sum.begin(), sum.end(), 0.0 );
	weight = 0.0;
	std::copy( raw.begin() + static_cast< long >( head ) * spectrum::kGrid, raw.begin() + static_cast< long >( head + 1 ) * spectrum::kGrid,
	           lastAnalysis.begin() );
	allDirty = true;
}

std::vector< float > RidgelinePlugin::ReadClipHistoryForTest()
{
	std::vector< float > out;
	if( !clipHist.IsValid() )
		return out;
	out.resize( static_cast< size_t >( kRows ) * spectrum::kGrid * 4 );
	GLint fbo = 0;
	glGetIntegerv( GL_FRAMEBUFFER_BINDING, &fbo );
	glBindFramebuffer( GL_FRAMEBUFFER, clipHist.GetGLID() );
	glReadPixels( 0, 0, spectrum::kGrid, kRows, GL_RGBA, GL_FLOAT, out.data() );
	glBindFramebuffer( GL_FRAMEBUFFER, static_cast< GLuint >( fbo ) );
	return out;
}

std::vector< float > RidgelinePlugin::RunProbe( int mode, int w, int h )
{
	std::vector< float > out;
	if( !probeShader.IsReady() || !audioHist.IsValid() || !probeOut.Ensure( w, h, GL_RGBA32F, PassBuffer::Sampling::Nearest ) )
		return out;
	ScopedGLState restore;
	glDisable( GL_BLEND );
	drawInto( probeOut );
	{
		ScopedShaderBinding bind( probeShader.GetGLID() );
		FFGLShader& s = probeShader;
		SetTerrainUniforms( s, frameState.width, frameState.height );
		setInt( s, "ProbeMode", mode );
		setInt( s, "ProbePoints", 2 );
		bindUnit( 0, audioHist.TextureID() );
		if( isEffect )
			bindUnit( 1, clipHist.TextureID() );
		//Mode 0 reads no points, but its sampler is still checked: a complete
		//texture there, never texture 0 (Apple logs it as unloadable).
		bindUnit( 2, probePoints.IsValid() ? probePoints.TextureID() : audioHist.TextureID() );
		quad.Draw();
		unbindUnits( 3 );
	}
	out.resize( static_cast< size_t >( w ) * h * 4 );
	glReadPixels( 0, 0, w, h, GL_RGBA, GL_FLOAT, out.data() );
	return out;
}

std::vector< float > RidgelinePlugin::ProbeRidgesForTest()
{
	return RunProbe( 0, DetailFromParam( params[ PT_DETAIL ] ), RidgesFromParam( params[ PT_RIDGES ] ) + 1 );
}

std::vector< float > RidgelinePlugin::ProbeProjectForTest( const std::vector< float >& xyz )
{
	const int n = static_cast< int >( xyz.size() / 3 );
	if( n <= 0 || !probePoints.Ensure( n, 1, GL_RGBA32F, PassBuffer::Sampling::Nearest ) )
		return {};
	std::vector< float > rgba( static_cast< size_t >( n ) * 4, 0.0f );
	for( int i = 0; i < n; ++i )
		for( int c = 0; c < 3; ++c )
			rgba[ static_cast< size_t >( i ) * 4 + c ] = xyz[ static_cast< size_t >( i ) * 3 + c ];
	glBindTexture( GL_TEXTURE_2D, probePoints.TextureID() );
	glTexSubImage2D( GL_TEXTURE_2D, 0, 0, 0, n, 1, GL_RGBA, GL_FLOAT, rgba.data() );
	glBindTexture( GL_TEXTURE_2D, 0 );
	std::vector< float > out = RunProbe( 1, n, 1 );
	std::vector< float > result( static_cast< size_t >( n ) * 3 );
	for( int i = 0; i < n && !out.empty(); ++i )
		for( int c = 0; c < 3; ++c )
			result[ static_cast< size_t >( i ) * 3 + c ] = out[ static_cast< size_t >( i ) * 4 + c ];
	return result;
}

//---------------------------------------------------------------------------
FFResult RidgelinePlugin::DeInitGL()
{
	for( FFGLShader* shader : { &groundShader, &terrainShader, &blurShader, &compositeShader, &scanShader, &probeShader } )
		shader->FreeGLResources();
	quad.Release();
	if( emptyVao != 0 )
		glDeleteVertexArrays( 1, &emptyVao );
	emptyVao = 0;
	ReleaseLayer();
	for( PassBuffer* buffer : { &audioHist, &clipHist, &glowTmp, &glow, &probeOut, &probePoints } )
		buffer->Destroy();
	historyUploaded = false;
	return FF_SUCCESS;
}

//---------------------------------------------------------------------------
FFResult RidgelinePlugin::SetTime( double time )
{
	hostTime = time;
	return FF_SUCCESS;
}

void RidgelinePlugin::SetBeatInfo( float newBpm, float newBarPhase )
{
	CFFGLPlugin::SetBeatInfo( newBpm, newBarPhase );
	if( newBpm > 0.0f )
	{
		beatSeen = true;
		hostBpm  = newBpm;
	}
	const double phase = std::clamp( static_cast< double >( newBarPhase ), 0.0, 1.0 );
	//The phase wraps at every downbeat: a fall of more than half a bar is
	//one, a small step back is the host's jitter.
	if( lastBarPhase >= 0.0 && phase < lastBarPhase - 0.5 )
		barsCounted += 1.0;
	lastBarPhase = phase;
	hostBarPhase = phase;
}

void RidgelinePlugin::SetSampleRate( unsigned int rate )
{
	//Any thread: stored, and handed to earshot on the render thread.
	hostRate.store( rate, std::memory_order_relaxed );
}

char* RidgelinePlugin::GetTextParameter( unsigned int index )
{
	if( index < hostOrder.size() && hostOrder[ index ] == PT_ABOUT_TEXT )
	{
		static const std::string text = stoatworks::about::textParam( 0 );
		return const_cast< char* >( text.c_str() );
	}
	return CFFGLPlugin::GetTextParameter( index );
}

FFResult RidgelinePlugin::SetTextParameter( unsigned int index, const char* value )
{
	if( index < hostOrder.size() && hostOrder[ index ] == PT_ABOUT_TEXT )
		return FF_SUCCESS;
	return CFFGLPlugin::SetTextParameter( index, value );
}

char* RidgelinePlugin::GetParameterDisplay( unsigned int index )
{
	//Never CFFGLPlugin's: it dereferences the host pointer, which an offline
	//harness does not have.
	if( index >= hostOrder.size() )
		return nullptr;
	const unsigned int id = hostOrder[ index ];
	if( id == PT_ABOUT_TEXT )
		return GetTextParameter( index );
	if( id == PT_INPUT )
	{
		displayValue.clear();
		for( const DeviceSlot& slot : audio.Slots() )
			if( slot.value == params[ id ] )
			{
				displayValue = slot.label;
				break;
			}
		if( displayValue.empty() )
			displayValue = "(not present)";
		return displayValue.data();
	}
	displayValue = DisplayOf( id, params[ id ] );
	if( displayValue.empty() )
	{
		char buffer[ 32 ] = {};
		std::snprintf( buffer, sizeof( buffer ), "%.4g", params[ id ] );
		displayValue = buffer;
	}
	return displayValue.data();
}

FFResult RidgelinePlugin::SetFloatParameter( unsigned int index, float value )
{
	if( index >= hostOrder.size() )
		return FF_FAIL;
	const unsigned int id = hostOrder[ index ];
	if( id >= PT_ABOUT_TEXT )
		return stoatworks::about::handleParam( id - PT_ABOUT_TEXT, value ) ? FF_SUCCESS : FF_FAIL;
	if( id == PT_RESCAN )
	{
		//On the press, once (spasis's Rescan): new elements, and the host told.
		const bool down = value >= 0.5f;
		if( down && !rescanHeld )
		{
			audio.Refresh();
			const auto& slots       = audio.Slots();
			const unsigned int menu = static_cast< unsigned int >( idToHost[ PT_INPUT ] );
			for( int i = 0; i < kInputSlots; ++i )
				SetParamElementInfo( menu, static_cast< unsigned int >( i ), slots[ static_cast< size_t >( i ) ].label.c_str(),
				                     slots[ static_cast< size_t >( i ) ].value );
			RaiseParamEvent( menu, FF_EVENT_FLAG_ELEMENTS );
			//A remembered device that was missing may be back: ask again.
			if( params[ PT_INPUT ] != 0.0f )
			{
				audio.Select( 0.0f );
				audio.Select( params[ PT_INPUT ] );
			}
		}
		rescanHeld   = down;
		params[ id ] = value;
		return FF_SUCCESS;
	}
	if( id == PT_INPUT )
		audio.Select( value );
	params[ id ] = value;
	return FF_SUCCESS;
}

float RidgelinePlugin::GetFloatParameter( unsigned int index )
{
	return index < hostOrder.size() ? params[ hostOrder[ index ] ] : 0.0f;
}

void RidgelinePlugin::SetById( unsigned int id, float value )
{
	const int host = HostIndexOf( id );
	if( host >= 0 )
		SetFloatParameter( static_cast< unsigned int >( host ), value );
}

} // namespace ridgeline
