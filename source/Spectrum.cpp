#include "Spectrum.h"

//earshot's own host-bin law: the snapshot's source, unmodified. Reading the
//bins through the same code earshot's fallback uses keeps the two from ever
//disagreeing about where a bin lies.
#include "HostFft.h"

#include <algorithm>
#include <cmath>

namespace ridgeline::spectrum
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
/// The parabola may lift the peak above the highest bin by at most this
/// (power ratio, 1.76 dB): a Hann lobe sampled every half bin is never more
/// than 0.42 dB below its top, so the bound only catches a parabola through
/// noise.
constexpr double kPeakLift = 1.5;
} // namespace

double GridRatio()
{
	return std::pow( kGridHighHz / kGridLowHz, 1.0 / ( kGrid - 1 ) );
}

double GridOctaves()
{
	return std::log2( kGridHighHz / kGridLowHz ) / ( kGrid - 1 );
}

double GridHz( double k )
{
	return kGridLowHz * std::pow( kGridHighHz / kGridLowHz, k / ( kGrid - 1 ) );
}

double GridPoint( double hz )
{
	return ( kGrid - 1 ) * std::log( hz / kGridLowHz ) / std::log( kGridHighHz / kGridLowHz );
}

//---------------------------------------------------------------------------
Analyser::Analyser() :
	ring( kWindow, 0.0f ), window( kWindow ), twiddle( kFft / 2 ), buffer( kFft ), reversal( kFft ), binPower( kFft / 2 + 1 ),
	plan( kGrid ), scratch( kWindow )
{
	//Hann, periodic: sum w = N/2 and sum w^2 = 3N/8 exactly.
	for( int n = 0; n < kWindow; ++n )
	{
		window[ n ] = 0.5 - 0.5 * std::cos( 2.0 * kPi * n / kWindow );
		windowSum += window[ n ];
		windowSquares += window[ n ] * window[ n ];
	}
	//Twiddles each from its own cos and sin (never a running recurrence:
	//spasis measured ~20 dB lost to one, earshot's fftFloatTwiddles).
	for( int k = 0; k < kFft / 2; ++k )
		twiddle[ k ] = std::polar( 1.0, -2.0 * kPi * k / kFft );
	int bits = 0;
	while( ( 1 << bits ) < kFft )
		++bits;
	for( int i = 0; i < kFft; ++i )
	{
		int r = 0;
		for( int b = 0; b < bits; ++b )
			if( i & ( 1 << b ) )
				r |= 1 << ( bits - 1 - b );
		reversal[ i ] = r;
	}
}

void Analyser::Start( int newRate )
{
	rate    = newRate;
	pushed  = 0;
	nextHop = 0;
	std::fill( ring.begin(), ring.end(), 0.0f );
	Plan();
}

void Analyser::Plan()
{
	if( rate <= 0 )
		return;
	const double binHz = static_cast< double >( rate ) / kFft;
	const double half  = std::sqrt( GridRatio() );
	const int top      = kFft / 2;
	for( int k = 0; k < kGrid; ++k )
	{
		PointPlan& p   = plan[ k ];
		const double f = GridHz( k );
		p.bin          = f / binHz;
		const double lo = f / half / binHz, hi = std::min( f * half / binHz, top + 0.5 );
		p.first         = static_cast< int >( std::floor( lo + 0.5 ) );
		p.last          = std::min( top, static_cast< int >( std::floor( hi + 0.5 ) ) );
		if( lo >= hi || p.first > top )
		{
			p.first = 0;
			p.last  = -1;
			continue;
		}
		p.firstShare = std::min( hi, p.first + 0.5 ) - std::max( lo, p.first - 0.5 );
		p.lastShare  = std::min( hi, p.last + 0.5 ) - std::max( lo, p.last - 0.5 );
	}
}

void Analyser::Fft( std::vector< std::complex< double > >& a ) const
{
	for( int i = 0; i < kFft; ++i )
		if( i < reversal[ i ] )
			std::swap( a[ i ], a[ reversal[ i ] ] );
	for( int size = 2; size <= kFft; size <<= 1 )
	{
		const int half = size >> 1, step = kFft / size;
		for( int start = 0; start < kFft; start += size )
			for( int j = 0; j < half; ++j )
			{
				const std::complex< double > t = twiddle[ j * step ] * a[ start + j + half ];
				a[ start + j + half ]          = a[ start + j ] - t;
				a[ start + j ] += t;
			}
	}
}

