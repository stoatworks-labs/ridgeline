//===========================================================================
// The analysis: levels, places, slices, means, laws, sync, freeze, silence.
//===========================================================================

/// The powers of ridge i (0 the newest finished; -1 the one being taken).
const float* ridgeRow( const RidgelinePlugin& plugin, int ridge, bool smoothedRows = false )
{
	const std::vector< float >& rows = smoothedRows ? plugin.HistoryForTest() : plugin.RawHistoryForTest();
	return rows.data() + static_cast< size_t >( rowOfRidge( plugin.LastFrame().head, ridge ) ) * spectrum::kGrid;
}

double levelDb( double power )
{
	return 10.0 * std::log10( power );
}

/// The Hann window's spectrum (periodic, kWindow long) at nu bins of the
/// window (not of the padded FFT), by direct summation in double.
double hannPower( double nu )
{
	double re = 0.0, im = 0.0;
	for( int n = 0; n < spectrum::kWindow; ++n )
	{
		const double w = 0.5 - 0.5 * std::cos( 2.0 * kPi * n / spectrum::kWindow );
		const double a = -2.0 * kPi * nu * n / spectrum::kWindow;
		re += w * std::cos( a );
		im += w * std::sin( a );
	}
	return re * re + im * im;
}

/// The worst error, dB, of the peak reading for a sine anywhere between two
/// padded bins: the parabola in log power through the three nearest bins
/// against the lobe's top, the Hann lobe evaluated exactly. Derived here, not
/// fitted to the plugin's output.
double parabolaBoundDb()
{
	static double bound = -1.0;
	if( bound >= 0.0 )
		return bound;
	const double top = hannPower( 0.0 );
	double worst     = 0.0;
	for( int i = 0; i <= 50; ++i )
	{
		const double d  = -0.5 + i / 50.0;//the sine's offset from the nearest padded bin
		const double s  = 1.0 / spectrum::kPad;//a padded bin, in window bins
		const double l0 = std::log( hannPower( d * s ) ), lm = std::log( hannPower( ( d + 1.0 ) * s ) ), lp = std::log( hannPower( ( d - 1.0 ) * s ) );
		const double l  = l0 + 0.5 * d * ( lp - lm ) + 0.5 * d * d * ( lp - 2.0 * l0 + lm );
		worst           = std::max( worst, std::fabs( 10.0 * ( l - std::log( top ) ) / std::log( 10.0 ) ) );
	}
	bound = worst;
	return bound;
}

/// The device path's other terms: earshot's tap filter passes a tone under
/// 14 kHz within its stopband's ripple (Kaiser, 81 dB: 9e-5, 0.0008 dB), the
/// negative-frequency image of a tone at f sits 2f away (the lobe's sidelobe
/// there), and the powers are stored as floats (6e-8: 3e-7 dB).
double toneBoundDb( double hz )
{
	const double image = std::sqrt( hannPower( 2.0 * hz * spectrum::kWindow / kFeedRate ) / hannPower( 0.0 ) );
	return parabolaBoundDb() + 20.0 * std::log10( 1.0 + 9.0e-5 ) + 20.0 * std::log10( 1.0 + image ) + 1.0e-5;
}

