#pragma once

#include "Audio.h"
#include "Camera.h"
#include "Controls.h"
#include "PassBuffer.h"
#include "Spectrum.h"

#include <FFGLSDK.h>

// After FFGLSDK.h, which is where FFUInt32 comes from.
#include "StoatworksAboutParams.h"

#include <atomic>
#include <deque>
#include <utility>
#include <cstdint>
#include <string>
#include <vector>

namespace ridgeline
{
/// The history's rows: kMaxRidges finished ridges and the one being taken.
constexpr int kRows = kMaxRidges + 1;
/// No ridge: the harness's two-ridge colouring is off.
constexpr int kNoTestRidge = -100;

/// What a frame did, for the harness and the log.
struct FrameState
{
	int width = 0, height = 0;
	long long sliceIndex = 0;  ///< slices finished since InitGL
	int closedThisFrame  = 0;
	double progress      = 0.0;///< slices elapsed, as a real number
	double phase         = 0.0;///< the elapsed fraction of the slice being taken
	double sliceSeconds  = 0.0;///< the slice's length now
	int head             = 0;  ///< the row of the ridge being taken
	bool fromDevice      = false;
	int hopsThisFrame    = 0;
	int tapSamples       = 0;
	double sway          = 0.0;///< the camera's x
	camera::Setup camera;
};

/// Test flags (harness only). Each makes the plugin wrong on purpose: the
/// --negative models.
enum TestFlag : int
{
	kTestPerFrameClock = 1,   ///< every frame taken as 1/60 s: slices by frame count
	kTestLinearAxis    = 2,   ///< points spaced linearly in Hz, not in log frequency
	kTestLastHop       = 4,   ///< a ridge is its slice's last analysis frame, not their mean
	kTestFrontToBack   = 8,   ///< ridges drawn front to back: the near ones under the far
	kTestWrongLaw      = 16,  ///< every FFT Law read as Linear Mag
	kTestNoiseFloor    = 32,  ///< a dither of 1e-10 added to every power (silence is not the floor)
	kTestClipFiltered  = 64,  ///< the Over: the scan row read filtered, between texels
	kTestClipLive      = 128, ///< the Over: every ridge reads the row being taken NOW
	kTestFreezeScrolls = 256, ///< Freeze stops the slices but not the scroll
	kTestSyncOwnClock  = 512, ///< Slice Sync on its own 120 BPM, deaf to the host's tempo
};

/**
    The plugin: the source (`isEffect` false), the audio spectrum drawn as a
    landscape; and the Over (`isEffect` true), the same terrain over a clip,
    whose rows can be the signal. One class, two registrations; see
    SourcePlugin.cpp and EffectPlugin.cpp.

    Host indices are NOT ParamIds: each plugin declares its own dense list,
    `HostOrder( isEffect )`. The host-facing calls translate; everything
    inside works in ParamIds.

    Time is the host's, frame to frame in double. Every rate is per second of
    it: the slices, the scroll, the sway, the fade. A ridge is the mean of
    every analysis frame inside its slice.
*/
class RidgelinePlugin : public CFFGLPlugin
{
public:
	explicit RidgelinePlugin( bool isEffect );
	~RidgelinePlugin() override = default;

	FFResult InitGL( const FFGLViewportStruct* viewport ) override;
	FFResult ProcessOpenGL( ProcessOpenGLStruct* input ) override;
	FFResult DeInitGL() override;

	FFResult SetFloatParameter( unsigned int index, float value ) override;
	float GetFloatParameter( unsigned int index ) override;
	char* GetTextParameter( unsigned int index ) override;
	/// The base class's stub fails, and a failed default deletes the instance
	/// -- so without this no real host can load the plugin.
	FFResult SetTextParameter( unsigned int index, const char* value ) override;
	char* GetParameterDisplay( unsigned int index ) override;
	FFResult SetTime( double time ) override;
	void SetBeatInfo( float bpm, float barPhase ) override;
	/// The host's audio engine rate: the axis of its FFT buffer. Arena sends 48000.
	void SetSampleRate( unsigned int rate ) override;

	bool IsEffect() const
	{
		return isEffect;
	}
	unsigned int ParamCount() const
	{
		return static_cast< unsigned int >( hostOrder.size() );
	}
	int HostIndexOf( unsigned int id ) const
	{
		return id < PT_COUNT_ALL ? idToHost[ id ] : -1;
	}
	void SetById( unsigned int id, float value );
	float GetById( unsigned int id ) const
	{
		return id < PT_COUNT_ALL ? params[ id ] : 0.0f;
	}

