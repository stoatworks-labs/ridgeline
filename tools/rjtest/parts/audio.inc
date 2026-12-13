//===========================================================================
// Sound, synthesised here: tones, sweeps, clicks, band noise and a short
// piece of music (drums and a bass line, written for this harness). No
// recording of anything; no device is ever opened.
//===========================================================================
constexpr int kFeedRate = 48000;

uint32_t pcgHash( uint32_t v )
{
	const uint32_t state = v * 747796405u + 2891336453u;
	const uint32_t word  = ( ( state >> ( ( state >> 28u ) + 4u ) ) ^ state ) * 277803737u;
	return ( word >> 22u ) ^ word;
}
/// Uniform in [0, 1), from an index and a salt.
double hash01( uint32_t i, uint32_t salt )
{
	return pcgHash( i * 2654435761u + pcgHash( salt ) ) * ( 1.0 / 4294967296.0 );
}

double fadeIn( double t, double ramp )
{
	return t >= ramp ? 1.0 : t <= 0.0 ? 0.0 : 0.5 - 0.5 * std::cos( kPi * t / ramp );
}

/// A kick: an exponential sweep 160 -> 48 Hz, a 160 ms decay.
double kickAt( double t )
{
	if( t < 0.0 || t > 0.6 )
		return 0.0;
	const double f0 = 160.0, f1 = 48.0, tau = 0.035;
	const double phase = 2.0 * kPi * ( f1 * t + ( f0 - f1 ) * tau * ( 1.0 - std::exp( -t / tau ) ) );
	return std::sin( phase ) * std::exp( -t / 0.16 ) * fadeIn( t, 0.001 );
}

/// Noise, white, by sample index (the hash: the same every run).
double noiseAt( double t, uint32_t salt )
{
	const uint32_t i = static_cast< uint32_t >( std::llround( t * kFeedRate ) );
	return hash01( i, salt ) * 2.0 - 1.0;
}

/// A snare: a 190 Hz body and noise, 120 ms.
double snareAt( double t )
{
	if( t < 0.0 || t > 0.4 )
		return 0.0;
	return ( 0.5 * std::sin( 2.0 * kPi * 190.0 * t ) * std::exp( -t / 0.05 ) + 0.6 * noiseAt( t, 11 ) * std::exp( -t / 0.09 ) ) * fadeIn( t, 0.001 );
}

/// A closed hat: noise through a crude high-pass (the difference of two
/// samples), 35 ms.
double hatAt( double t )
{
	if( t < 0.0 || t > 0.15 )
		return 0.0;
	return 0.7 * ( noiseAt( t, 23 ) - noiseAt( t - 1.0 / kFeedRate, 23 ) ) * std::exp( -t / 0.035 );
}

/// A bass note: a saw's first six partials, a 4 ms attack, a decay.
double bassAt( double t, double hz, double decay )
{
	if( t < 0.0 )
		return 0.0;
	double v = 0.0;
	for( int n = 1; n <= 6; ++n )
		v += std::sin( 2.0 * kPi * n * hz * t ) / n;
	return 0.45 * v * fadeIn( t, 0.004 ) * std::exp( -t / decay );
}

/// The harness's music, 112 BPM: kick on 1 and 3 (and the "and" of 4),
/// snare on 2 and 4, hats on the eighths, a bass line on the eighths over
/// four bars (E, G, A, D roots). Peaks near 1.
double musicAt( double t )
{
	if( t < 0.0 )
		return 0.0;
	const double beat   = 60.0 / 112.0;
	const double eighth = beat / 2.0;
	const double bar    = 4.0 * beat;
	const double inBar  = std::fmod( t, bar );
	double v            = 0.0;
	for( double at : { 0.0, 2.0 * beat, 3.5 * beat } )
		v += 0.6 * kickAt( inBar - at );
	for( double at : { beat, 3.0 * beat } )
		v += 0.35 * snareAt( inBar - at );
	v += 0.18 * hatAt( std::fmod( t, eighth ) );
	const double roots[] = { 41.2, 49.0, 55.0, 36.71 };
	const int which      = static_cast< int >( std::floor( t / bar ) ) % 4;
	const int step       = static_cast< int >( std::floor( inBar / eighth ) );
	const double octave  = ( step % 4 == 3 ) ? 2.0 : 1.0;
	v += 0.5 * bassAt( std::fmod( inBar, eighth ), roots[ which ] * octave, 0.18 );
	return v;
}

