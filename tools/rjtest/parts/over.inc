//===========================================================================
// The Over: Mix 0, the scan of the clip's row, its colours.
//===========================================================================

int runMix0( const Perturb& perturb )
{
	std::printf( "\n=== mix0: the Over at Mix 0 is the clip, bit for bit (alpha too), every Composite, Background and Signal, the music on\n" );
	for( const auto& size : kRasters )
		for( int composite = 0; composite < static_cast< int >( Composite::Count ); ++composite )
			for( int ground = 0; ground < static_cast< int >( Background::Count ); ++ground )
				for( int signal = 0; signal < static_cast< int >( Signal::Count ); ++signal )
				{
					const Floats picture = portrait( size.first, size.second );
					Rig rig( true );
					rig.Init( size.first, size.second, &picture );
					rig.SetFlags( perturb.flags );
					rig.Set( PT_MIX, 0.0f );
					rig.Set( PT_GRAIN, 0.5f );
					rig.Set( PT_GLOW, 0.5f );
					rig.Set( PT_COMPOSITE, static_cast< float >( composite ) );
					rig.Set( PT_BACKGROUND, static_cast< float >( ground ) );
					rig.Set( PT_SIGNAL, static_cast< float >( signal ) );
					rig.feeder.left = musicAt;
					rig.Render( 12 );
					const Floats out = rig.Output();
					double worst     = 0.0;
					for( size_t i = 0; i < out.size(); ++i )
					{
						const double d = std::fabs( out[ i ] - ( picture[ i ] + perturb.mixSlack ) );
						worst          = std::max( worst, std::isfinite( d ) ? d : 1.0e30 );
					}
					Check( worst == 0.0, fmt( "%dx%d %-12s on %-8s, Signal %-8s: worst %.2e from the clip, every channel (bound 0)", size.first,
					                          size.second, CompositeName( composite ), BackgroundName( ground ), SignalName( signal ), worst ) );
				}
	return 0;
}

/// What the scan should have stored: per ring row, the clip's row as it was
/// read (rgb, luma), kept in step with the plugin by the harness alone.
struct ScanMirror
{
	std::vector< float > rows = std::vector< float >( static_cast< size_t >( kRows ) * spectrum::kGrid * 4, 0.0f );
	std::vector< char > written = std::vector< char >( kRows, 0 );

	/// Frame done: the rows it opened (or the one being taken) hold `clip`'s row.
	void Frame( int headBefore, int headAfter, const Floats& clip, int w, int h, double scanRow )
	{
		const int fromTop = std::clamp( static_cast< int >( std::floor( scanRow * h ) ), 0, h - 1 );
		const int glRow   = h - 1 - fromTop;
		std::vector< int > rowsOpened;
		if( headAfter == headBefore )
			rowsOpened.push_back( headAfter );
		else
			for( int r = ( headBefore + 1 ) % kRows;; r = ( r + 1 ) % kRows )
			{
				rowsOpened.push_back( r );
				if( r == headAfter )
					break;
			}
		for( int r : rowsOpened )
		{
			written[ static_cast< size_t >( r ) ] = 1;
			for( int k = 0; k < spectrum::kGrid; ++k )
			{
				const int col   = ( k * ( w - 1 ) + 511 ) / 1023;
				const float* px = &clip[ ( static_cast< size_t >( glRow ) * w + col ) * 4 ];
				float* out      = &rows[ ( static_cast< size_t >( r ) * spectrum::kGrid + k ) * 4 ];
				out[ 0 ]        = px[ 0 ];
				out[ 1 ]        = px[ 1 ];
				out[ 2 ]        = px[ 2 ];
				out[ 3 ]        = 0.2126f * px[ 0 ] + 0.7152f * px[ 1 ] + 0.0722f * px[ 2 ];
			}
		}
	}
};

