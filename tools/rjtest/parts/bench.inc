//===========================================================================
// --bench: ms a frame, glFinish both sides, the music fed.
//===========================================================================
int runBench()
{
	std::printf( "\n=== bench: ms a frame, glFinish both sides, 60 frames at 60 fps after 2 s of the music, Detail 512 but where said\n" );
	std::printf( "  %-34s %9s %9s %9s\n", "", "720p", "1080p", "4K" );
	struct Row
	{
		const char* name;
		bool over;
		std::vector< std::pair< unsigned int, float > > set;
	};
	const Row rows[] = {
		{ "source, the defaults", false, {} },
		{ "source, 64 ridges", false, { { PT_RIDGES, ParamFromRidges( 64 ) }, { PT_DETAIL, ParamFromDetail( 512 ) } } },
		{ "source, 128 ridges", false, { { PT_RIDGES, ParamFromRidges( 128 ) }, { PT_DETAIL, ParamFromDetail( 512 ) } } },
		{ "source, 256 ridges", false, { { PT_RIDGES, ParamFromRidges( 256 ) }, { PT_DETAIL, ParamFromDetail( 512 ) } } },
		{ "source, 256, Glow 1, Smooth 1", false,
		  { { PT_RIDGES, ParamFromRidges( 256 ) }, { PT_DETAIL, ParamFromDetail( 512 ) }, { PT_GLOW, 1.0f }, { PT_SMOOTH, 1.0f } } },
		{ "source, 256, Line Width 6", false,
		  { { PT_RIDGES, ParamFromRidges( 256 ) }, { PT_DETAIL, ParamFromDetail( 512 ) }, { PT_LINE_WIDTH, 1.0f } } },
		{ "Over, the defaults", true, {} },
		{ "Over, 256, Composite Over", true,
		  { { PT_RIDGES, ParamFromRidges( 256 ) }, { PT_DETAIL, ParamFromDetail( 512 ) }, { PT_COMPOSITE, 0.0f } } },
	};
	for( const Row& row : rows )
	{
		std::printf( "  %-34s", row.name );
		for( const auto& size : { std::pair< int, int > { 1280, 720 }, { 1920, 1080 }, { 3840, 2160 } } )
		{
			Rig rig( row.over );
			rig.Init( size.first, size.second );
			for( const auto& s : row.set )
				rig.Set( s.first, s.second );
			rig.feeder.left = musicAt;
			rig.RenderSeconds( 2.0 );
			glFinish();
			const auto start = std::chrono::steady_clock::now();
			rig.Render( 60 );
			glFinish();
			const double ms = std::chrono::duration< double, std::milli >( std::chrono::steady_clock::now() - start ).count() / 60.0;
			std::printf( " %9.2f", ms );
			std::fflush( stdout );
		}
		std::printf( "\n" );
	}
	return 0;
}
