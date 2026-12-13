//===========================================================================
// The terrain: hidden lines, the camera, the host's GL state.
//===========================================================================

/// A history in which ridge i of the plugin's ring has the flat height h[ i ]
/// (every grid point), the rest 0. Floor -80 dB, Gain 0.
std::vector< float > flatHistory( const RidgelinePlugin& plugin, const std::vector< std::pair< int, double > >& ridges )
{
	std::vector< float > powers( static_cast< size_t >( kRows ) * spectrum::kGrid, 0.0f );
	for( const auto& r : ridges )
	{
		const int row = rowOfRidge( plugin.LastFrame().head, r.first );
		std::fill( powers.begin() + static_cast< long >( row ) * spectrum::kGrid, powers.begin() + static_cast< long >( row + 1 ) * spectrum::kGrid,
		           static_cast< float >( powerOfHeight( r.second, -80.0 ) ) );
	}
	return powers;
}

/// ndc y of a terrain point at x = 0.
double ndcY( const camera::Setup& s, double y, double z )
{
	const double p[ 3 ] = { 0.0, y, z };
	double nx, ny, depth;
	camera::Project( s, p, nx, ny, depth );
	return ny;
}

//---------------------------------------------------------------------------
// --hidden: a near ridge hides a far one by painter's order. Ridge A (far,
// red, the ridge behind) sits halfway up ridge B's (near, green) silhouette: with Fill 1 not one
// red pixel; with Fill 0, A's whole line.
//---------------------------------------------------------------------------
int runHidden( const Perturb& perturb )
{
	std::printf( "\n=== hidden: ridge 3 (red) behind ridge 2 (green, full height), the default camera\n" );
	for( const auto& raster : kRasters )
	{
		Rig rig( false );
		rig.Init( raster.first, raster.second );
		rig.SetFlags( perturb.flags );
		rig.Quiet();
		rig.Set( PT_RIDGES, ParamFromRidges( 16 ) );
		rig.Set( PT_FREEZE, 1.0f );
		rig.Render( 2 );
		const FrameState& f  = rig.plugin.LastFrame();
		const double spacing = camera::kDepth / RidgesFromParam( rig.plugin.GetById( PT_RIDGES ) );
		const double rise    = camera::kMaxHeight;
		const double zA = ( 3 + f.phase ) * spacing, zB = ( 2 + f.phase ) * spacing;
		//A's height: its line halfway up B's silhouette on the screen.
		const double yB0 = ndcY( f.camera, 0.0, zB ), yB1 = ndcY( f.camera, rise, zB );
		double lo = 0.0, hi = 1.0;
		for( int i = 0; i < 60; ++i )
		{
			const double mid = 0.5 * ( lo + hi );
			( ndcY( f.camera, mid * rise, zA ) < 0.5 * ( yB0 + yB1 ) ? lo : hi ) = mid;
		}
		const double hA     = 0.5 * ( lo + hi );
		//Pixels from A's line to B's nearer edge. A must sit inside, not on
		//B's baseline or its top: a check with A at either end could not see
		//a silhouette that leaves out its lower or upper half.
		const double yA     = ndcY( f.camera, hA * rise, zA );
		const double margin = 0.5 * std::min( yA - yB0, yB1 - yA ) * raster.second;
		rig.plugin.LoadHistoryForTest( flatHistory( rig.plugin, { { 3, hA }, { 2, 1.0 } } ) );
		rig.plugin.SetTestRidgesForTest( 3, 2 );
		//A's line spans these columns on the screen (Camera.h, in double).
		double ends[ 2 ];
		for( int e = 0; e < 2; ++e )
		{
			const double p[ 3 ] = { e == 0 ? -1.0 : 1.0, hA * rise, zA };
			double nx, ny, depth;
			camera::Project( f.camera, p, nx, ny, depth );
			ends[ e ] = std::clamp( ( nx * 0.5 + 0.5 ) * raster.first, 0.0, static_cast< double >( raster.first ) );
		}
		const int span = static_cast< int >( std::floor( ends[ 1 ] - ends[ 0 ] ) );
		int counts[ 2 ] = { 0, 0 }, columns = 0;
		for( int fill = 1; fill >= 0; --fill )
		{
			rig.Set( PT_FILL, static_cast< float >( fill ) );
			rig.Render( 1 );
			const Floats out = rig.Output();
			std::vector< char > lit( static_cast< size_t >( raster.first ), 0 );
			for( size_t i = 0; i < out.size(); i += 4 )
				if( out[ i ] > 0.02f && out[ i ] > out[ i + 1 ] )
				{
					++counts[ fill ];
					lit[ ( i / 4 ) % static_cast< size_t >( raster.first ) ] = 1;
				}
			if( fill == 0 )
				columns = static_cast< int >( std::count( lit.begin(), lit.end(), 1 ) );
		}
		const double halfLine = 0.5 * LineWidthFromParam( rig.plugin.GetById( PT_LINE_WIDTH ) ) * raster.second / 1080.0;
		Check( counts[ 1 ] == 0 && columns >= span - 2 && margin > halfLine + 2.0 && hA > 0.05 && hA < 0.95,
		       fmt( "%dx%d: red pixels with Fill 1: %d (expected 0); with Fill 0: %d, in %d columns (A's line spans %d); A at height %.3f, %.1f px inside B's silhouette",
		            raster.first, raster.second, counts[ 1 ], counts[ 0 ], columns, span, hA, margin ) );
	}
	return 0;
}