//---------------------------------------------------------------------------
// --tone: a sine of amplitude A at f reads 20 log10 A dB at f, from a device;
// the terrain draws it where f is, at that height.
//---------------------------------------------------------------------------
int runTone( const Perturb& perturb )
{
	std::printf( "\n=== tone: a sine fed as if from a device reads its level at its frequency\n" );
	std::printf( "  the peak reading's bound, derived from the Hann lobe: %.4f dB\n", parabolaBoundDb() );
	const double amplitude = 0.5;
	for( double target : { 100.0, 1000.0, 6000.0 } )
	{
		const int k     = static_cast< int >( std::lround( spectrum::GridPoint( target ) ) );
		const double hz = spectrum::GridHz( k );
		Rig rig( false );
		rig.Init( 320, 180 );
		rig.SetFlags( perturb.flags );
		rig.Quiet();
		rig.Set( PT_SLICE, ParamFromSlice( 0.05 ) );
		rig.Set( PT_RIDGES, ParamFromRidges( 64 ) );
		rig.Set( PT_DETAIL, ParamFromDetail( 512 ) );
		rig.Set( PT_LOW, ParamFromLow( 20.0 ) );
		rig.Set( PT_HIGH, ParamFromHigh( 20000.0 ) );
		rig.feeder.left = [ = ]( double t ) { return amplitude * std::sin( 2.0 * kPi * hz * t ); };
		rig.RenderSeconds( 1.2 );
		const float* row = ridgeRow( rig.plugin, 3 );
		int best         = 0;
		for( int g = 1; g < spectrum::kGrid; ++g )
			if( row[ g ] > row[ best ] )
				best = g;
		const double level    = levelDb( row[ best ] );
		const double expected = 20.0 * std::log10( amplitude ) + perturb.levelShift;
		const double bound    = toneBoundDb( hz );
		Check( best == k, fmt( "%.2f Hz (grid point %d): the loudest grid point is %d", hz, k, best ) );
		Check( within( std::fabs( level - expected ), bound ),
		       fmt( "%.2f Hz: %.4f dB, expected %.4f, error %.5f dB (bound %.4f)", hz, level, expected, std::fabs( level - expected ), bound ) );

		//The terrain: the probe's heights at the Detail points against the
		//grid read in double, and the drawn peak where the tone is.
		const Floats probe = rig.plugin.ProbeRidgesForTest();
		const int points   = DetailFromParam( rig.plugin.GetById( PT_DETAIL ) );
		const double low = LowFromParam( rig.plugin.GetById( PT_LOW ) ), high = HighFromParam( rig.plugin.GetById( PT_HIGH ) );
		const float* drawn = ridgeRow( rig.plugin, 3, true );
		double worst = 0.0, worstBound = 0.0;
		bool fine    = !probe.empty();
		int peak     = 0;
		for( int j = 0; j < points && fine; ++j )
		{
			const double want = expectedHeight( drawn, j, points, low, high, 0.0, -80.0 );
			const double got  = probe[ ( static_cast< size_t >( j ) + static_cast< size_t >( 3 + 1 ) * points ) * 4 ];
			//The shader's grid place is a float of up to 1023: 3e-4 of a grid
			//step either way at most, times the height's slope there.
			const double u    = static_cast< double >( j ) / ( points - 1 );
			const double g    = spectrum::GridPoint( low ) + u * ( spectrum::GridPoint( high ) - spectrum::GridPoint( low ) );
			const int a       = std::clamp( static_cast< int >( std::floor( g ) ), 1, spectrum::kGrid - 2 );
			const double slope = std::max( { std::fabs( heightOfPower( drawn[ a + 1 ], 0, -80 ) - heightOfPower( drawn[ a ], 0, -80 ) ),
			                                 std::fabs( heightOfPower( drawn[ a ], 0, -80 ) - heightOfPower( drawn[ a - 1 ], 0, -80 ) ) } );
			const double b     = 3.0e-4 * slope + 1.0e-5;
			fine               = within( std::fabs( got - want ), b );
			if( std::fabs( got - want ) > worst )
			{
				worst      = std::fabs( got - want );
				worstBound = b;
			}
			if( got > probe[ ( static_cast< size_t >( peak ) + static_cast< size_t >( 3 + 1 ) * points ) * 4 ] )
				peak = j;
		}
		Check( fine, fmt( "%.2f Hz: the drawn heights are the grid's, read at the Detail points (worst %.2e, its bound %.2e)", hz, worst, worstBound ) );
		const double stepOct = std::max( std::log2( high / low ) / ( points - 1 ), spectrum::GridOctaves() );
		const double off     = std::fabs( std::log2( pointHz( peak, points, low, high ) / hz ) );
		Check( within( off, stepOct ), fmt( "%.2f Hz: the drawn peak at %.2f Hz, %.4f octave off (bound one step, %.4f)", hz,
		                                    pointHz( peak, points, low, high ), off, stepOct ) );
	}
	return 0;
}

