//===========================================================================
// --negative: each check against a wrong model; every one must FAIL.
//===========================================================================
int runNegative()
{
	struct Case
	{
		const char* name;
		std::function< int( const Perturb& ) > run;
		Perturb perturb;
		const char* what;
	};
	std::vector< Case > cases;
	auto add = [ & ]( const char* name, std::function< int( const Perturb& ) > run, auto edit, const char* what ) {
		Perturb p;
		edit( p );
		cases.push_back( { name, run, p, what } );
	};
	add( "slice", runSlice, []( Perturb& p ) { p.flags = kTestPerFrameClock; }, "the plugin: every frame 1/60 s (slices by frame count)" );
	add( "tone", runTone, []( Perturb& p ) { p.flags = kTestLinearAxis; }, "the plugin: the points spaced linearly in Hz" );
	add( "average", runAverage, []( Perturb& p ) { p.flags = kTestLastHop; }, "the plugin: a ridge is its slice's last analysis, not the mean" );
	add( "hidden", runHidden, []( Perturb& p ) { p.flags = kTestFrontToBack; }, "the plugin: ridges drawn front to back" );
	add( "law", runLaw, []( Perturb& p ) { p.flags = kTestWrongLaw; }, "the plugin: every FFT Law read as Linear Mag" );
	add( "silence", runSilence, []( Perturb& p ) { p.flags = kTestNoiseFloor; }, "the plugin: a dither of 1e-10 on every power" );
	add( "freeze", runFreeze, []( Perturb& p ) { p.flags = kTestFreezeScrolls; }, "the plugin: the scroll runs on under Freeze" );
	add( "sync", runSync, []( Perturb& p ) { p.flags = kTestSyncOwnClock; }, "the plugin: Slice Sync on its own 120 BPM, deaf to the host" );
	add( "scan", runScan, []( Perturb& p ) { p.flags = kTestClipFiltered; }, "the plugin: the scan row read filtered, between texels" );
	add( "scan", runScan, []( Perturb& p ) { p.flags = kTestClipLive; }, "the plugin: every ridge drawn from the row being read now" );
	add( "paint", runPaint, []( Perturb& p ) { p.flags = kTestClipFiltered; }, "the plugin: the clip's colour read filtered" );
	add( "paint", runPaint, []( Perturb& p ) { p.flags = kTestClipLive; }, "the plugin: every ridge coloured from the row being read now" );
	add( "mix0", runMix0, []( Perturb& p ) { p.mixSlack = 1.0 / 4096.0; }, "expect the clip 1/4096 brighter" );
	add( "sync", runSync, []( Perturb& p ) { p.extraSlices = 1; }, "expect one slice more" );
	add( "tone", runTone, []( Perturb& p ) { p.levelShift = 0.05; }, "expect every level 0.05 dB higher" );
	add( "camera", runCamera, []( Perturb& p ) { p.fovScale = 1.001; }, "expect a Field of View 0.1% wider" );

	std::printf( "\n=== negative: %zu wrong models, each must FAIL its check\n", cases.size() );
	int caught = 0;
	for( const Case& c : cases )
	{
		const int before = g_failures;
		std::FILE* saved = stdout;
		stdout           = std::fopen( "/dev/null", "w" );
		c.run( c.perturb );
		std::fclose( stdout );
		stdout            = saved;
		const bool failed = g_failures > before;
		g_failures        = before;
		std::printf( "  %s  --%-10s %s\n", failed ? "ok  " : "MISS", c.name, c.what );
		std::fflush( stdout );
		if( failed )
			++caught;
	}
	std::printf( "\n  %d of %zu wrong models caught\n", caught, cases.size() );
	if( caught != static_cast< int >( cases.size() ) )
		++g_failures;
	return 0;
}
