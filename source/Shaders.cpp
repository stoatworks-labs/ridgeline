#include "Shaders.h"

namespace ridgeline::shaders
{
const char* const kVersion = "#version 410 core\n";

const char* const kOverDefine = "#define RIDGELINE_OVER 1\n";

const char* const kQuadVertex = R"(
layout( location = 0 ) in vec4 vPosition;
layout( location = 1 ) in vec2 vUV;
out vec2 uv;
void main()
{
	gl_Position = vPosition;
	uv          = vUV;
}
)";

//===========================================================================
// Integer hashing (the PCG output mix): exact in 32 bits on any GPU, never
// fract( sin( ... ) ). Grain only.
//===========================================================================
const char* const kHash = R"(
uint pcg( uint v )
{
	uint state = v * 747796405u + 2891336453u;
	uint word  = ( ( state >> ( ( state >> 28u ) + 4u ) ) ^ state ) * 277803737u;
	return ( word >> 22u ) ^ word;
}
)";

//===========================================================================
// The ground under the terrain at a pixel: black, paper, a gradient, or (the
// Over, Composite Over) the clip itself. A silhouette is filled with exactly
// this, so it hides what is behind it and shows the ground.
//===========================================================================
const char* const kGround = R"(
uniform int Ground;          //0 black, 1 paper, 2 gradient, 3 the clip
uniform vec3 PaperTone;
uniform vec3 GroundBottom;
uniform vec3 GroundTop;
uniform vec2 Raster;
#ifdef RIDGELINE_OVER
uniform sampler2D ClipIn;
#endif

vec3 groundAt( ivec2 p )
{
	if( Ground == 1 )
		return PaperTone;
	if( Ground == 2 )
		return mix( GroundBottom, GroundTop, ( float( p.y ) + 0.5 ) / Raster.y );
#ifdef RIDGELINE_OVER
	if( Ground == 3 )
		return texelFetch( ClipIn, p, 0 ).rgb;
#endif
	return vec3( 0.0 );
}
)";

//===========================================================================
// The terrain: where a point of a ridge is, how high, what colour, and where
// the camera sees it. Shared by the draw and the harness's probe.
//===========================================================================
const char* const kTerrain = R"(
uniform sampler2D AudioHist; //R32F, 1024 x Rows: a ridge's power a grid point
uniform int Rows;
uniform int Head;            //the row of the ridge being taken
uniform int Ridges;          //finished ridges drawn
uniform int Points;          //Detail
uniform float GridLow;       //the grid points of Low and High
uniform float GridHigh;
uniform float LowHz;
uniform float HighHz;
uniform int LinearAxis;      //the negative: points spaced linearly in Hz
uniform float GainDb;
uniform float FloorDb;
uniform float Rise;          //terrain units at 0 dB (kMaxHeight * Height)
uniform float Phase;         //the elapsed fraction of the slice
uniform float Spacing;       //terrain units between ridges
uniform int Signal;          //0 audio, 1 the clip's row, 2 the larger
uniform int Flat;
uniform vec3 CamPos;
uniform float SinT;
uniform float CosT;
uniform float TanHalf;
uniform float Aspect;
uniform float Sway;
uniform int ColourMode;      //0 line, 1 height, 2 frequency, 3 age, 4 clip, 9 the harness's two ridges
uniform vec3 LineColour;
uniform vec3 RampLow;
uniform vec3 RampMid;
uniform vec3 RampHigh;
uniform mat3 HueTurn;
uniform int TestRidgeA;
uniform int TestRidgeB;
#ifdef RIDGELINE_OVER
uniform sampler2D ClipHist;  //RGBA32F, 1024 x Rows: rgb and luma of the row each ridge read
uniform int ClipLive;        //the negative: every ridge reads the row being taken now
#endif

const int kGridLast    = 1023;
const float kWidth     = 2.0;
const float kDepth     = 3.0;
const float kFrontNdc  = -0.85;
const float kFlatDepth = 1.1;
const float kFlatRise  = 1.3;
const float kFlatWidth = 0.9;
const float kDbPerLog2 = 3.0102999566398120;//10 log10( p ) = this * log2( p )