/// A sine sweep, exponential, from f0 to f1 over `seconds`, then again.
double sweepAt( double t, double f0, double f1, double seconds, double amplitude )
{
	if( t < 0.0 )
		return 0.0;
	const double u = std::fmod( t, seconds );
	const double k = std::log( f1 / f0 ) / seconds;
	return amplitude * std::sin( 2.0 * kPi * f0 * ( std::exp( k * u ) - 1.0 ) / k );
}

/// Noise in a band: the sum of 64 sines of hashed phase, log-spaced from lo to hi.
double bandNoiseAt( double t, double lo, double hi, double amplitude )
{
	double v = 0.0;
	for( int i = 0; i < 64; ++i )
	{
		const double f = lo * std::pow( hi / lo, ( i + 0.5 ) / 64.0 );
		v += std::sin( 2.0 * kPi * f * t + 2.0 * kPi * hash01( static_cast< uint32_t >( i ), 41 ) );
	}
	return amplitude * v / 8.0;
}

//---------------------------------------------------------------------------
// WAV: PCM 16/24/32 or float 32, any rate and channel count (the first two
// channels are kept; a mono file is both). Woofer's and rubens' reader.
//---------------------------------------------------------------------------
struct Wav
{
	int rate     = 0;
	int channels = 0;
	Floats left, right;
};

bool readWav( const std::string& path, Wav& wav, std::string& error )
{
	std::ifstream file( path, std::ios::binary );
	if( !file )
	{
		error = "cannot open " + path;
		return false;
	}
	Bytes data( ( std::istreambuf_iterator< char >( file ) ), std::istreambuf_iterator< char >() );
	auto u32 = [ & ]( size_t at ) { return static_cast< uint32_t >( data[ at ] | ( data[ at + 1 ] << 8 ) | ( data[ at + 2 ] << 16 ) | ( static_cast< uint32_t >( data[ at + 3 ] ) << 24 ) ); };
	auto u16 = [ & ]( size_t at ) { return static_cast< uint32_t >( data[ at ] | ( data[ at + 1 ] << 8 ) ); };
	if( data.size() < 12 || std::memcmp( data.data(), "RIFF", 4 ) != 0 || std::memcmp( data.data() + 8, "WAVE", 4 ) != 0 )
	{
		error = path + " is not a RIFF WAVE file";
		return false;
	}
	int format = 0, bits = 0;
	size_t at  = 12;
	const unsigned char* samples = nullptr;
	size_t sampleBytes           = 0;
	while( at + 8 <= data.size() )
	{
		const uint32_t size = u32( at + 4 );
		if( std::memcmp( data.data() + at, "fmt ", 4 ) == 0 && at + 8 + 16 <= data.size() )
		{
			format       = static_cast< int >( u16( at + 8 ) );
			wav.channels = static_cast< int >( u16( at + 10 ) );
			wav.rate     = static_cast< int >( u32( at + 12 ) );
			bits         = static_cast< int >( u16( at + 22 ) );
			if( format == 0xFFFE && size >= 40 )
				format = static_cast< int >( u16( at + 8 + 24 ) );
		}
		else if( std::memcmp( data.data() + at, "data", 4 ) == 0 )
		{
			samples     = data.data() + at + 8;
			sampleBytes = std::min< size_t >( size, data.size() - at - 8 );
		}
		at += 8 + size + ( size & 1u );
	}
	if( samples == nullptr || wav.channels <= 0 || wav.rate <= 0 || !( ( format == 1 && ( bits == 16 || bits == 24 || bits == 32 ) ) || ( format == 3 && bits == 32 ) ) )
	{
		error = path + ": only PCM 16/24/32-bit or float 32-bit WAV is read";
		return false;
	}
	const size_t stride = static_cast< size_t >( wav.channels ) * ( bits / 8 );
	const size_t frames = sampleBytes / stride;
	wav.left.resize( frames );
	wav.right.resize( frames );
	auto sample = [ & ]( const unsigned char* p ) -> float {
		if( format == 3 )
		{
			float f;
			std::memcpy( &f, p, 4 );
			return f;
		}
		if( bits == 16 )
			return static_cast< float >( static_cast< int16_t >( p[ 0 ] | ( p[ 1 ] << 8 ) ) / 32768.0 );
		if( bits == 24 )
		{
			int32_t v = p[ 0 ] | ( p[ 1 ] << 8 ) | ( p[ 2 ] << 16 );
			if( v & 0x800000 )
				v -= 0x1000000;
			return static_cast< float >( v / 8388608.0 );
		}
		int32_t v;
		std::memcpy( &v, p, 4 );
		return static_cast< float >( v / 2147483648.0 );
	};
	for( size_t i = 0; i < frames; ++i )
	{
		const unsigned char* p = samples + i * stride;
		wav.left[ i ]          = sample( p );
		wav.right[ i ]         = wav.channels > 1 ? sample( p + bits / 8 ) : wav.left[ i ];
	}
	return true;
}