//---------------------------------------------------------------------------
// --law: Resolume's 64 bins under each FFT Law: a sine reads 20 log10 A on
// a plateau that is its bin's span.
//---------------------------------------------------------------------------
int runLaw( const Perturb& perturb )
{
	std::printf( "\n=== law: Resolume's FFT bins, each law, a sine of amplitude 0.5 at 1 kHz\n" );
	const double amplitude = 0.5, hz = 1000.0;
	for( int law = 0; law < static_cast< int >( FftLaw::Count ); ++law )
	{
		earshot::HostBins hb;
		hb.value      = ( law == 1 || law == 3 ) ? earshot::HostBins::Value::Power : earshot::HostBins::Value::Magnitude;
		hb.layout     = ( law >= 2 ) ? earshot::HostBins::Layout::Log : earshot::HostBins::Layout::Linear;
		hb.sampleRate = 48000.0;
		int bin       = -1;
		double lo = 0, hi = 0;
		for( int j = 0; j < kHostBins; ++j )
		{
			double a, b;
			earshot::HostAnalyser::binSpan( j, kHostBins, hb, a, b );
			if( hz >= a && hz < b )
			{
				bin = j;
				lo  = a;
				hi  = b;
			}
		}
		const double m = amplitude / 4.0;
		std::vector< float > bins( kHostBins, 0.0f );
		bins[ static_cast< size_t >( bin ) ] = static_cast< float >( hb.value == earshot::HostBins::Value::Power ? m * m : m );
		Rig rig( false );
		rig.Init( 320, 180 );
		rig.SetFlags( perturb.flags );
		rig.Quiet();
		rig.Set( PT_FFT_LAW, static_cast< float >( law ) );
		rig.hostBins = [ & ]( int ) { return bins; };
		rig.RenderSeconds( 0.5 );
		const float* row = ridgeRow( rig.plugin, 1 );
		double loudest   = 0.0;
		for( int g = 0; g < spectrum::kGrid; ++g )
			loudest = std::max( loudest, static_cast< double >( row[ g ] ) );
		bool inside = loudest > 0.0;
		int plateau = 0;
		for( int g = 0; g < spectrum::kGrid; ++g )
			if( row[ g ] > 0.0f && levelDb( row[ g ] ) > levelDb( loudest ) - 0.01 )
			{
				++plateau;
				inside = inside && spectrum::GridHz( g ) >= lo && spectrum::GridHz( g ) < hi;
			}
		const double expected = 20.0 * std::log10( amplitude );
		const double error    = std::fabs( levelDb( loudest ) - expected );
		Check( within( error, 1.0e-4 ) && inside && plateau > 0,
		       fmt( "%-12s bin %2d [%.0f, %.0f) Hz: %.5f dB (expected %.4f, bound 1e-4: float), a plateau of %d grid points, all inside the bin",
		            FftLawName( law ), bin, lo, hi, levelDb( loudest ), expected, plateau ) );
	}

	//The host feed end to end: a sine at a bin's centre through the harness's
	//stand-in for Resolume's FFT (a Hann DFT of 1024 samples, magnitude / 4,
	//Linear Mag), onto the grid and drawn. The loudest drawn point lies in the
	//bin's span, and its height is the sine's level through Floor and Height.
	{
		const double hz = 2.5 * 375.0;//bin 2's centre
		Rig rig( false );
		rig.Init( 320, 180 );
		rig.SetFlags( perturb.flags );
		rig.Quiet();
		rig.Set( PT_FFT_LAW, static_cast< float >( FftLaw::LinearMagnitude ) );
		const std::function< double( double ) > sine = [ = ]( double t ) { return amplitude * std::sin( 2.0 * kPi * hz * t ); };
		rig.hostBins = [ & ]( int f ) { return hostBinsOf( sine, ( f + 1 ) / rig.fps ); };
		rig.RenderSeconds( 0.5 );
		const int points  = DetailFromParam( rig.plugin.GetById( PT_DETAIL ) );
		const double low  = LowFromParam( rig.plugin.GetById( PT_LOW ) ), high = HighFromParam( rig.plugin.GetById( PT_HIGH ) );
		const Floats drawn = rig.plugin.ProbeRidgesForTest();
		int best = 0;
		for( int j = 1; j < points; ++j )
			if( drawn[ ( static_cast< size_t >( 2 ) * points + j ) * 4 ] > drawn[ ( static_cast< size_t >( 2 ) * points + best ) * 4 ] )
				best = j;
		const double at     = pointHz( best, points, low, high );
		const double height = drawn[ ( static_cast< size_t >( 2 ) * points + best ) * 4 ];
		const double want   = heightOfPower( amplitude * amplitude, GainFromParam( rig.plugin.GetById( PT_GAIN ) ), FloorFromParam( rig.plugin.GetById( PT_FLOOR ) ) );
		Check( at >= 750.0 && at < 1125.0 && within( std::fabs( height - want ), 1.0e-4 ),
		       fmt( "the host feed, a sine of %.1f at %.1f Hz: the drawn peak at %.1f Hz, in bin 2 [750, 1125); height %.6f, expected %.6f (bound 1e-4)",
		            amplitude, hz, at, height, want ) );
	}
	return 0;
}

