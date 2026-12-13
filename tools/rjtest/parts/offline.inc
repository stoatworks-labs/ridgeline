//===========================================================================
// --offline: no GL (CI's runners have none worth the name). The names, the
// mappings, the analysis on its own, the host law, the camera's sums.
//===========================================================================
int runOffline( const Perturb& perturb )
{
	std::printf( "\n=== offline: names, mappings, the analysis and the camera without GL\n" );
	for( bool over : { false, true } )
	{
		RidgelinePlugin plugin( over );
		size_t longest = 0;
		bool named     = true;
		for( unsigned int i = 0; i < plugin.ParamCount(); ++i )
		{
			const char* name = plugin.GetParamName( i );
			named            = named && name != nullptr && *name != '\0';
			longest          = std::max( longest, name ? std::strlen( name ) : 0 );
		}
		Check( named && longest <= 16, fmt( "%s: %u parameters, every one named, the longest %zu characters (at most 16)", over ? "Over" : "source",
		                                    plugin.ParamCount(), longest ) );
	}

	//Each mapping and its inverse.
	struct Round
	{
		const char* name;
		std::function< double( float ) > from;
		std::function< float( double ) > to;
	};
	const Round rounds[] = {
		{ "Gain", GainFromParam, ParamFromGain },       { "Slice", SliceFromParam, ParamFromSlice },
		{ "Low", LowFromParam, ParamFromLow },          { "High", HighFromParam, ParamFromHigh },
		{ "Floor", FloorFromParam, ParamFromFloor },    { "Smooth", SmoothFromParam, ParamFromSmooth },
		{ "Cam Height", CamHeightFromParam, ParamFromCamHeight }, { "Field of View", FovFromParam, ParamFromFov },
		{ "Fly Sway", SwayFromParam, ParamFromSway },   { "Line Width", LineWidthFromParam, ParamFromLineWidth },
		{ "Fade", FadeFromParam, ParamFromFade },
	};
	for( const Round& r : rounds )
	{
		double worst = 0.0;
		for( int i = 1; i <= 20; ++i )
		{
			const float v = i / 20.0f;
			worst         = std::max( worst, static_cast< double >( std::fabs( r.to( r.from( v ) ) - v ) ) );
		}
		Check( within( worst, 4.0e-6 ), fmt( "%-13s from the slider and back: worst %.1e (bound 4e-6)", r.name, worst ) );
	}
	{
		bool ok = true;
		for( int n : { 16, 64, 96, 200, 256 } )
			ok = ok && RidgesFromParam( ParamFromRidges( n ) ) == n;
		for( int n : { 64, 100, 256, 512 } )
			ok = ok && DetailFromParam( ParamFromDetail( n ) ) == n;
		for( double deg : { 5.0, 25.0, 60.0, 75.0 } )
			ok = ok && std::fabs( TiltFromParam( ParamFromTilt( deg ) ) - deg ) < 1e-3 && !FlatFromParam( ParamFromTilt( deg ) );
		ok = ok && FlatFromParam( 1.0f ) && FlatFromParam( kFlatFrom ) && FadeFromParam( 0.0f ) == 0.0;
		Check( ok, "Ridges and Detail are whole numbers that round-trip; Tilt 5 to 75 degrees under the Flat detent, Flat at its top; Fade 0 is none" );
	}

	//The analysis on its own: a sine at a grid frequency, one window.
	{
		spectrum::Analyser analyser;
		analyser.Start( kFeedRate );
		const int k     = static_cast< int >( std::lround( spectrum::GridPoint( 1000.0 ) ) );
		const double hz = spectrum::GridHz( k );
		std::vector< float > window( spectrum::kWindow ), power;
		for( int n = 0; n < spectrum::kWindow; ++n )
			window[ static_cast< size_t >( n ) ] = static_cast< float >( 0.5 * std::sin( 2.0 * kPi * hz * n / kFeedRate + 0.3 ) );
		analyser.AnalyseWindow( window.data(), power );
		int best = 0;
		for( int g = 1; g < spectrum::kGrid; ++g )
			if( power[ static_cast< size_t >( g ) ] > power[ static_cast< size_t >( best ) ] )
				best = g;
		const double error = std::fabs( levelDb( power[ static_cast< size_t >( best ) ] ) - 20.0 * std::log10( 0.5 ) - perturb.levelShift );
		//No earshot tap here: the parabola, the image and the float only.
		const double bound = toneBoundDb( hz ) - 20.0 * std::log10( 1.0 + 9.0e-5 );
		Check( best == k && within( error, bound ),
		       fmt( "a sine of 0.5 at %.2f Hz, one window: loudest at grid point %d (expected %d), %.5f dB off (bound %.4f)", hz, best, k, error, bound ) );
		std::fill( window.begin(), window.end(), 0.0f );
		analyser.AnalyseWindow( window.data(), power );
		Check( std::all_of( power.begin(), power.end(), []( float p ) { return p == 0.0f; } ), "a window of zeros: every power exactly 0" );
	}

	//The host law: one bin of a sine, every law, onto the grid.
	for( int law = 0; law < static_cast< int >( FftLaw::Count ); ++law )
	{
		earshot::HostBins hb;
		hb.value      = ( law == 1 || law == 3 ) ? earshot::HostBins::Value::Power : earshot::HostBins::Value::Magnitude;
		hb.layout     = law >= 2 ? earshot::HostBins::Layout::Log : earshot::HostBins::Layout::Linear;
		hb.sampleRate = 48000.0;
		float bins[ kHostBins ] = {};
		double lo, hi;
		earshot::HostAnalyser::binSpan( 30, kHostBins, hb, lo, hi );
		bins[ 30 ] = static_cast< float >( hb.value == earshot::HostBins::Value::Power ? 0.125 * 0.125 : 0.125 );
		std::vector< float > grid( spectrum::kGrid );
		spectrum::AnalysisFaults faults;
		faults.wrongLaw = ( perturb.flags & kTestWrongLaw ) != 0;
		spectrum::HostToGrid( bins, kHostBins, static_cast< FftLaw >( law ), 48000.0, faults, grid.data() );
		const double top = *std::max_element( grid.begin(), grid.end() );
		Check( within( std::fabs( levelDb( top ) - 20.0 * std::log10( 0.5 ) ), 1.0e-4 ),
		       fmt( "%-12s bin 30 [%.0f, %.0f) Hz of a sine of 0.5: %.5f dB", FftLawName( law ), lo, hi, levelDb( top ) ) );
	}

	//The camera: the front edge's centre lands at kFrontNdc, whatever the view.
	{
		double worst = 0.0;
		for( double tilt : { 5.0, 25.0, 50.0 } )
			for( double fov : { 15.0, 50.0, 100.0 } )
			{
				const camera::Setup s = camera::Make( false, tilt, 1.0, fov, 0.0, 16.0 / 9.0 );
				const double p[ 3 ]   = { 0.0, 0.0, 0.0 };
				double nx, ny, depth;
				camera::Project( s, p, nx, ny, depth );
				if( tilt + std::atan( 0.85 * std::tan( fov * kPi / 360.0 ) ) * 180.0 / kPi < camera::kMaxDepression )
					worst = std::max( worst, std::fabs( ny - camera::kFrontNdc ) + std::fabs( nx ) );
			}
		Check( within( worst, 1.0e-12 ), fmt( "the front edge's centre at ndc (0, %.2f) for every Tilt and FOV under the overhead limit: worst %.1e",
		                                      camera::kFrontNdc, worst ) );
	}
	return 0;
}
