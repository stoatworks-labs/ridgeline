//---------------------------------------------------------------------------
// A rig: the real plugin, a float input (the Over's), a float output, at one
// size, on a synthetic clock in seconds at `fps`, with its audio fed through
// earshot's feed() or written into Resolume's FFT buffer.
//---------------------------------------------------------------------------
struct Rig
{
	RidgelinePlugin plugin;
	int width = 0, height = 0;
	GLuint inputTexture = 0, outputTexture = 0, outputFBO = 0;
	int frame   = 0;
	double fps  = 60.0;
	double bpm  = 0.0;///< feed a transport at this tempo (0: none)
	Feeder feeder;
	/// Resolume's FFT buffer for a frame, when set (the host path).
	std::function< std::vector< float >( int ) > hostBins;
	/// The Over's clip as a function of the frame, when set.
	std::function< Floats( int ) > clip;
	/// Called before each frame (after the time is set).
	std::function< void( int ) > beforeFrame;

	ProcessOpenGLStruct process    = {};
	FFGLTextureStruct inputStruct  = {};
	FFGLTextureStruct* inputs[ 1 ] = { nullptr };

	explicit Rig( bool over ) :
		plugin( over )
	{
	}
	~Rig()
	{
		plugin.DeInitGL();
		release();
		if( inputTexture )
			glDeleteTextures( 1, &inputTexture );
	}

	void release()
	{
		if( outputFBO )
			glDeleteFramebuffers( 1, &outputFBO );
		if( outputTexture )
			glDeleteTextures( 1, &outputTexture );
		outputFBO = outputTexture = 0;
	}

	bool allocate( int w, int h )
	{
		release();
		width         = w;
		height        = h;
		outputTexture = makeTexture( width, height, nullptr );
		glGenFramebuffers( 1, &outputFBO );
		glBindFramebuffer( GL_FRAMEBUFFER, outputFBO );
		glFramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outputTexture, 0 );
		process.HostFBO = outputFBO;
		return glCheckFramebufferStatus( GL_FRAMEBUFFER ) == GL_FRAMEBUFFER_COMPLETE;
	}

	bool Init( int w, int h, const Floats* picture = nullptr )
	{
		FFGLViewportStruct viewport = {};
		viewport.width              = static_cast< FFUInt32 >( w );
		viewport.height             = static_cast< FFUInt32 >( h );
		if( plugin.InitGL( &viewport ) != FF_SUCCESS )
		{
			std::fprintf( stderr, "InitGL failed -- see the diagnostics log for which shader\n" );
			return false;
		}
		plugin.SetClockScaleForTest( 1.0 );
		if( !allocate( w, h ) )
			return false;
		if( plugin.IsEffect() )
			SetInput( picture ? *picture : portrait( w, h ), w, h );
		return true;
	}

	/// The raster changes mid-run (the host resized the layer).
	bool Resize( int w, int h )
	{
		if( !allocate( w, h ) )
			return false;
		if( plugin.IsEffect() )
			SetInput( portrait( w, h ), w, h );
		return true;
	}

	void SetInput( const Floats& picture, int w, int h )
	{
		if( inputTexture )
			glDeleteTextures( 1, &inputTexture );
		inputTexture      = makeTexture( w, h, picture.data() );
		inputStruct.Width = inputStruct.HardwareWidth = static_cast< FFUInt32 >( w );
		inputStruct.Height = inputStruct.HardwareHeight = static_cast< FFUInt32 >( h );
		inputStruct.Handle                              = inputTexture;
		inputs[ 0 ]                                     = &inputStruct;
		process.numInputTextures                        = 1;
		process.inputTextures                           = inputs;
	}

	/// A new picture into the Over's input texture, same size.
	void Upload( const Floats& picture )
	{
		glBindTexture( GL_TEXTURE_2D, inputTexture );
		glTexSubImage2D( GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_FLOAT, picture.data() );
		glBindTexture( GL_TEXTURE_2D, 0 );
	}

	void Set( unsigned int id, float value )
	{
		plugin.SetById( id, value );
	}
	void SetFlags( int flags )
	{
		plugin.SetTestFlagsForTest( flags );
	}

	/// What most checks start from: no glow, grain, sway, fade or smoothing;
	/// Fill 1, Colour By Line on Black, Gain 0, Floor -80 dB, Height 1;
	/// the Over on the sound (Signal Audio) and Terrain Only at Mix 1.
	void Quiet()
	{
		Set( PT_GLOW, 0.0f );
		Set( PT_GRAIN, 0.0f );
		Set( PT_SWAY, 0.0f );
		Set( PT_FADE, 0.0f );
		Set( PT_SMOOTH, 0.0f );
		Set( PT_FILL, 1.0f );
		Set( PT_HUE, 0.0f );
		Set( PT_GAIN, ParamFromGain( 0.0 ) );
		Set( PT_FLOOR, ParamFromFloor( -80.0 ) );
		Set( PT_HEIGHT, 1.0f );
		Set( PT_COLOUR_BY, static_cast< float >( ColourBy::Line ) );
		Set( PT_BACKGROUND, static_cast< float >( Background::Black ) );
		Set( PT_SIGNAL, static_cast< float >( Signal::Audio ) );
		Set( PT_COMPOSITE, static_cast< float >( Composite::TerrainOnly ) );
		Set( PT_MIX, 1.0f );
	}

	bool Render( int frames = 1 )
	{
		for( int i = 0; i < frames; ++i )
		{
			const double seconds = static_cast< double >( frame ) / fps;
			plugin.SetTime( seconds );
			if( bpm > 0.0 )
			{
				//The bar phase from integers, so a bar that lands on a frame
				//lands on it exactly (phase 0, not 0.99999).
				const long long num = static_cast< long long >( frame ) * static_cast< long long >( std::llround( bpm * 1000.0 ) );
				const long long den = static_cast< long long >( std::llround( fps * 240.0 * 1000.0 ) );
				const double phase  = static_cast< double >( num % den ) / static_cast< double >( den );
				plugin.SetBeatInfo( static_cast< float >( bpm ), static_cast< float >( phase ) );
			}
			if( beforeFrame )
				beforeFrame( frame );
			feeder.Frame( plugin, frame, fps );
			if( hostBins )
			{
				const std::vector< float > b = hostBins( frame );
				plugin.SetHostBinsForTest( b.data(), static_cast< int >( b.size() ) );
			}
			if( clip && plugin.IsEffect() )
				Upload( clip( frame ) );
			++frame;
			glBindFramebuffer( GL_FRAMEBUFFER, outputFBO );
			glViewport( 0, 0, width, height );
			glClearColor( 0.0f, 0.0f, 0.0f, 0.0f );
			glClear( GL_COLOR_BUFFER_BIT );
			if( plugin.ProcessOpenGL( &process ) != FF_SUCCESS )
			{
				std::fprintf( stderr, "ProcessOpenGL failed\n" );
				return false;
			}
		}
		return true;
	}
	/// Render for this many seconds of the rig's clock.
	bool RenderSeconds( double seconds )
	{
		return Render( static_cast< int >( std::llround( seconds * fps ) ) );
	}

	Floats Output() const
	{
		Floats pixels( static_cast< size_t >( width ) * height * 4 );
		glBindFramebuffer( GL_FRAMEBUFFER, outputFBO );
		glPixelStorei( GL_PACK_ALIGNMENT, 1 );
		glReadPixels( 0, 0, width, height, GL_RGBA, GL_FLOAT, pixels.data() );
		return pixels;
	}
};