/// A 16-bit stereo WAV at 48 kHz of l( t ) and r( t ).
bool writeWav( const std::string& path, double seconds, std::function< double( double ) > l, std::function< double( double ) > r )
{
	const int frames = static_cast< int >( std::lround( seconds * kFeedRate ) );
	Bytes out;
	auto put32 = [ & ]( uint32_t v ) {
		for( int i = 0; i < 4; ++i )
			out.push_back( static_cast< unsigned char >( v >> ( 8 * i ) ) );
	};
	auto put16 = [ & ]( uint32_t v ) {
		out.push_back( static_cast< unsigned char >( v ) );
		out.push_back( static_cast< unsigned char >( v >> 8 ) );
	};
	out.insert( out.end(), { 'R', 'I', 'F', 'F' } );
	put32( static_cast< uint32_t >( 36 + frames * 4 ) );
	out.insert( out.end(), { 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' } );
	put32( 16 );
	put16( 1 );
	put16( 2 );
	put32( kFeedRate );
	put32( kFeedRate * 4 );
	put16( 4 );
	put16( 16 );
	out.insert( out.end(), { 'd', 'a', 't', 'a' } );
	put32( static_cast< uint32_t >( frames * 4 ) );
	auto q = []( double v ) { return static_cast< uint16_t >( static_cast< int16_t >( std::lround( std::clamp( v, -1.0, 1.0 ) * 32767.0 ) ) ); };
	for( int i = 0; i < frames; ++i )
	{
		const double t = static_cast< double >( i ) / kFeedRate;
		put16( q( l( t ) ) );
		put16( q( r( t ) ) );
	}
	FILE* file = std::fopen( path.c_str(), "wb" );
	if( !file )
		return false;
	const size_t written = std::fwrite( out.data(), 1, out.size(), file );
	std::fclose( file );
	return written == out.size();
}

/// The signals --signal names, mono (both channels) unless said.
bool namedSignal( const std::string& name, std::function< double( double ) >& l, std::function< double( double ) >& r )
{
	if( name == "music" )
		l = musicAt;
	else if( name == "sweep" )
		l = []( double t ) { return sweepAt( t, 30.0, 12000.0, 8.0, 0.5 ); };
	else if( name == "tone" )
		l = []( double t ) { return 0.5 * std::sin( 2.0 * kPi * 1000.0 * t ); };
	else if( name == "clicks" )
		l = []( double t ) {
			const double u = std::fmod( t, 0.25 );
			return u < 0.002 ? 0.9 * std::exp( -u / 0.0004 ) * std::cos( 2.0 * kPi * 3000.0 * u ) : 0.0;
		};
	else if( name == "band" )
		l = []( double t ) { return bandNoiseAt( t, 400.0, 1600.0, 0.5 ) * ( 0.6 + 0.4 * std::sin( 2.0 * kPi * 0.5 * t ) ); };
	else if( name == "chords" )
		l = []( double t ) {
			const double roots[] = { 220.0, 174.61, 261.63, 196.0 };
			const double f       = roots[ static_cast< int >( std::floor( t / 1.5 ) ) % 4 ];
			double v             = 0.0;
			for( double ratio : { 1.0, 1.25, 1.5, 2.0 } )
				v += std::sin( 2.0 * kPi * f * ratio * t );
			return 0.2 * v * fadeIn( std::fmod( t, 1.5 ), 0.02 );
		};
	else if( name == "silence" )
		l = []( double ) { return 0.0; };
	else if( name == "stereo" )
	{
		//Left a 300 Hz tone, right a 3 kHz one: Channel picks.
		l = []( double t ) { return 0.5 * std::sin( 2.0 * kPi * 300.0 * t ); };
		r = []( double t ) { return 0.5 * std::sin( 2.0 * kPi * 3000.0 * t ); };
		return true;
	}
	else
		return false;
	r = l;
	return true;
}

//---------------------------------------------------------------------------
// Audio into a plugin, a frame at a time, on the absolute sample clock: frame
// k at F fps gets samples [round(k R/F), round((k+1) R/F)) of the signal.
//---------------------------------------------------------------------------
struct Feeder
{
	std::function< double( double ) > left, right;
	const Wav* wav = nullptr;///< instead of the functions: the file at its own rate, then silence
	int rate       = kFeedRate;
	uint64_t sent  = 0;
	Floats buffer;

	bool Active() const
	{
		return static_cast< bool >( left ) || wav != nullptr;
	}
	void Frame( RidgelinePlugin& plugin, int frame, double fps )
	{
		if( !Active() )
			return;
		const uint64_t end = static_cast< uint64_t >( std::llround( ( frame + 1 ) * static_cast< double >( rate ) / fps ) );
		if( end <= sent )
			return;
		const int n = static_cast< int >( end - sent );
		buffer.resize( static_cast< size_t >( 2 * n ) );
		for( int k = 0; k < n; ++k )
		{
			const uint64_t at = sent + static_cast< uint64_t >( k );
			float& l          = buffer[ static_cast< size_t >( 2 * k ) ];
			float& r          = buffer[ static_cast< size_t >( 2 * k + 1 ) ];
			if( wav != nullptr )
			{
				l = at < wav->left.size() ? wav->left[ at ] : 0.0f;
				r = at < wav->right.size() ? wav->right[ at ] : 0.0f;
			}
			else
			{
				const double t = static_cast< double >( at ) / rate;
				l              = static_cast< float >( left( t ) );
				r              = static_cast< float >( right ? right( t ) : left( t ) );
			}
		}
		plugin.AudioForTest().Feed( buffer.data(), n, rate, 2 );
		sent = end;
	}
};

/// Resolume's 64 bins of a signal at a time, as Arena's law reads them: a
/// Hann-windowed 1024-sample DFT at each bin's centre (Linear, 375 Hz a bin
/// at 48 kHz), magnitude / 4 for a sine (earshot's measured law).
std::vector< float > hostBinsOf( const std::function< double( double ) >& signal, double t )
{
	constexpr int n = 1024;
	std::vector< float > bins( kHostBins, 0.0f );
	double windowSum = 0.0;
	for( int i = 0; i < n; ++i )
		windowSum += 0.5 - 0.5 * std::cos( 2.0 * kPi * i / n );
	for( int b = 0; b < kHostBins; ++b )
	{
		const double hz = ( b + 0.5 ) * 375.0;
		double re = 0.0, im = 0.0;
		for( int i = 0; i < n; ++i )
		{
			const double w = 0.5 - 0.5 * std::cos( 2.0 * kPi * i / n );
			const double s = signal( t - static_cast< double >( n - i ) / kFeedRate );
			re += w * s * std::cos( 2.0 * kPi * hz * i / kFeedRate );
			im -= w * s * std::sin( 2.0 * kPi * hz * i / kFeedRate );
		}
		bins[ static_cast< size_t >( b ) ] = static_cast< float >( 2.0 * std::sqrt( re * re + im * im ) / windowSum / 4.0 );
	}
	return bins;
}