//---------------------------------------------------------------------------
// --silence: zeros in are a flat ridge at the floor, bit for bit.
//---------------------------------------------------------------------------
int runSilence( const Perturb& perturb )
{
	std::printf( "\n=== silence: zeros fed as if from a device: every power exactly 0, the picture a terrain of zeros\n" );
	for( const auto& raster : kRasters )
	{
		Rig rig( false );
		rig.Init( raster.first, raster.second );
		rig.SetFlags( perturb.flags );
		rig.Quiet();
		rig.Set( PT_GLOW, 0.4f );
		rig.feeder.left = []( double ) { return 0.0; };
		rig.RenderSeconds( 2.0 );
		size_t nonzero = 0;
		for( float p : rig.plugin.RawHistoryForTest() )
			nonzero += p != 0.0f ? 1 : 0;
		const Floats probe = rig.plugin.ProbeRidgesForTest();
		size_t raised      = 0;
		for( size_t i = 0; i < probe.size(); i += 4 )
			raised += probe[ i ] != 0.0f ? 1 : 0;
		rig.Set( PT_FREEZE, 1.0f );
		rig.Render( 1 );
		const Floats fed = rig.Output();
		rig.plugin.LoadHistoryForTest( std::vector< float >( static_cast< size_t >( kRows ) * spectrum::kGrid, 0.0f ) );
		rig.Render( 1 );
		const Floats zeros = rig.Output();
		Check( nonzero == 0 && raised == 0 && fed == zeros && rig.plugin.LastFrame().fromDevice,
		       fmt( "%dx%d, 2 s from a device: %zu nonzero powers of %d, %zu raised points, the picture %s a history of zeros'", raster.first,
		            raster.second, nonzero, kRows * spectrum::kGrid, raised, fed == zeros ? "is" : "is NOT" ) );
	}
	return 0;
}

//---------------------------------------------------------------------------
// --slice: a ridge is a slice of WALL time. Clicks every 0.5 s in the middle
// of 0.1 s slices are exactly 5 ridges apart at any frame rate, and the
// scroll is the elapsed fraction of the slice.
//---------------------------------------------------------------------------
int runSlice( const Perturb& perturb )
{
	std::printf( "\n=== slice: clicks every 0.5 s, Slice 0.1 s, at 60, 118 and 144 fps\n" );
	for( double fps : { 60.0, 118.0, 144.0 } )
	{
		Rig rig( false );
		rig.fps = fps;
		rig.Init( 320, 180 );
		rig.SetFlags( perturb.flags );
		rig.Quiet();
		rig.Set( PT_SLICE, ParamFromSlice( 0.1 ) );
		rig.Set( PT_RIDGES, ParamFromRidges( 64 ) );
		//One sample of 0.9 at 0.05 s past every half second.
		rig.feeder.left = []( double t ) {
			const long long i = std::llround( t * kFeedRate );
			return ( i - 2400 ) % 24000 == 0 && i >= 2400 ? 0.9 : 0.0;
		};
		rig.RenderSeconds( 4.0 );
		const double sliceSeconds = SliceFromParam( rig.plugin.GetById( PT_SLICE ) );
		std::vector< double > energy( 64, 0.0 );
		double most = 0.0;
		for( int i = 0; i < 64; ++i )
		{
			const float* row = ridgeRow( rig.plugin, i );
			for( int g = 0; g < spectrum::kGrid; ++g )
				energy[ static_cast< size_t >( i ) ] += row[ g ];
			most = std::max( most, energy[ static_cast< size_t >( i ) ] );
		}
		std::vector< int > peaks;
		for( int i = 1; i < 63; ++i )
			if( energy[ i ] > 0.3 * most && energy[ i ] >= energy[ i - 1 ] && energy[ i ] > energy[ i + 1 ] )
				peaks.push_back( i );
		bool five = peaks.size() >= 6;
		std::string gaps;
		for( size_t p = 1; p < peaks.size(); ++p )
		{
			five = five && peaks[ p ] - peaks[ p - 1 ] == 5;
			gaps += fmt( "%s%d", p > 1 ? " " : "", peaks[ p ] - peaks[ p - 1 ] );
		}
		Check( five, fmt( "%5.1f fps: %zu click ridges, %s ridges apart (expected 5 each)", fps, peaks.size(), gaps.c_str() ) );

		//The scroll: the terrain's position is ( t - latency ) / Slice.
		const FrameState& f   = rig.plugin.LastFrame();
		const double t        = ( rig.frame - 1 ) / fps;
		const double latency  = ( spectrum::kWindow / 2 + 2 * spectrum::kHop ) / static_cast< double >( kFeedRate );
		const double expected = ( t - latency ) / sliceSeconds;
		const double phase    = expected - std::floor( expected + 1e-9 );
		Check( within( std::fabs( f.progress - expected ), 1.0e-6 ) && within( std::fabs( f.phase - phase ), 1.0e-6 ),
		       fmt( "%5.1f fps: at %.4f s the terrain is %.6f slices on (expected %.6f, the analysis %.1f ms behind), phase %.6f", fps, t,
		            f.progress, expected, 1000.0 * latency, f.phase ) );
	}
	return 0;
}