/// The ring's row of ridge i (-1: the one being taken). GLSL's % is undefined
/// for a negative operand, so through floor.
int rowOf( int ridge )
{
	int r = Head - 1 - ridge;
	return r - Rows * int( floor( float( r ) / float( Rows ) ) );
}

/// A power as a height, 0 at Floor and 1 at 0 dB; exactly 0 for silence.
float levelHeight( float p )
{
	if( !( p > 0.0 ) )
		return 0.0;
	float db = kDbPerLog2 * log2( p ) + GainDb;
	return clamp( ( db - FloorDb ) / ( -FloorDb ), 0.0, 1.0 );
}

/// Point u (0..1 across) of the audio axis, as a grid point: log-spaced Low
/// to High.
float audioGridPoint( float u )
{
	if( LinearAxis != 0 )
		return float( kGridLast ) * log2( mix( LowHz, HighHz, u ) / 20.0 ) / log2( 1000.0 );
	return mix( GridLow, GridHigh, u );
}

float audioHeight( int row, float g )
{
	g       = clamp( g, 0.0, float( kGridLast ) );
	int a   = int( floor( g ) );
	int b   = min( a + 1, kGridLast );
	float t = g - float( a );
	float ha = levelHeight( texelFetch( AudioHist, ivec2( a, row ), 0 ).r );
	float hb = levelHeight( texelFetch( AudioHist, ivec2( b, row ), 0 ).r );
	return t > 0.0 ? mix( ha, hb, t ) : ha;
}

#ifdef RIDGELINE_OVER
int clipRow( int ridge )
{
	return ClipLive != 0 ? Head : rowOf( ridge );
}
float clipHeight( int ridge, float u )
{
	float g = u * float( kGridLast );
	int a   = int( floor( g ) );
	int b   = min( a + 1, kGridLast );
	float t = g - float( a );
	int row = clipRow( ridge );
	float la = texelFetch( ClipHist, ivec2( a, row ), 0 ).a;
	return t > 0.0 ? mix( la, texelFetch( ClipHist, ivec2( b, row ), 0 ).a, t ) : la;
}
vec3 clipColour( int ridge, float u )
{
	int k = int( floor( u * float( kGridLast ) + 0.5 ) );
	return texelFetch( ClipHist, ivec2( k, clipRow( ridge ) ), 0 ).rgb;
}
#endif

/// Height 0..1 of point j of ridge i: the spectrum, the clip's row, or the larger.
float pointHeight( int ridge, int j )
{
	float u = float( j ) / float( Points - 1 );
	float h = 0.0;
	if( Signal != 1 )
		h = audioHeight( rowOf( ridge ), audioGridPoint( u ) );
#ifdef RIDGELINE_OVER
	if( Signal != 0 )
		h = max( h, clipHeight( ridge, u ) );
#endif
	return h;
}

vec3 rampColour( float t )
{
	t = clamp( t, 0.0, 1.0 );
	return t < 0.5 ? mix( RampLow, RampMid, 2.0 * t ) : mix( RampMid, RampHigh, 2.0 * t - 1.0 );
}

vec3 pointColour( int ridge, int j, float h )
{
	float u = float( j ) / float( Points - 1 );
	if( ColourMode == 9 )
		return ridge == TestRidgeA ? vec3( 1.0, 0.0, 0.0 ) : ( ridge == TestRidgeB ? vec3( 0.0, 1.0, 0.0 ) : vec3( 0.0 ) );
#ifdef RIDGELINE_OVER
	if( ColourMode == 4 )
		return clipColour( ridge, u );
#endif
	vec3 c = LineColour;
	if( ColourMode == 1 )
		c = rampColour( h );
	else if( ColourMode == 2 )
		c = rampColour( u );
	else if( ColourMode == 3 )
		c = rampColour( ( float( ridge ) + Phase ) / float( max( Ridges, 1 ) ) );
	return HueTurn * c;
}