//---------------------------------------------------------------------------
// The terrain's sums, in double, from the plugin's own state.
//---------------------------------------------------------------------------
/// The ring's row of ridge i (-1: the one being taken), as the shader finds it.
int rowOfRidge( int head, int ridge )
{
	int r = head - 1 - ridge;
	r %= kRows;
	return r < 0 ? r + kRows : r;
}

/// A level as a height, 0 at Floor and 1 at 0 dB: the shader's levelHeight.
double heightOfPower( double p, double gainDb, double floorDb )
{
	if( !( p > 0.0 ) )
		return 0.0;
	const double db = 10.0 * std::log10( p ) + gainDb;
	return std::clamp( ( db - floorDb ) / ( -floorDb ), 0.0, 1.0 );
}

/// The power that draws at height h (Gain 0).
double powerOfHeight( double h, double floorDb )
{
	return std::pow( 10.0, ( floorDb + h * ( -floorDb ) ) / 10.0 );
}

/// Point j's frequency for Detail points from Low to High.
double pointHz( int j, int points, double low, double high )
{
	return low * std::pow( high / low, static_cast< double >( j ) / ( points - 1 ) );
}

/// The height the terrain should draw at point j of a row of powers: the
/// grid read at the point's place by linear interpolation of height.
double expectedHeight( const float* row, int j, int points, double low, double high, double gainDb, double floorDb )
{
	const double u  = static_cast< double >( j ) / ( points - 1 );
	const double g  = std::clamp( spectrum::GridPoint( low ) + u * ( spectrum::GridPoint( high ) - spectrum::GridPoint( low ) ), 0.0,
	                              static_cast< double >( spectrum::kGrid - 1 ) );
	const int a     = static_cast< int >( std::floor( g ) );
	const int b     = std::min( a + 1, spectrum::kGrid - 1 );
	const double t  = g - a;
	const double ha = heightOfPower( row[ a ], gainDb, floorDb ), hb = heightOfPower( row[ b ], gainDb, floorDb );
	return ha + ( hb - ha ) * t;
}