void Analyser::AnalyseWindow( const float* x, std::vector< float >& power )
{
	power.assign( kGrid, 0.0f );
	for( int n = 0; n < kWindow; ++n )
		buffer[ n ] = std::complex< double >( window[ n ] * x[ n ], 0.0 );
	for( int n = kWindow; n < kFft; ++n )
		buffer[ n ] = 0.0;
	Fft( buffer );
	for( int b = 0; b <= kFft / 2; ++b )
		binPower[ b ] = std::norm( buffer[ b ] );

	const double peakScale = 4.0 / ( windowSum * windowSum );
	const double bandScale = 4.0 / ( static_cast< double >( kFft ) * windowSquares );
	const int top          = kFft / 2;
	for( int k = 0; k < kGrid; ++k )
	{
		const PointPlan& p = plan[ k ];
		double peak        = 0.0;
		if( p.bin < top )
		{
			const int b0     = std::clamp( static_cast< int >( std::lround( p.bin ) ), 1, top - 1 );
			const double y0  = binPower[ b0 ], ym = binPower[ b0 - 1 ], yp = binPower[ b0 + 1 ];
			const double hi3 = std::max( y0, std::max( ym, yp ) );
			if( hi3 > 0.0 )
			{
				if( y0 > 0.0 && ym > 0.0 && yp > 0.0 )
				{
					//A parabola in log power through the three bins, at the
					//point's own frequency.
					const double d  = p.bin - b0;
					const double l0 = std::log( y0 ), lm = std::log( ym ), lp = std::log( yp );
					const double l  = l0 + 0.5 * d * ( lp - lm ) + 0.5 * d * d * ( lp - 2.0 * l0 + lm );
					peak            = std::min( std::exp( l ), kPeakLift * hi3 );
				}
				else
				{
					//A bin of exact zero: linear between the two either side.
					const int a     = static_cast< int >( std::floor( p.bin ) );
					const double t  = p.bin - a;
					peak            = ( 1.0 - t ) * binPower[ std::clamp( a, 0, top ) ] + t * binPower[ std::clamp( a + 1, 0, top ) ];
				}
			}
		}
		double band = 0.0;
		for( int b = p.first; b <= p.last; ++b )
		{
			const double share = p.first == p.last ? p.firstShare : b == p.first ? p.firstShare : b == p.last ? p.lastShare : 1.0;
			band += share * binPower[ b ];
		}
		power[ k ] = static_cast< float >( std::max( peak * peakScale, band * bandScale ) );
	}
}

void Analyser::Push( const float* samples, int n, std::vector< Hop >& out )
{
	if( rate <= 0 )
		return;
	for( int i = 0; i < n; ++i )
	{
		ring[ static_cast< size_t >( pushed % kWindow ) ] = samples[ i ];
		++pushed;
		if( pushed == nextHop + kWindow )
		{
			for( int j = 0; j < kWindow; ++j )
				scratch[ j ] = ring[ static_cast< size_t >( ( nextHop + j ) % kWindow ) ];
			Hop hop;
			hop.centre = nextHop + kWindow / 2;
			AnalyseWindow( scratch.data(), hop.power );
			out.push_back( std::move( hop ) );
			nextHop += kHop;
		}
	}
}

//---------------------------------------------------------------------------
void HostToGrid( const float* bins, int count, FftLaw law, double hostRate, const AnalysisFaults& faults, float* out )
{
	std::fill( out, out + kGrid, 0.0f );
	count = std::clamp( count, 0, earshot::HostAnalyser::kMaxBins );
	if( bins == nullptr || count <= 0 )
		return;
	if( faults.wrongLaw )
		law = FftLaw::LinearMagnitude;
	earshot::HostBins hb;
	hb.value      = ( law == FftLaw::LinearPower || law == FftLaw::LogPower ) ? earshot::HostBins::Value::Power : earshot::HostBins::Value::Magnitude;
	hb.layout     = ( law == FftLaw::LogMagnitude || law == FftLaw::LogPower ) ? earshot::HostBins::Layout::Log : earshot::HostBins::Layout::Linear;
	hb.sampleRate = hostRate > 0.0 ? hostRate : 48000.0;

	double lo[ earshot::HostAnalyser::kMaxBins ], hi[ earshot::HostAnalyser::kMaxBins ], power[ earshot::HostAnalyser::kMaxBins ];
	for( int j = 0; j < count; ++j )
	{
		earshot::HostAnalyser::binSpan( j, count, hb, lo[ j ], hi[ j ] );
		//A host may hand back a negative or a NaN in a buffer it has not
		//filled yet (earshot's rule): either is nothing.
		const double v = bins[ j ] > 0.0f ? static_cast< double >( bins[ j ] ) : 0.0;
		const double m = hb.value == earshot::HostBins::Value::Power ? std::sqrt( v ) : v;
		power[ j ]     = 16.0 * m * m;//a sine of amplitude A reads A / 4 in its bin
	}
	const double half = std::sqrt( GridRatio() );
	for( int k = 0; k < kGrid; ++k )
	{
		const double f = GridHz( k ), a = f / half, b = f * half;
		double mean = 0.0, band = 0.0;
		for( int j = 0; j < count; ++j )
		{
			if( power[ j ] <= 0.0 || hi[ j ] <= a || lo[ j ] >= b )
				continue;
			const double width   = hi[ j ] - lo[ j ];
			const double overlap = earshot::HostAnalyser::share( lo[ j ], hi[ j ], a, b ) * width;
			mean += power[ j ] * overlap / ( b - a );
			band += power[ j ] * overlap / width;
		}
		out[ k ] = static_cast< float >( std::max( mean, band ) );
	}
}

void SmoothRow( const float* in, float* out, double sigmaOctaves )
{
	const double sigma = sigmaOctaves / GridOctaves();
	if( sigma < 0.05 )
	{
		std::copy( in, in + kGrid, out );
		return;
	}
	const int radius = static_cast< int >( std::ceil( 3.0 * sigma ) );
	std::vector< double > kernel( static_cast< size_t >( 2 * radius + 1 ) );
	for( int i = -radius; i <= radius; ++i )
		kernel[ static_cast< size_t >( i + radius ) ] = std::exp( -0.5 * ( i / sigma ) * ( i / sigma ) );
	for( int k = 0; k < kGrid; ++k )
	{
		const int a = std::max( 0, k - radius ), b = std::min( kGrid - 1, k + radius );
		double sum = 0.0, weight = 0.0;
		for( int i = a; i <= b; ++i )
		{
			const double w = kernel[ static_cast< size_t >( i - k + radius ) ];
			sum += w * in[ i ];
			weight += w;
		}
		out[ k ] = static_cast< float >( sum / weight );
	}
}

} // namespace ridgeline::spectrum