	//-------------------------------------------------------------------
	// For the harness. Nothing in the plugin's own operation calls these.
	//-------------------------------------------------------------------
	void SetClockScaleForTest( double scale )
	{
		clockScale = scale;
	}
	void SetTestFlagsForTest( int flags )
	{
		testFlags = flags;
	}
	/// Colour by the harness's two ridges (red A, green B, the rest black).
	void SetTestRidgesForTest( int a, int b )
	{
		testRidgeA = a;
		testRidgeB = b;
	}
	/// The host's FFT buffer, as Resolume writes it before a frame.
	void SetHostBinsForTest( const float* bins, int count );
	AudioInput& AudioForTest()
	{
		return audio;
	}
	/// The history, raw (as taken) and as uploaded (smoothed): kRows rows of
	/// kGrid, row r at r * kGrid. Ridge i is row ( head - 1 - i ) mod kRows.
	const std::vector< float >& RawHistoryForTest() const
	{
		return raw;
	}
	const std::vector< float >& HistoryForTest() const
	{
		return smoothed;
	}
	/// Load a history (kRows x kGrid powers) and make it the uploaded one.
	void LoadHistoryForTest( const std::vector< float >& powers );
	/// The Over's ClipHist as the GPU holds it: kRows x kGrid x ( r, g, b, luma ).
	std::vector< float > ReadClipHistoryForTest();
	/// What the terrain draws: ( height, r, g, b ) for point j of ridge i at
	/// ( j + ( i + 1 ) * Points ) * 4, i from -1 (the live one) to Ridges - 1.
	std::vector< float > ProbeRidgesForTest();
	/// The GLSL projection of world points (xyz each): ( ndc x, ndc y, depth ) each.
	std::vector< float > ProbeProjectForTest( const std::vector< float >& xyz );
	const FrameState& LastFrame() const
	{
		return frameState;
	}

private:
	void UpdateClock();
	void Advance( double dt, bool device );
	void Accumulate( const float* power, double weight );
	void CloseSlice();
	/// Close every slice that ends at or before this position.
	void CloseTo( double position );
	/// The terrain's position (slices) at a clock time, from the record.
	double PositionAt( double t ) const;
	void UploadHistory();
	bool EnsureTargets( int width, int height );
	void ReleaseLayer();
	int GroundMode() const;
	void SetTerrainUniforms( ffglex::FFGLShader& s, int width, int height );
	void ScanRows( const FFGLTextureStruct* input, int first, int count );
	std::vector< float > RunProbe( int mode, int w, int h );

	const bool isEffect;
	const std::vector< unsigned int >& hostOrder;
	int idToHost[ PT_COUNT_ALL ];
	float params[ PT_COUNT_ALL ] = {};
	std::string displayValue;

	ffglex::FFGLShader groundShader, terrainShader, blurShader, compositeShader, scanShader, probeShader;
	ffglex::FFGLScreenQuad quad;
	GLuint emptyVao = 0;
	//The layer: two colour attachments (the picture, the lines' light), one
	//framebuffer, allocated here rather than through PassBuffer (which has one).
	GLuint layerFbo = 0, layerPicture = 0, layerLines = 0;
	int layerW = 0, layerH = 0;
	PassBuffer audioHist, clipHist, glowTmp, glow, probeOut, probePoints;
	bool historyUploaded = false;

	//-- Audio and the history (CPU) ------------------------------------------
	AudioInput audio;
	spectrum::Analyser analyser;
	spectrum::AnalysisFaults faults;
	uint32_t analysedGeneration = 0xffffffffu;
	int analysedRate            = 0;
	std::vector< float > tapSamples;
	std::vector< spectrum::Hop > hops;
	std::vector< float > hostPower;
	std::vector< float > raw, smoothed;///< kRows x kGrid
	std::vector< char > dirtyRows;
	bool allDirty = true;
	double smoothedSigma = -1.0;
	std::vector< double > sum;
	double weight = 0.0;
	std::vector< float > lastAnalysis;
	int head             = 0;
	long long sliceIndex = 0;  ///< the slice being taken (slices closed so far)
	double progress      = 0.0;///< slices elapsed on the clock
	double displayed     = 0.0;///< slices elapsed on the terrain: progress, behind by the analysis's latency
	double clockTime     = 0.0;///< seconds, the sum of the frames' steps
	std::deque< std::pair< double, double > > record;///< ( clockTime, progress ), the last two seconds
	std::vector< std::pair< double, std::vector< float > > > pending;///< hops waiting for the terrain: ( their time, powers )
	bool lastSyncValid   = false;
	double lastPeriod    = 0.0;
	double syncOffset    = 0.0;
	double swayPhase     = 0.0;
	bool rescanHeld      = false;
	std::atomic< unsigned int > hostRate { 0 };
	float bins[ kHostBins ] = {};
	int binCount            = 0;
	bool testBins           = false;

	//The host's tempo: its bars counted from the bar phase wrapping.
	bool beatSeen       = false;
	float hostBpm       = 120.0f;
	double lastBarPhase = -1.0;
	double barsCounted  = 0.0;
	double hostBarPhase = 0.0;
	double ownBeats     = 0.0;

	//Time. Resolume sends milliseconds, harnesses seconds: voted on.
	double hostTime = -1.0, lastRawTime = -1.0, lastWallTime = -1.0, wallStart = -1.0;
	double clockScale = 0.0;
	int secondsVotes = 0, millisVotes = 0;
	double now = 0.0, lastNow = -1.0;
	bool settledJump = false;

	FrameState frameState;
	int testFlags  = 0;
	int testRidgeA = kNoTestRidge, testRidgeB = kNoTestRidge;
};

} // namespace ridgeline