//---------------------------------------------------------------------------
// --average: a ridge is the MEAN of its slice. Slice 1 s; a tone from 1.5 s:
// the slice [1, 2) holds it for half its hops and reads -3.01 dB under the
// full slices.
//---------------------------------------------------------------------------
int runAverage( const Perturb& perturb )
{
	std::printf( "\n=== average: Slice 1 s at 118 fps, a sine from t = 1.5 s\n" );
	const double fps = 118.0, amplitude = 0.5;
	const int k      = static_cast< int >( std::lround( spectrum::GridPoint( 1000.0 ) ) );
	const double hz  = spectrum::GridHz( k );
	Rig rig( false );
	rig.fps = fps;
	rig.Init( 320, 180 );
	rig.SetFlags( perturb.flags );
	rig.Quiet();
	rig.Set( PT_SLICE, ParamFromSlice( 1.0 ) );
	rig.Set( PT_RIDGES, ParamFromRidges( 16 ) );
	rig.feeder.left = [ = ]( double t ) { return t >= 1.5 ? amplitude * std::sin( 2.0 * kPi * hz * ( t - 1.5 ) ) : 0.0; };
	rig.RenderSeconds( 3.6 );
	const long long open = rig.plugin.LastFrame().sliceIndex;//the slice being taken
	auto rowOfSlice      = [ & ]( long long s ) { return ridgeRow( rig.plugin, static_cast< int >( open - 1 - s ) ); };
	const double before = rowOfSlice( 0 )[ k ], half = rowOfSlice( 1 )[ k ], full = rowOfSlice( 2 )[ k ];
	//A hop is placed at its window's centre; the harness feeds a frame's
	//samples before the frame, so the tone starts 1/fps earlier on the
	//terrain's clock: the slice holds it for 0.5 + 1/fps of its length.
	const double share    = 0.5 + 1.0 / fps;
	const double expected = 10.0 * std::log10( share );
	const double hops     = std::floor( 0.5 * kFeedRate / spectrum::kHop );
	//Four hops straddle the onset on each side's account (a window is eight
	//hops), and the slice's hop count is a whole number either way: five hops
	//of the tone's 46.
	const double bound = 10.0 * std::log10( 1.0 + 5.0 / hops );
	const double got   = levelDb( half ) - levelDb( full );
	Check( before == 0.0, fmt( "the slice [0, 1) before the tone: %.3g (expected exactly 0)", before ) );
	Check( within( std::fabs( levelDb( full ) - 20.0 * std::log10( amplitude ) ), toneBoundDb( hz ) ),
	       fmt( "the slice [2, 3): %.4f dB, the sine's level %.4f", levelDb( full ), 20.0 * std::log10( amplitude ) ) );
	Check( within( std::fabs( got - expected ), bound ),
	       fmt( "the slice [1, 2) reads %.4f dB under a full one, expected %.4f (the tone %.4f of it), error %.4f dB (bound %.4f: 5 hops of %.0f)", got,
	            expected, share, std::fabs( got - expected ), bound, hops ) );

	//Hop by hop: Slice 0.02 s (under two hops a slice) across the onset. A
	//mirror analyser, the plugin's own class, run on the feed: each hop goes
	//to the slice holding its window's centre (less the harness's 1/fps
	//lead), and each slice is the mean of its hops. The tap is earshot's
	//resampled copy of the feed, at the feed's rate here: the bound is the
	//tap's passband ripple at 1 kHz on the level, 9e-5 (the tone check's).
	{
		Rig fine( false );
		fine.fps = fps;
		fine.Init( 320, 180 );
		fine.SetFlags( perturb.flags );
		fine.Quiet();
		const double slice = 0.02;
		fine.Set( PT_SLICE, ParamFromSlice( slice ) );
		fine.Set( PT_RIDGES, ParamFromRidges( 256 ) );
		fine.feeder.left = rig.feeder.left;
		fine.RenderSeconds( 2.0 );
		const double sliceSeconds = SliceFromParam( fine.plugin.GetById( PT_SLICE ) );
		const long long openFine  = fine.plugin.LastFrame().sliceIndex;

		spectrum::Analyser mirror;
		mirror.Start( kFeedRate );
		const long long samples = static_cast< long long >( 1.95 * kFeedRate );
		std::vector< float > feed( static_cast< size_t >( samples ) );
		for( long long n = 0; n < samples; ++n )
			feed[ static_cast< size_t >( n ) ] = static_cast< float >( fine.feeder.left( static_cast< double >( n ) / kFeedRate ) );
		std::vector< spectrum::Hop > hopList;
		mirror.Push( feed.data(), static_cast< int >( feed.size() ), hopList );
		std::map< long long, std::pair< double, int > > means;
		for( const spectrum::Hop& h : hopList )
		{
			const double at = static_cast< double >( h.centre ) / kFeedRate - 1.0 / fps;
			auto& m         = means[ static_cast< long long >( std::floor( at / sliceSeconds ) ) ];
			m.first += h.power[ static_cast< size_t >( k ) ];
			m.second += 1;
		}
		const long long first = static_cast< long long >( std::floor( 1.4 / sliceSeconds ) ), last = static_cast< long long >( std::floor( 1.65 / sliceSeconds ) );
		double worst = 0.0;
		int compared = 0;
		for( long long s = first; s <= last; ++s )
		{
			if( s >= openFine || means.count( s ) == 0 )
				continue;
			const double want = means[ s ].first / means[ s ].second;
			const double have = ridgeRow( fine.plugin, static_cast< int >( openFine - 1 - s ) )[ k ];
			if( want < 1.0e-6 && have < 1.0e-6 )
			{
				++compared;
				continue;
			}
			worst = std::max( worst, std::fabs( have - want ) / std::max( want, 1.0e-6 ) );
			++compared;
		}
		Check( compared >= 10 && within( worst, 2.0 * 9.0e-5 + 1.0e-5 ),
		       fmt( "Slice %.2f s, %d slices across the onset, each the mean of the hops centred in it: worst %.2e of the power (bound %.1e)",
		            sliceSeconds, compared, worst, 2.0 * 9.0e-5 + 1.0e-5 ) );
	}
	return 0;
}