//---------------------------------------------------------------------------
// --camera: the GLSL projection is Camera.h's, in double; Flat's x does not
// depend on depth or height; a spike's apex is drawn where it projects.
//---------------------------------------------------------------------------
int runCamera( const Perturb& perturb )
{
	std::printf( "\n=== camera: the shader's projection against Camera.h in double; a spike in the picture\n" );
	struct View
	{
		double tilt, fov, height, sway;
		bool flat;
	};
	const View views[] = { { 25, 40, 1.0, 0.0, false }, { 5, 15, 0.15, 0.3, false }, { 74, 100, 2.5, -0.5, false }, { 45, 70, 0.4, 0.1, false },
		                   { 0, 0, 1.0, 0.2, true } };
	for( const View& v : views )
	{
		Rig rig( false );
		rig.Init( 320, 180 );
		rig.SetFlags( perturb.flags );
		rig.Quiet();
		rig.Set( PT_TILT, v.flat ? 1.0f : ParamFromTilt( v.tilt ) );
		rig.Set( PT_FOV, ParamFromFov( v.fov ) );
		rig.Set( PT_CAM_HEIGHT, ParamFromCamHeight( v.height ) );
		rig.Render( 1 );
		//The sway at a fixed place: the camera's x is the plugin's, read back.
		const camera::Setup used = rig.plugin.LastFrame().camera;
		const camera::Setup want =
			camera::Make( v.flat, TiltFromParam( ParamFromTilt( v.tilt ) ), CamHeightFromParam( ParamFromCamHeight( v.height ) ),
		                  FovFromParam( ParamFromFov( v.fov ) ) * perturb.fovScale, used.sway, 320.0 / 180.0 );
		std::vector< float > xyz;
		for( int i = 0; i <= 8; ++i )
			for( int j = 0; j <= 6; ++j )
				for( int k = 0; k <= 4; ++k )
				{
					xyz.push_back( static_cast< float >( -1.0 + 0.25 * i ) );
					xyz.push_back( static_cast< float >( 0.1 * j ) );
					xyz.push_back( static_cast< float >( -0.2 + 0.8 * k ) );
				}
		const Floats got = rig.plugin.ProbeProjectForTest( xyz );
		double worst = 0.0, worstBound = 0.0;
		int used3 = 0;
		bool fine = got.size() == xyz.size();
		bool flatX = true;
		for( size_t p = 0; p < xyz.size() / 3 && fine; ++p )
		{
			const double q[ 3 ] = { xyz[ p * 3 ], xyz[ p * 3 + 1 ], xyz[ p * 3 + 2 ] };
			double nx, ny, depth;
			camera::Project( want, q, nx, ny, depth );
			if( depth < 0.05 )
				continue;
			++used3;
			//The shader's float arithmetic: the inputs rounded (2^-24 each),
			//some ten operations; 32 half-ULPs of the terms' magnitude.
			const double terms = v.flat ? std::fabs( nx ) + std::fabs( ny ) + 2.0
			                            : ( std::fabs( q[ 0 ] - want.position[ 0 ] ) + std::fabs( q[ 1 ] - want.position[ 1 ] )
			                                + std::fabs( q[ 2 ] - want.position[ 2 ] ) ) / ( depth * want.tanHalf ) + std::fabs( nx ) + std::fabs( ny );
			const double bound = 32.0 * kU * terms;
			const double e     = std::max( std::fabs( got[ p * 3 ] - nx ), std::fabs( got[ p * 3 + 1 ] - ny ) );
			fine               = within( e, bound );
			if( e > worst )
			{
				worst      = e;
				worstBound = bound;
			}
			if( v.flat && got[ p * 3 ] != got[ ( p / 35 ) * 35 * 3 ] )
				flatX = false;
		}
		Check( fine && flatX && used3 > 100,
		       fmt( "%s: %d points, worst %.2e ndc (its bound %.2e)%s", v.flat ? "Flat" : fmt( "Tilt %.0f, FOV %.0f, Cam Height %.2f", v.tilt, v.fov, v.height ).c_str(),
		            used3, worst, worstBound, v.flat ? ", x the same at every depth and height" : "" ) );
	}

	//A spike: Detail point 32 of 64 at full height in the newest ridge, a
	//thin line, no fill. Its apex is drawn where Camera.h projects it.
	for( const auto& raster : kRasters )
	{
		Rig rig( false );
		rig.Init( raster.first, raster.second );
		rig.SetFlags( perturb.flags );
		rig.Quiet();
		rig.Set( PT_RIDGES, ParamFromRidges( 16 ) );
		rig.Set( PT_DETAIL, ParamFromDetail( 64 ) );
		rig.Set( PT_LOW, ParamFromLow( 20.0 ) );
		rig.Set( PT_HIGH, ParamFromHigh( 20000.0 ) );
		rig.Set( PT_FILL, 0.0f );
		rig.Set( PT_LINE_WIDTH, ParamFromLineWidth( 1080.0 / raster.second ) );//1 px
		rig.Set( PT_FREEZE, 1.0f );
		rig.Render( 2 );
		const int points = DetailFromParam( rig.plugin.GetById( PT_DETAIL ) );
		const double u   = 32.0 / ( points - 1 );
		const double g   = spectrum::GridPoint( 20.0 ) + u * ( spectrum::GridPoint( 20000.0 ) - spectrum::GridPoint( 20.0 ) );
		std::vector< float > powers( static_cast< size_t >( kRows ) * spectrum::kGrid, 0.0f );
		const int row = rowOfRidge( rig.plugin.LastFrame().head, 0 );
		for( int k : { static_cast< int >( std::floor( g ) ), static_cast< int >( std::floor( g ) ) + 1 } )
			powers[ static_cast< size_t >( row ) * spectrum::kGrid + k ] = 1.0f;//0 dB
		rig.plugin.LoadHistoryForTest( powers );
		rig.plugin.SetTestRidgesForTest( 0, kNoTestRidge );//ridge 0 red, the rest black
		rig.Render( 1 );
		const FrameState& f  = rig.plugin.LastFrame();
		const double spacing = camera::kDepth / RidgesFromParam( rig.plugin.GetById( PT_RIDGES ) );
		const double apex[ 3 ] = { camera::kWidth * ( u - 0.5 ), camera::kMaxHeight, f.phase * spacing };
		double nx, ny, depth;
		camera::Project( f.camera, apex, nx, ny, depth );
		const double px = ( nx * 0.5 + 0.5 ) * raster.first, py = ( ny * 0.5 + 0.5 ) * raster.second;
		const Floats out = rig.Output();
		int top = -1, topX = -1;
		for( int y = raster.second - 1; y >= 0 && top < 0; --y )
			for( int x = 0; x < raster.first; ++x )
				if( out[ ( static_cast< size_t >( y ) * raster.first + x ) * 4 ] > 0.5f )
				{
					top  = y;
					topX = x;
					break;
				}
		//The topmost pixel lit past half is within half a line of the apex
		//(the stroke's edge) and a pixel of rounding.
		const double dy = std::fabs( top + 0.5 - py ), dx = std::fabs( topX + 0.5 - px );
		Check( top >= 0 && within( dy, 1.5 ) && within( dx, 1.5 ),
		       fmt( "%dx%d: the spike's apex projects to (%.2f, %.2f) px; the topmost lit pixel is (%d, %d): %.2f, %.2f px off (bound 1.5)",
		            raster.first, raster.second, px, py, topX, top, dx, dy ) );
	}
	return 0;
}