/// The world point of ridge i, point j, at height fraction h.
vec3 worldPoint( int ridge, int j, float h )
{
	float u = float( j ) / float( Points - 1 );
	return vec3( kWidth * ( u - 0.5 ), Rise * h, ( float( ridge ) + Phase ) * Spacing );
}

/// ndc x, y and the camera depth (Camera.h).
vec3 project( vec3 p )
{
	if( Flat != 0 )
		return vec3( kFlatWidth * ( p.x - Sway ) / ( 0.5 * kWidth ), kFrontNdc + kFlatDepth * p.z / kDepth + kFlatRise * p.y, 1.0 );
	vec3 d  = p - CamPos;
	float y = d.y * CosT + d.z * SinT;
	float z = -d.y * SinT + d.z * CosT;
	return vec3( d.x / ( z * TanHalf * Aspect ), y / ( z * TanHalf ), z );
}
)";

//===========================================================================
// The terrain's draw: 12 (Points - 1) vertices an instance, the fill's
// triangles then the line's quads; instance 0 is the oldest ridge.
//===========================================================================
const char* const kTerrainVertex = R"(
uniform float LineHalf;      //half the line's width, pixels
uniform float SliceSeconds;
uniform float FadeTau;       //seconds, 0 for none
uniform int BackToFront;     //1: the oldest first (the plugin); 0: the negative

flat out int vKind;          //0 fill, 1 line
flat out vec4 vSeg;          //the line's ends, pixels
flat out vec4 vNeighbours;   //the ends of the segments before and after (pixels)
flat out ivec2 vHas;         //whether there are segments before and after
flat out vec3 vColourA;
flat out vec3 vColourB;
flat out float vVis;

const float kNearest = 1.0e-3;

vec2 toPixels( vec3 s )
{
	return ( s.xy * 0.5 + 0.5 ) * Raster;
}

void main()
{
	int perPart = 6 * ( Points - 1 );
	int id      = gl_VertexID;
	int kind    = 0;
	if( id >= perPart )
	{
		kind = 1;
		id -= perPart;
	}
	int seg    = id / 6;
	int corner = id - 6 * seg;
	int ridge  = BackToFront != 0 ? Ridges - 1 - gl_InstanceID : gl_InstanceID - 1;

	float h0 = pointHeight( ridge, seg );
	float h1 = pointHeight( ridge, seg + 1 );
	vec3 s0  = project( worldPoint( ridge, seg, h0 ) );
	vec3 s1  = project( worldPoint( ridge, seg + 1, h1 ) );
	vKind    = kind;
	vColourA = pointColour( ridge, seg, h0 );
	vColourB = pointColour( ridge, seg + 1, h1 );
	float age = ( float( ridge ) + Phase ) * SliceSeconds;
	vVis      = FadeTau > 0.0 ? min( 1.0, exp( -age / FadeTau ) ) : 1.0;
	if( ridge == Ridges - 1 )
		vVis *= 1.0 - Phase;//the oldest leaves over its last slice
	vec2 p0 = toPixels( s0 ), p1 = toPixels( s1 );
	vSeg    = vec4( p0, p1 );
	vHas    = ivec2( seg > 0 ? 1 : 0, seg + 2 < Points ? 1 : 0 );
	vNeighbours = vec4( p0, p1 );
	if( kind == 1 )
	{
		//The neighbours, so that each pixel is drawn by the one segment of
		//the ridge nearest it: overlapping quads at every joint would add
		//up and dot the line.
		if( vHas.x != 0 )
			vNeighbours.xy = toPixels( project( worldPoint( ridge, seg - 1, pointHeight( ridge, seg - 1 ) ) ) );
		if( vHas.y != 0 )
			vNeighbours.zw = toPixels( project( worldPoint( ridge, seg + 2, pointHeight( ridge, seg + 2 ) ) ) );
	}
	if( s0.z < kNearest || s1.z < kNearest )
	{
		gl_Position = vec4( 2.0, 2.0, 0.0, 1.0 );//behind the camera: dropped
		return;
	}
	vec2 at;
	if( kind == 0 )
	{
		vec2 b0 = toPixels( project( worldPoint( ridge, seg, 0.0 ) ) );
		vec2 b1 = toPixels( project( worldPoint( ridge, seg + 1, 0.0 ) ) );
		if( corner == 0 )
			at = p0;
		else if( corner == 1 || corner == 4 )
			at = p1;
		else if( corner == 2 || corner == 3 )
			at = b0;
		else
			at = b1;
	}
	else
	{
		vec2 d   = p1 - p0;
		float l  = length( d );
		vec2 dir = l > 1.0e-6 ? d / l : vec2( 1.0, 0.0 );
		vec2 n   = vec2( -dir.y, dir.x );
		float e  = LineHalf + 1.0;
		if( corner == 0 )
			at = p0 - e * dir - e * n;
		else if( corner == 1 || corner == 4 )
			at = p1 + e * dir - e * n;
		else if( corner == 2 || corner == 3 )
			at = p0 - e * dir + e * n;
		else
			at = p1 + e * dir + e * n;
	}
	gl_Position = vec4( at / Raster * 2.0 - 1.0, 0.0, 1.0 );
}
)";