/// The Over on a moving portrait, Signal Clip Row, mirrored frame by frame;
/// Scan Row moved from 0.5 to 0.2 at 1 s.
struct ScanRun
{
	Rig rig;
	ScanMirror mirror;
	double scanRow = 0.5;
	ScanRun( int w, int h, const Perturb& perturb, int colourBy ) :
		rig( true )
	{
		rig.Init( w, h );
		rig.SetFlags( perturb.flags );
		rig.Quiet();
		rig.Set( PT_SIGNAL, static_cast< float >( Signal::ClipRow ) );
		rig.Set( PT_COLOUR_BY, static_cast< float >( colourBy ) );
		rig.Set( PT_RIDGES, ParamFromRidges( 64 ) );
		rig.Set( PT_DETAIL, ParamFromDetail( 256 ) );
		rig.Set( PT_SCAN_ROW, static_cast< float >( scanRow ) );
		//The portrait, with every column's blue its own: neighbouring columns
		//of a smooth picture can be equal, and a scan that read the wrong one
		//would pass. 37 is prime to 251, so no two columns closer than 251
		//share a blue, and k/255 is exact in 8 bits.
		rig.clip = [ w, h ]( int f ) {
			Floats picture = portrait( w, h, 0.004 * f - 0.2 );
			for( int y = 0; y < h; ++y )
				for( int x = 0; x < w; ++x )
					picture[ ( static_cast< size_t >( y ) * w + x ) * 4 + 2 ] = static_cast< float >( ( x * 37 ) % 251 ) / 255.0f;
			return picture;
		};
		for( int f = 0; f < 90; ++f )
		{
			if( f == 60 )
			{
				scanRow = 0.2;
				rig.Set( PT_SCAN_ROW, static_cast< float >( scanRow ) );
			}
			const int before = rig.plugin.LastFrame().head;
			const int frame  = rig.frame;
			rig.Render( 1 );
			mirror.Frame( before, rig.plugin.LastFrame().head, rig.clip( frame ), w, h, scanRow );
		}
	}
};

//---------------------------------------------------------------------------
// --scan: each ridge holds the clip's row as it was read, texel for texel; a
// Scan Row change reaches only the ridges taken after it; the terrain draws
// each ridge from its own row.
//---------------------------------------------------------------------------
int runScan( const Perturb& perturb )
{
	std::printf( "\n=== scan: Signal Clip Row on a moving portrait, Scan Row 0.5 then 0.2 from 1 s\n" );
	for( const auto& raster : kRasters )
	{
		ScanRun run( raster.first, raster.second, perturb, static_cast< int >( ColourBy::Line ) );
		const std::vector< float > stored = run.rig.plugin.ReadClipHistoryForTest();
		int rows = 0, wrongRows = 0;
		double worstLuma = 0.0;
		for( int r = 0; r < kRows; ++r )
		{
			if( !run.mirror.written[ static_cast< size_t >( r ) ] )
				continue;
			++rows;
			bool same = !stored.empty();
			for( int k = 0; k < spectrum::kGrid && same; ++k )
			{
				const size_t at = ( static_cast< size_t >( r ) * spectrum::kGrid + k ) * 4;
				same = stored[ at ] == run.mirror.rows[ at ] && stored[ at + 1 ] == run.mirror.rows[ at + 1 ] && stored[ at + 2 ] == run.mirror.rows[ at + 2 ];
				worstLuma = std::max( worstLuma, static_cast< double >( std::fabs( stored[ at + 3 ] - run.mirror.rows[ at + 3 ] ) ) );
			}
			wrongRows += same ? 0 : 1;
		}
		//The ridges taken before the change still hold row 0.5's pixels.
		const long long slices = run.rig.plugin.LastFrame().sliceIndex;
		Check( rows > 20 && wrongRows == 0 && within( worstLuma, 4.0 * kU ),
		       fmt( "%dx%d: %d rows written over %lld slices; %d differ from the clip's row as read (rgb exact); luma worst %.1e (bound 4 half-ULPs)",
		            raster.first, raster.second, rows, slices, wrongRows, worstLuma ) );

		//The terrain: ridge i's heights are ITS row's luma at the Detail points.
		const Floats probe = run.rig.plugin.ProbeRidgesForTest();
		const int points   = DetailFromParam( run.rig.plugin.GetById( PT_DETAIL ) );
		const int ridges   = RidgesFromParam( run.rig.plugin.GetById( PT_RIDGES ) );
		const int head     = run.rig.plugin.LastFrame().head;
		double worst = 0.0;
		int checked  = 0;
		bool fine    = !probe.empty();
		for( int i = -1; i < ridges && fine; ++i )
		{
			const int r = rowOfRidge( head, i );
			if( !run.mirror.written[ static_cast< size_t >( r ) ] )
				continue;
			for( int j = 0; j < points; ++j )
			{
				const double g  = static_cast< double >( j ) / ( points - 1 ) * 1023.0;
				const int a     = static_cast< int >( std::floor( g ) ), b = std::min( a + 1, 1023 );
				const double la = stored[ ( static_cast< size_t >( r ) * spectrum::kGrid + a ) * 4 + 3 ];
				const double lb = stored[ ( static_cast< size_t >( r ) * spectrum::kGrid + b ) * 4 + 3 ];
				const double want = la + ( lb - la ) * ( g - a );
				const double got  = probe[ ( static_cast< size_t >( j ) + static_cast< size_t >( i + 1 ) * points ) * 4 ];
				const double e    = std::fabs( got - want );
				worst             = std::max( worst, e );
				fine              = within( e, 3.0e-4 * std::fabs( lb - la ) + 1.0e-6 );
				++checked;
			}
		}
		Check( fine && checked > 1000, fmt( "%dx%d: %d drawn heights, each its own ridge's row's luma (worst %.2e; bound 3e-4 of the step + 1e-6)",
		                                    raster.first, raster.second, checked, worst ) );
	}
	return 0;
}