//---------------------------------------------------------------------------
// --state: the host's GL state comes back as it went in; a resize mid-run
// keeps the history.
//---------------------------------------------------------------------------
int runState( const Perturb& )
{
	std::printf( "\n=== state: the host's GL state comes back as it went in\n" );
	for( bool over : { false, true } )
	{
		Rig rig( over );
		rig.Init( 320, 180 );
		rig.Set( PT_GLOW, 0.5f );
		rig.Set( PT_GRAIN, 0.5f );
		rig.feeder.left = musicAt;
		GLuint vao = 0, dummy = 0;
		glGenVertexArrays( 1, &vao );
		glBindVertexArray( vao );
		glGenTextures( 1, &dummy );
		bool same = true;
		for( int i = 0; i < 3; ++i )
		{
			glActiveTexture( GL_TEXTURE0 + 5 );
			glBindTexture( GL_TEXTURE_2D, dummy );
			glActiveTexture( GL_TEXTURE0 );
			glBindTexture( GL_TEXTURE_2D, 0 );
			glClearColor( 0.1f, 0.2f, 0.3f, 0.4f );
			glBlendColor( 0.5f, 0.25f, 0.125f, 1.0f );
			glEnable( GL_BLEND );
			glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
			glPixelStorei( GL_UNPACK_ALIGNMENT, 1 );
			rig.plugin.SetTime( rig.frame / 60.0 );
			rig.feeder.Frame( rig.plugin, rig.frame, 60.0 );
			++rig.frame;
			glBindFramebuffer( GL_FRAMEBUFFER, rig.outputFBO );
			glViewport( 0, 0, 320, 180 );
			rig.plugin.ProcessOpenGL( &rig.process );
			GLint viewport[ 4 ], program, active, fbo, va, units[ 5 ], src, dst, unit5, unpack;
			GLfloat clear[ 4 ], blendColour[ 4 ];
			glGetIntegerv( GL_VIEWPORT, viewport );
			glGetIntegerv( GL_CURRENT_PROGRAM, &program );
			glGetIntegerv( GL_ACTIVE_TEXTURE, &active );
			glGetIntegerv( GL_FRAMEBUFFER_BINDING, &fbo );
			glGetIntegerv( GL_VERTEX_ARRAY_BINDING, &va );
			glGetFloatv( GL_COLOR_CLEAR_VALUE, clear );
			glGetFloatv( GL_BLEND_COLOR, blendColour );
			glGetIntegerv( GL_BLEND_SRC_RGB, &src );
			glGetIntegerv( GL_BLEND_DST_RGB, &dst );
			glGetIntegerv( GL_UNPACK_ALIGNMENT, &unpack );
			bool empty = true;
			for( int u = 0; u < 5; ++u )
			{
				glActiveTexture( GL_TEXTURE0 + u );
				glGetIntegerv( GL_TEXTURE_BINDING_2D, &units[ u ] );
				empty = empty && units[ u ] == 0;
			}
			glActiveTexture( GL_TEXTURE5 );
			glGetIntegerv( GL_TEXTURE_BINDING_2D, &unit5 );
			glActiveTexture( GL_TEXTURE0 );
			same = same && viewport[ 2 ] == 320 && viewport[ 3 ] == 180 && program == 0 && active == GL_TEXTURE0
			       && fbo == static_cast< GLint >( rig.outputFBO ) && va == static_cast< GLint >( vao ) && clear[ 2 ] == 0.3f
			       && blendColour[ 1 ] == 0.25f && glIsEnabled( GL_BLEND ) && src == GL_SRC_ALPHA && dst == GL_ONE_MINUS_SRC_ALPHA && empty
			       && unit5 == static_cast< GLint >( dummy ) && unpack == 1 && glGetError() == GL_NO_ERROR;
		}
		glPixelStorei( GL_UNPACK_ALIGNMENT, 4 );
		Check( same, fmt( "%s, 3 frames with Glow and Grain: viewport, program, framebuffer, vertex array, clear and blend colours, blend, "
		                  "unpack alignment, units 0-4 empty, unit 5 untouched, no GL error",
		                  over ? "Over" : "source" ) );
		glBindVertexArray( 0 );
		glDeleteVertexArrays( 1, &vao );
		glDeleteTextures( 1, &dummy );
	}

	//A resize mid-run redraws the same terrain: the history is not the raster's.
	{
		Rig rig( false );
		rig.Init( 640, 360 );
		rig.feeder.left = musicAt;
		rig.RenderSeconds( 1.0 );
		const std::vector< float > before = rig.plugin.RawHistoryForTest();
		const long long slices            = rig.plugin.LastFrame().sliceIndex;
		rig.Resize( 320, 180 );
		rig.Set( PT_FREEZE, 1.0f );
		rig.Render( 1 );
		Check( rig.plugin.RawHistoryForTest() == before && rig.plugin.LastFrame().sliceIndex == slices && rig.plugin.LastFrame().width == 320,
		       fmt( "640x360 to 320x180 mid-run (frozen across it): the %lld ridges taken and the history unchanged", slices ) );
	}
	return 0;
}