const char* const kTerrainFragment = R"(
uniform float Fill;
uniform float LineHalf;

flat in int vKind;
flat in vec4 vSeg;
flat in vec4 vNeighbours;
flat in ivec2 vHas;
flat in vec3 vColourA;
flat in vec3 vColourB;
flat in float vVis;

layout( location = 0 ) out vec4 picture;
layout( location = 1 ) out vec4 lines;

float segmentDistance( vec2 q, vec2 a, vec2 b, out float along )
{
	vec2 ab  = b - a;
	float l2 = dot( ab, ab );
	along    = l2 > 0.0 ? clamp( dot( q - a, ab ) / l2, 0.0, 1.0 ) : 0.0;
	return length( q - ( a + along * ab ) );
}

void main()
{
	ivec2 p   = ivec2( gl_FragCoord.xy );
	vec3 g    = groundAt( p );
	if( vKind == 0 )
	{
		//The silhouette: the ground's own colour, hiding what is behind.
		picture = vec4( g * Fill, Fill );
		lines   = vec4( 0.0, 0.0, 0.0, Fill );
		return;
	}
	vec2 q    = gl_FragCoord.xy;
	float t, unused;
	float d   = segmentDistance( q, vSeg.xy, vSeg.zw, t );
	//The nearest segment owns the pixel; a tie goes to the earlier one.
	if( vHas.x != 0 && segmentDistance( q, vNeighbours.xy, vSeg.xy, unused ) <= d )
		discard;
	if( vHas.y != 0 && segmentDistance( q, vSeg.zw, vNeighbours.zw, unused ) < d )
		discard;
	float cover = clamp( LineHalf + 0.5 - d, 0.0, 1.0 ) * min( 1.0, 2.0 * LineHalf );
	if( cover <= 0.0 )
		discard;
	vec3 c  = mix( vColourA, vColourB, t );
	picture = vec4( mix( g, c, vVis ) * cover, cover );
	//The glow's source: the line's light against the ground (on paper, how
	//much the ink darkens it).
	lines   = vec4( ( Ground == 1 ? max( PaperTone - c, vec3( 0.0 ) ) : c ) * vVis * cover, cover );
}
)";

const char* const kGroundFragment = R"(
layout( location = 0 ) out vec4 picture;
layout( location = 1 ) out vec4 lines;
void main()
{
	picture = vec4( groundAt( ivec2( gl_FragCoord.xy ) ), 1.0 );
	lines   = vec4( 0.0 );
}
)";

//===========================================================================
// A separable Gaussian, Radius taps a side (Glow), between texels.
//===========================================================================
const char* const kBlurFragment = R"(
uniform sampler2D Source;
uniform vec2 Step;
uniform int Radius;
uniform float Sigma;
in vec2 uv;
out vec4 fragColour;
void main()
{
	vec4 sum     = vec4( 0.0 );
	float weight = 0.0;
	for( int i = -Radius; i <= Radius; ++i )
	{
		float w = exp( -0.5 * float( i * i ) / ( Sigma * Sigma ) );
		sum += w * texture( Source, uv + float( i ) * Step );
		weight += w;
	}
	fragColour = sum / weight;
}
)";