//---------------------------------------------------------------------------
// --paint: Colour By Clip draws each point in the clip's colour where it was
// read, stored with the ridge.
//---------------------------------------------------------------------------
int runPaint( const Perturb& perturb )
{
	std::printf( "\n=== paint: Colour By Clip, each point the colour of the pixel it was read from\n" );
	for( const auto& raster : kRasters )
	{
		ScanRun run( raster.first, raster.second, perturb, static_cast< int >( ColourBy::Clip ) );
		const Floats probe = run.rig.plugin.ProbeRidgesForTest();
		const int points   = DetailFromParam( run.rig.plugin.GetById( PT_DETAIL ) );
		const int ridges   = RidgesFromParam( run.rig.plugin.GetById( PT_RIDGES ) );
		const int head     = run.rig.plugin.LastFrame().head;
		int checked = 0, wrong = 0;
		for( int i = -1; i < ridges && !probe.empty(); ++i )
		{
			const int r = rowOfRidge( head, i );
			if( !run.mirror.written[ static_cast< size_t >( r ) ] )
				continue;
			for( int j = 0; j < points; ++j )
			{
				const int k       = static_cast< int >( std::floor( static_cast< float >( j ) / static_cast< float >( points - 1 ) * 1023.0f + 0.5f ) );
				const float* want = &run.mirror.rows[ ( static_cast< size_t >( r ) * spectrum::kGrid + k ) * 4 ];
				const float* got  = &probe[ ( static_cast< size_t >( j ) + static_cast< size_t >( i + 1 ) * points ) * 4 + 1 ];
				++checked;
				wrong += got[ 0 ] == want[ 0 ] && got[ 1 ] == want[ 1 ] && got[ 2 ] == want[ 2 ] ? 0 : 1;
			}
		}
		Check( checked > 1000 && wrong == 0, fmt( "%dx%d: %d points, %d not the clip's pixel exactly", raster.first, raster.second, checked, wrong ) );
	}
	return 0;
}
