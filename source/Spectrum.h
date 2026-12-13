#pragma once

#include "Controls.h"

#include <complex>
#include <cstdint>
#include <vector>

/**
    The spectrum, on a fixed log-frequency grid, from either source.

    **The grid.** kGrid = 1024 points from 20 Hz to 20 kHz, geometric: point k
    at 20 * 1000^(k / 1023) Hz, 0.00974 octaves (11.7 cents) apart. Every
    ridge is stored on this grid, and the terrain's Detail points (64 to 512,
    Low to High) read it by linear interpolation in log frequency at draw time,
    so Low, High and Detail re-map the whole terrain live, and a ridge stored
    once can be drawn at any of them. Point k owns the span
    [ f_k r^-1/2, f_k r^1/2 ), r the grid's ratio: the spans tile the axis.

    **The level** of a point is the equivalent-sine power, A^2 for a sine of
    amplitude A (so 0 dB is a full-scale sine): the larger of two readings,
    so that a point narrower than an analysis bin reads the bin's level and a
    point wider than one reads its band's:

    - *peak*: the windowed spectrum's power AT the point's frequency,
      4 |X(f)|^2 / (sum w)^2, interpolated from the zero-padded FFT by a
      parabola in dB through the three nearest bins (a Hann lobe is close to
      a Gaussian near its top, where a parabola in dB is exact);
    - *band*: the power in the point's span, 4 sum |X_b|^2 / (M sum w^2),
      each FFT bin shared by the fraction of it the span covers (Parseval:
      a sine whose whole lobe lies in the span reads A^2).

    **From a device** (earshot's tap, contiguous, at its rate, 48 kHz for a
    48 kHz device): a Hann window of kWindow = 4096 samples (85 ms at 48
    kHz), a hop of kHop = 512 (10.7 ms), zero-padded to 8192. Each hop is one
    analysis frame, placed in time at its window's centre.

    **From Resolume's FFT** (no device): the 64 bins under FFT Law, each bin's
    span from earshot's own `HostAnalyser::binSpan` at the host's rate, shared
    onto the grid by overlap with earshot's `HostAnalyser::share` -- mean over
    the point's span (peak) or the point's share of the bin (band), the
    larger. A bin of magnitude m is a sine of amplitude 4m (Arena 7.29.0's
    measured law: "a sine of amplitude A reads about A / 4 in its bin"), so
    0 dB is still a full-scale sine there, uncalibrated as earshot says.

    **Smooth** is a Gaussian across the grid, sigma in octaves, in power,
    renormalised at the grid's ends so a flat spectrum stays flat.

    Silence is exactly 0 at every point on both paths: nothing here adds a
    floor (the terrain draws 0 at the floor, bit for bit).
*/
namespace ridgeline::spectrum
{
constexpr int kGrid           = 1024;
constexpr double kGridLowHz   = 20.0;
constexpr double kGridHighHz  = 20000.0;
constexpr int kWindow         = 4096;
constexpr int kHop            = 512;
constexpr int kPad            = 2;///< the FFT is kPad times the window
constexpr int kFft            = kWindow * kPad;

/// Point k's frequency, and the (fractional) point of a frequency.
double GridHz( double k );
double GridPoint( double hz );
/// The grid's ratio between neighbours, and its spacing in octaves.
double GridRatio();
double GridOctaves();

/// Test flags of the analysis (the harness's negative models).
struct AnalysisFaults
{
	bool wrongLaw = false;///< every FFT Law read as Linear Mag
};

/// One analysis frame from a device: where it sits and its powers.
struct Hop
{
	uint64_t centre = 0;   ///< the window's centre, in samples since the stream began
	std::vector< float > power;///< kGrid points
};

/**
    The device path: samples in, hops out. Not thread-safe; the render thread
    owns it. Allocates once per rate.
*/
class Analyser
{
public:
	Analyser();

	/// A new stream at this rate: the history is dropped.
	void Start( int rate );
	int Rate() const
	{
		return rate;
	}
	/// Samples pushed since Start.
	uint64_t Pushed() const
	{
		return pushed;
	}
	/// Push n samples; every hop they complete is appended to `out`.
	void Push( const float* samples, int n, std::vector< Hop >& out );

	/// The analysis of one window (kWindow samples) on its own, for the harness.
	void AnalyseWindow( const float* window, std::vector< float >& power );

private:
	void Plan();
	void Fft( std::vector< std::complex< double > >& a ) const;

	int rate = 0;
	uint64_t pushed  = 0;///< samples since Start
	uint64_t nextHop = 0;///< the first sample of the next hop's window
	std::vector< float > ring;///< the newest kWindow samples, by absolute index mod kWindow
	std::vector< double > window;
	double windowSum = 0.0, windowSquares = 0.0;
	std::vector< std::complex< double > > twiddle, buffer;
	std::vector< int > reversal;
	std::vector< double > binPower;
	struct PointPlan
	{
		double bin = 0.0;  ///< the point's frequency, in FFT bins
		int first = 0, last = -1;///< the bins its span touches
		double firstShare = 0.0, lastShare = 0.0;
	};
	std::vector< PointPlan > plan;
	std::vector< float > scratch;
};

/// Resolume's bins onto the grid under FFT Law at the host's rate. `out` is kGrid.
void HostToGrid( const float* bins, int count, FftLaw law, double hostRate, const AnalysisFaults& faults, float* out );

/// Smooth: a Gaussian of sigma octaves across one row of kGrid powers.
void SmoothRow( const float* in, float* out, double sigmaOctaves );

} // namespace ridgeline::spectrum