//---------------------------------------------------------------------------
// --sync: Slice Sync puts the slices on the host's beat grid, at any frame
// rate and any tempo; with no transport, its own 120 BPM.
//---------------------------------------------------------------------------
int runSync( const Perturb& perturb )
{
	std::printf( "\n=== sync: Slice Sync 1/4 beat on a 100 BPM transport, 6 s, at 60, 118 and 144 fps; and with no transport\n" );
	for( double fps : { 60.0, 118.0, 144.0 } )
	{
		Rig rig( false );
		rig.fps = fps;
		rig.bpm = 100.0;
		rig.Init( 320, 180 );
		rig.SetFlags( perturb.flags );
		rig.Quiet();
		rig.Set( PT_SLICE_SYNC, static_cast< float >( SliceSync::Quarter ) );
		int wrong = 0, frames = 0;
		for( int f = 0; f < static_cast< int >( std::llround( 6.0 * fps ) ); ++f )
		{
			rig.Render( 1 );
			const double slices = ( static_cast< double >( f ) / fps ) * ( rig.bpm / 60.0 ) / 0.25;
			if( std::fabs( slices - std::round( slices ) ) < 1.0e-5 )
				continue;//on a boundary: the float bar phase may land either side
			++frames;
			wrong += rig.plugin.LastFrame().sliceIndex != static_cast< long long >( std::floor( slices ) ) ? 1 : 0;
		}
		const long long total = rig.plugin.LastFrame().sliceIndex;
		const double t        = ( rig.frame - 1 ) / fps;
		const long long want  = static_cast< long long >( std::floor( t * rig.bpm / 60.0 / 0.25 + 1e-9 ) ) + perturb.extraSlices;
		Check( wrong == 0 && total == want, fmt( "%5.1f fps: %lld slices in %.3f s (expected %lld); %d of %d frames off the beat grid", fps, total, t,
		                                         want, wrong, frames ) );
	}
	{
		Rig rig( false );
		rig.Init( 320, 180 );
		rig.SetFlags( perturb.flags );
		rig.Quiet();
		rig.Set( PT_SLICE_SYNC, static_cast< float >( SliceSync::Half ) );
		rig.RenderSeconds( 4.0 );
		const long long total = rig.plugin.LastFrame().sliceIndex;
		const double t        = ( rig.frame - 1 ) / rig.fps;
		const long long want  = static_cast< long long >( std::floor( t * 2.0 / 0.5 + 1e-9 ) ) + perturb.extraSlices;
		Check( total == want, fmt( "no transport, 1/2 beat: %lld slices in %.3f s at the own 120 BPM (expected %lld)", total, t, want ) );
	}
	return 0;
}

