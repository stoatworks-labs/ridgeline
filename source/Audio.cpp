#include "Audio.h"

#include "Diag.h"

#include <earshot/testing.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace ridgeline
{
namespace
{
BackendFactory g_factory = nullptr;

/// Most samples one frame takes from the tap (a second); older ones go.
constexpr int kMaxPull = AudioInput::kTapRate;

/// RIDGELINE_NO_DEVICES=1: never ask the OS for its devices (verify.sh sets
/// it for oxbow, so no step of verification talks to CoreAudio at all).
bool devicesDisabled()
{
	const char* v = std::getenv( "RIDGELINE_NO_DEVICES" );
	return v != nullptr && *v != '\0' && std::strcmp( v, "0" ) != 0;
}

earshot::Config makeConfig()
{
	earshot::Config c;
	c.maxChannels = 2;
	c.tapRate     = AudioInput::kTapRate;
	return c;
}
} // namespace

void AudioInput::SetBackendFactoryForTest( BackendFactory factory )
{
	g_factory = factory;
}

AudioInput::AudioInput() :
	left( kMaxPull ), right( kMaxPull )
{
	if( g_factory != nullptr )
		engine = std::make_unique< earshot::Engine >( makeConfig(), g_factory() );
	else
		engine = std::make_unique< earshot::Engine >( makeConfig() );
	if( !engine->ok() )
		diag::error( "earshot could not allocate: the terrain will not hear anything" );
	Refresh();
}

AudioInput::~AudioInput() = default;

void AudioInput::Refresh()
{
	slots.clear();
	slots.push_back( { kHostFftLabel, "", 0.0f } );
	slots.push_back( { kDefaultLabel, earshot::kDefaultDevice, earshot::deviceKey( earshot::kDefaultDevice ) } );
	std::vector< earshot::DeviceInfo > devices;
	if( g_factory != nullptr )
	{
		//A throwaway backend of the harness's kind: it lists, it opens nothing.
		if( auto lister = g_factory() )
			devices = lister->enumerate();
	}
	else if( !devicesDisabled() )
		devices = earshot::listDevices();
	for( const earshot::DeviceInfo& d : devices )
	{
		if( static_cast< int >( slots.size() ) >= kInputSlots )
			break;
		const float key = earshot::deviceKey( d.name.c_str() );
		seen[ key ]     = d.name;
		slots.push_back( { d.name.substr( 0, 30 ), d.name, key } );
	}
	while( static_cast< int >( slots.size() ) < kInputSlots )
		slots.push_back( { kEmptySlot, "", 0.0f } );
	if( menuByIndex )
		for( size_t i = 0; i < slots.size(); ++i )
			slots[ i ].value = static_cast< float >( i );
	diag::info( "audio inputs: " + std::to_string( devices.size() ) + " device(s) listed" );
}

void AudioInput::Select( float value )
{
	if( value == applied )
		return;
	applied = value;
	feeding = false;//any select ends a feed
	std::string name;
	if( menuByIndex )
	{
		const int index = std::clamp( static_cast< int >( std::lround( value ) ), 0, static_cast< int >( slots.size() ) - 1 );
		name            = slots[ static_cast< size_t >( index ) ].name;
	}
	else if( value == 0.0f )
		name.clear();
	else if( value == earshot::deviceKey( earshot::kDefaultDevice ) )
		name = earshot::kDefaultDevice;
	else
	{
		const auto known = seen.find( value );
		//A key with no device met in this process: ask for a name that cannot
		//match, so earshot says Missing (never the default). Rescan resolves it
		//once the device is back.
		name = known != seen.end() ? known->second : "(device " + std::to_string( static_cast< long >( value ) ) + " not present)";
	}
	//RIDGELINE_NO_DEVICES=1 (verification): a device is never opened, nor even
	//looked up -- earshot's lookup itself starts CoreAudio. The host's FFT.
	if( !name.empty() && g_factory == nullptr && devicesDisabled() )
	{
		diag::info( "audio input: " + name + " not opened (RIDGELINE_NO_DEVICES): host FFT" );
		name.clear();
	}
	engine->selectDevice( name.c_str() );
	diag::info( "audio input: " + ( name.empty() ? std::string( "host FFT" ) : name ) );
}

const earshot::Frame& AudioInput::Frame() const
{
	return engine->frame();
}

earshot::CaptureState AudioInput::State() const
{
	return engine->captureState();
}

int AudioInput::TapRate() const
{
	return engine->tapRate();
}

uint32_t AudioInput::Generation() const
{
	return engine->frame().generation;
}

void AudioInput::Feed( const float* interleaved, int frames, int rate, int channels )
{
	if( !feeding )
	{
		engine->feedBegin( rate, channels );
		feeding = true;
	}
	engine->feed( interleaved, frames );
}

void AudioInput::SetHostRate( unsigned int rate )
{
	if( rate < 8000 || rate > 768000 || rate == hostRate )
		return;
	hostRate  = rate;
	hostDirty = true;
	diag::info( "host audio at " + std::to_string( rate ) + " Hz: Resolume's FFT bins read to " + std::to_string( rate / 2u ) + " Hz ("
	            + std::to_string( rate / 128u ) + " Hz each under Linear)" );
}

bool AudioInput::Pull( double hostSeconds, const float* bins, int binCount, Channel channel, FftLaw law, std::vector< float >& out )
{
	//The law and the host's rate in one configure: earshot applies a configure
	//at the next update(), and a second one before it replaces the first.
	if( static_cast< int >( law ) != appliedLaw || hostDirty )
	{
		earshot::Config c      = makeConfig();
		const bool power       = law == FftLaw::LinearPower || law == FftLaw::LogPower;
		const bool logarithmic = law == FftLaw::LogMagnitude || law == FftLaw::LogPower;
		c.hostBins.value       = power ? earshot::HostBins::Value::Power : earshot::HostBins::Value::Magnitude;
		c.hostBins.layout      = logarithmic ? earshot::HostBins::Layout::Log : earshot::HostBins::Layout::Linear;
		if( hostRate != 0 )
			c.hostBins.sampleRate = static_cast< double >( hostRate );
		engine->configure( c );
		appliedLaw = static_cast< int >( law );
		hostDirty  = false;
	}

	const earshot::Frame& f = engine->update( hostSeconds, bins, binCount );
	out.clear();
	if( f.source != earshot::Source::Device )
	{
		//Drain anything queued from a stream that has gone, so a device that
		//comes back starts from now.
		while( engine->readTap( left.data(), right.data(), kMaxPull ) == kMaxPull )
		{
		}
		return false;
	}
	//Every tap sample since the last frame, once. If more than a second
	//queued (a stalled host), the oldest are dropped.
	int n = engine->readTap( left.data(), right.data(), kMaxPull );
	while( n == kMaxPull )
	{
		const int more = engine->readTap( left.data(), right.data(), kMaxPull );
		if( more <= 0 )
			break;
		n = more;
	}
	out.resize( static_cast< size_t >( n ) );
	for( int k = 0; k < n; ++k )
		out[ static_cast< size_t >( k ) ] = channel == Channel::Left ? left[ k ] : channel == Channel::Right ? right[ k ] : 0.5f * ( left[ k ] + right[ k ] );
	return true;
}

} // namespace ridgeline