//===========================================================================
// Composite: the layer, the glow, the grain; the Over mixes with the clip.
//===========================================================================
const char* const kCompositeFragment = R"(
uniform sampler2D Picture;
uniform sampler2D Glow;
uniform vec2 ViewOrigin;
uniform float GlowAmount;
uniform float Grain;
uniform uint GrainSeed;
#ifdef RIDGELINE_OVER
uniform float MixAmount;
#endif
out vec4 fragColour;

void main()
{
	ivec2 p = ivec2( gl_FragCoord.xy - ViewOrigin );
	vec3 fx = texelFetch( Picture, p, 0 ).rgb;
	if( GlowAmount > 0.0 )
	{
		vec3 g = texture( Glow, ( vec2( p ) + 0.5 ) / Raster ).rgb;
		fx     = Ground == 1 ? fx - 1.5 * GlowAmount * g : fx + 2.0 * GlowAmount * g;
	}
	if( Grain > 0.0 )
	{
		uint index = uint( p.y ) * 65536u + uint( p.x );
		fx += 0.12 * Grain * ( float( pcg( index + pcg( GrainSeed ) ) ) * ( 1.0 / 4294967296.0 ) - 0.5 );
	}
	fx = max( fx, vec3( 0.0 ) );
#ifdef RIDGELINE_OVER
	vec4 clip  = texelFetch( ClipIn, p, 0 );
	fragColour = vec4( ( 1.0 - MixAmount ) * clip.rgb + MixAmount * fx, ( 1.0 - MixAmount ) * clip.a + MixAmount );
#else
	fragColour = vec4( fx, 1.0 );
#endif
}
)";

//===========================================================================
// The Over's scan: column k of 1024 reads pixel round( k (W - 1) / 1023 ) of
// the scan row, texelFetch, exact. Drawn into ClipHist's row Head.
//===========================================================================
const char* const kScanFragment = R"(
uniform sampler2D ClipIn;
uniform ivec2 ClipSize;
uniform int ScanRowGL;
uniform int Filtered;        //the negative: read between texels, filtered
out vec4 fragColour;
void main()
{
	int k   = int( gl_FragCoord.x );
	int col = ( k * ( ClipSize.x - 1 ) + 511 ) / 1023;
	vec4 c;
	if( Filtered != 0 )
		c = texture( ClipIn, ( vec2( float( col ), float( ScanRowGL ) ) + vec2( 0.87, 0.79 ) ) / vec2( ClipSize ) );
	else
		c = texelFetch( ClipIn, ivec2( col, ScanRowGL ), 0 );
	fragColour = vec4( c.rgb, dot( c.rgb, vec3( 0.2126, 0.7152, 0.0722 ) ) );
}
)";

//===========================================================================
// Probe (the harness): ProbeMode 0 draws, at (j, r), point j of ridge r - 1:
// ( height 0..1, colour ); ProbeMode 1 projects the world points of a
// texture: ( ndc x, ndc y, depth ).
//===========================================================================
const char* const kProbeFragment = R"(
uniform int ProbeMode;
uniform sampler2D ProbePoints;
out vec4 fragColour;
void main()
{
	ivec2 p = ivec2( gl_FragCoord.xy );
	if( ProbeMode == 1 )
	{
		fragColour = vec4( project( texelFetch( ProbePoints, p, 0 ).xyz ), 0.0 );
		return;
	}
	int ridge  = p.y - 1;
	float h    = pointHeight( ridge, p.x );
	fragColour = vec4( h, pointColour( ridge, p.x, h ) );
}
)";

std::string Assemble( bool over, std::initializer_list< const char* > pieces )
{
	std::string text = kVersion;
	if( over )
		text += kOverDefine;
	for( const char* piece : pieces )
		text += piece;
	return text;
}

} // namespace ridgeline::shaders