//---------------------------------------------------------------------------
// --freeze: Freeze holds the picture, bit for bit, while the sound goes on;
// released, the terrain moves again.
//---------------------------------------------------------------------------
int runFreeze( const Perturb& perturb )
{
	std::printf( "\n=== freeze: the music fed throughout; Freeze for 1 s\n" );
	for( bool over : { false, true } )
	{
		Rig rig( over );
		rig.Init( 320, 180 );
		rig.SetFlags( perturb.flags );
		rig.Quiet();
		rig.Set( PT_SWAY, ParamFromSway( 0.2 ) );
		rig.Set( PT_GLOW, 0.3f );
		if( over )
		{
			rig.Set( PT_SIGNAL, static_cast< float >( Signal::Both ) );
			rig.Set( PT_COLOUR_BY, static_cast< float >( ColourBy::Clip ) );
			rig.clip = [ & ]( int f ) { return portrait( rig.width, rig.height, 0.1 * std::sin( f / 20.0 ) ); };
		}
		rig.feeder.left = musicAt;
		rig.RenderSeconds( 1.5 );
		rig.Set( PT_FREEZE, 1.0f );
		rig.Render( 1 );
		const Floats held       = rig.Output();
		const long long slices  = rig.plugin.LastFrame().sliceIndex;
		int changed             = 0;
		for( int i = 0; i < 60; ++i )
		{
			rig.Render( 1 );
			changed += rig.Output() != held || rig.plugin.LastFrame().sliceIndex != slices ? 1 : 0;
		}
		rig.Set( PT_FREEZE, 0.0f );
		rig.RenderSeconds( 0.5 );
		const long long after = rig.plugin.LastFrame().sliceIndex - slices;
		const long long want  = static_cast< long long >( std::llround( 0.5 / SliceFromParam( rig.plugin.GetById( PT_SLICE ) ) ) );
		Check( changed == 0 && std::llabs( after - want ) <= 1 && rig.Output() != held,
		       fmt( "%s: %d of 60 frozen frames differ from the first; released, %lld slices in 0.5 s (expected %lld +- 1)", over ? "Over" : "source",
		            changed, after, want ) );
	}
	return 0;
}
