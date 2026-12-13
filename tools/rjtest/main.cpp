/**
    rjtest -- render Ridgeline offline, and measure what its terrain does.

    It drives the REAL plugin class, through the same ProcessOpenGL a host
    calls, with the shaders the plugin compiles, and feeds it sound through
    earshot's feed() exactly as a capture device would deliver it (or writes
    Resolume's FFT buffer). No device is ever opened. A test that exercises a
    reimplementation tests the reimplementation.

        rjtest --out /tmp/frame.png          the source, the harness's music
        rjtest --over --out /tmp/over.png    the Over, on the harness's portrait
        rjtest --over --clip F.png           the Over on a PNG (8-bit RGB or RGBA)
        rjtest --over --clips DIR            the Over on DIR's PNGs in order, at --clip-fps
        rjtest --wav F | --signal NAME       the sound (default: --signal music)
        rjtest --host-fft                    no device: Resolume's 64 bins of the music
        rjtest --list [--over]               every parameter, kind and default
        rjtest --set "Palette=Ember"         by name; an option by its element's name
        rjtest --warm T                      T seconds before the frame written
        rjtest [--over] --pipe               raw RGBA frames in on stdin, out on stdout
        rjtest [--over] --film N             N frames, raw RGBA on stdout
        rjtest --write-wav F SECONDS         the harness's music as a 16-bit stereo WAV

    The claims:

        --offline    no GL: names, mappings and their inverses, the analysis of
                     one window, the host law, the camera's placement
        --tone       a sine reads 20 log10 A at its frequency from a device, inside
                     the bound derived from the Hann lobe; drawn where it is
        --law        Resolume's bins under each FFT Law: the level, on its bin's span
        --silence    zeros in: every power exactly 0, the picture a terrain of zeros
        --slice      clicks 0.5 s apart are 5 ridges of 0.1 s apart at 60, 118 and
                     144 fps; the scroll is the slice's elapsed fraction
        --average    a ridge is its slice's mean: half a slice of tone is -3.01 dB
        --sync       Slice Sync on the host's beat grid, any fps; its own 120 BPM
        --freeze     Freeze holds the picture bit for bit; released, it moves
        --hidden     a near ridge hides a far one (Fill 1), not with Fill 0
        --camera     the shader's projection is Camera.h's; Flat's x is depth-free;
                     a spike's apex lands where it projects
        --state      the host's GL state comes back; a resize keeps the history
        --mix0       (the Over) Mix 0 is the clip, exactly
        --scan       (the Over) each ridge holds the clip's row as read; a Scan Row
                     change reaches only later ridges
        --paint      (the Over) Colour By Clip is the pixel each point was read from

        --negative   every check above against a wrong model, each must FAIL
        --bench      ms a frame at 720p, 1080p and 4K

    RJTEST_RENDERER=software runs on Apple's software renderer.

    Every part of the harness is tracked in git: main.cpp and the parts/ it includes.
*/

#include "Camera.h"
#include "Controls.h"
#include "Ridgeline.h"
#include "Spectrum.h"

#include "HostFft.h"

#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <zlib.h>

#include <dirent.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <numeric>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace ridgeline;

namespace
{
#include "parts/header.inc"
#include "parts/pictures.inc"
#include "parts/gl.inc"
#include "parts/audio.inc"
#include "parts/rig.inc"
#include "parts/pipe.inc"
#include "parts/analysis.inc"
#include "parts/terrain.inc"
#include "parts/over.inc"
#include "parts/offline.inc"
#include "parts/negative.inc"
#include "parts/bench.inc"

/// Every .png in a directory, sorted by name.
std::vector< std::string > pngsIn( const std::string& dir )
{
	std::vector< std::string > out;
	if( DIR* d = opendir( dir.c_str() ) )
	{
		while( dirent* e = readdir( d ) )
		{
			const std::string name = e->d_name;
			if( name.size() > 4 && name.substr( name.size() - 4 ) == ".png" )
				out.push_back( dir + "/" + name );
		}
		closedir( d );
	}
	std::sort( out.begin(), out.end() );
	return out;
}
} // namespace

int main( int argc, char** argv )
{
	//The harness never asks the OS for its audio devices, let alone opens one:
	//every sound here goes in through earshot's feed().
	setenv( "RIDGELINE_NO_DEVICES", "1", 1 );

	std::string outPath = "/tmp/ridgeline.png";
	std::vector< std::string > settings;
	int width = 1280, height = 720;
	double warm = 6.0, clipFps = 25.0;
	bool over = false, hostFft = false;
	double bpm = 120.0;
	int filmFrames = 0;
	bool sizeGiven = false;
	std::string mode, scriptPath, clipPath, clipsDir, wavPath, signal = "music", writeWavPath;
	double writeWavSeconds = 0.0;

	for( int i = 1; i < argc; ++i )
	{
		const std::string argument = argv[ i ];
		const bool hasNext         = i + 1 < argc;
		auto number                = [ & ]( double& into ) {
            char* end         = nullptr;
            const char* value = argv[ ++i ];
            into              = std::strtod( value, &end );
            if( end == value || *end != '\0' || !std::isfinite( into ) )
            {
                std::fprintf( stderr, "%s wants a number, not '%s'\n", argument.c_str(), value );
                std::exit( 2 );
            }
		};
		if( argument == "--help" || argument == "-h" )
		{
			std::printf( "rjtest -- render Ridgeline offline and measure what its terrain does\n\n"
			             "  --out PATH        render and write a PNG here (default /tmp/ridgeline.png)\n"
			             "  --over            the Over (SW Ridgeline Ovr), on the harness's portrait\n"
			             "  --clip PATH.png   the Over's clip from an 8-bit RGBA or RGB PNG, at its own size\n"
			             "  --clips DIR       the Over's clip: DIR's PNGs in name order, looped, at --clip-fps (default 25)\n"
			             "  --size WxH        render size (default 1280x720)\n"
			             "  --warm T          seconds rendered before the frame written (default 6)\n"
			             "  --wav PATH        the sound, fed through earshot's feed() as if from a device\n"
			             "  --signal NAME     the harness's own sound: music (default), sweep, tone, clicks, band, chords, stereo, silence\n"
			             "  --host-fft        no device: Resolume's 64 bins of the signal, written into the FFT buffer\n"
			             "  --set \"Name=V\"    a parameter by name; an option by number or element name\n"
			             "  --list            every parameter, kind and default, then exit\n"
			             "  --pipe            raw RGBA frames in on stdin, out on stdout (the Over's clip)\n"
			             "  --film N          N frames, raw RGBA on stdout (the Over on its swaying portrait)\n"
			             "  --script PATH     cues for --pipe/--film: 'frame Name value', ramped (options step)\n"
			             "  --bpm N           the transport (default 120; 0 sends none)\n"
			             "  --write-wav PATH SECONDS   the harness's music as a 16-bit stereo WAV at 48 kHz\n\n"
			             "  --offline --tone --law --silence --slice --average --sync --freeze --hidden --camera --state\n"
			             "  --mix0 --scan --paint --negative --bench\n" );
			return 0;
		}
		else if( argument == "--out" && hasNext )
			outPath = argv[ ++i ];
		else if( argument == "--set" && hasNext )
			settings.push_back( argv[ ++i ] );
		else if( argument == "--warm" && hasNext )
		{
			number( warm );
			warm = std::max( 0.0, warm );
		}
		else if( argument == "--clip" && hasNext )
			clipPath = argv[ ++i ];
		else if( argument == "--clips" && hasNext )
			clipsDir = argv[ ++i ];
		else if( argument == "--clip-fps" && hasNext )
			number( clipFps );
		else if( argument == "--wav" && hasNext )
			wavPath = argv[ ++i ];
		else if( argument == "--signal" && hasNext )
			signal = argv[ ++i ];
		else if( argument == "--host-fft" )
			hostFft = true;
		else if( argument == "--over" )
			over = true;
		else if( argument == "--list" )
			mode = "list";
		else if( argument == "--pipe" )
			mode = "pipe";
		else if( argument == "--film" && hasNext )
		{
			mode       = "film";
			filmFrames = std::max( 1, std::atoi( argv[ ++i ] ) );
		}
		else if( argument == "--script" && hasNext )
			scriptPath = argv[ ++i ];
		else if( argument == "--bpm" && hasNext )
			number( bpm );
		else if( argument == "--write-wav" && i + 2 < argc )
		{
			mode         = "write-wav";
			writeWavPath = argv[ ++i ];
			number( writeWavSeconds );
		}
		else if( argument == "--size" && hasNext )
		{
			const std::string value = argv[ ++i ];
			if( std::sscanf( value.c_str(), "%dx%d", &width, &height ) != 2 || width <= 0 || height <= 0 )
			{
				std::fprintf( stderr, "--size wants WxH, not '%s'\n", value.c_str() );
				return 2;
			}
			sizeGiven = true;
		}
		else if( argument.rfind( "--", 0 ) == 0
		         && std::set< std::string > { "offline", "tone", "law", "silence", "slice", "average", "sync", "freeze", "hidden", "camera", "state", "mix0",
		                                      "scan", "paint", "negative", "bench" }
		                .count( argument.substr( 2 ) ) )
			mode = argument.substr( 2 );
		else
		{
			std::fprintf( stderr, "unknown argument '%s' (try --help)\n", argument.c_str() );
			return 2;
		}
	}

	if( mode == "write-wav" )
	{
		if( writeWavSeconds <= 0.0 || !writeWav( writeWavPath, writeWavSeconds, musicAt, musicAt ) )
		{
			std::fprintf( stderr, "could not write %s\n", writeWavPath.c_str() );
			return 1;
		}
		std::printf( "wrote %s -- %.1f s of the harness's music, 48 kHz 16-bit stereo\n", writeWavPath.c_str(), writeWavSeconds );
		return 0;
	}
	if( mode == "offline" )
	{
		runOffline( Perturb {} );
		std::printf( "\n  %s\n", g_failures == 0 ? "PASS" : "FAIL" );
		return g_failures == 0 ? 0 : 1;
	}
	if( mode == "list" )
	{
		RidgelinePlugin plugin( over );
		std::printf( "%-3s %-16s %-9s %s\n", "id", "name", "kind", "default" );
		for( const NamedParameter& p : listParameters( plugin ) )
		{
			std::string extra;
			if( p.type == FF_TYPE_OPTION )
			{
				extra = "  (";
				for( unsigned int e = 0; e < plugin.GetNumParamElements( p.index ); ++e )
					extra += std::string( e ? ", " : "" ) + plugin.GetParamElementName( p.index, e );
				extra += ")";
			}
			const char* display = plugin.GetParameterDisplay( p.index );
			std::printf( "%-3u %-16s %-9s %.4f  %s%s\n", p.index, p.name.c_str(), kindName( p.type ), p.value,
			             display && p.type != FF_TYPE_TEXT ? display : "", extra.c_str() );
		}
		return 0;
	}

	Wav wav;
	if( !wavPath.empty() )
	{
		std::string error;
		if( !readWav( wavPath, wav, error ) )
		{
			std::fprintf( stderr, "--wav: %s\n", error.c_str() );
			return 2;
		}
	}
	std::function< double( double ) > left, right;
	if( !namedSignal( signal, left, right ) )
	{
		std::fprintf( stderr, "--signal: no signal called '%s'\n", signal.c_str() );
		return 2;
	}

	//A reader that hangs up must end --pipe/--film with exit 1 and a message,
	//not SIGPIPE's silent 141: ignored here, the write fails with EPIPE.
	std::signal( SIGPIPE, SIG_IGN );

	CGLContextObj context = createContext();
	if( context == nullptr )
	{
		std::fprintf( stderr, "could not create an OpenGL 4.1 core context\n" );
		return 1;
	}

	int result = 0;
	const Perturb none;
	if( mode == "pipe" || mode == "film" )
		result = runPipe( over, width, height, bpm, scriptPath, mode == "film" ? filmFrames : 0, mode == "pipe", settings,
		                  wavPath.empty() ? nullptr : &wav, signal );
	else if( mode.empty() )
	{
		Floats clip;
		std::vector< Floats > clips;
		//A clip comes in at the size --size names, as a host scales a clip to its
		//layer; without --size the output takes the clip's own size.
		const int wantW = width, wantH = height;
		if( !clipPath.empty() )
		{
			if( !readPng( clipPath, width, height, clip ) )
			{
				std::fprintf( stderr, "--clip: cannot read %s as an 8-bit RGB or RGBA PNG\n", clipPath.c_str() );
				return 2;
			}
			if( sizeGiven )
			{
				clip   = resampleRgba( clip, width, height, wantW, wantH );
				width  = wantW;
				height = wantH;
			}
		}
		if( !clipsDir.empty() )
		{
			for( const std::string& path : pngsIn( clipsDir ) )
			{
				int w = 0, h = 0;
				Floats frame;
				if( !readPng( path, w, h, frame ) || ( !clips.empty() && ( w != width || h != height ) ) )
				{
					std::fprintf( stderr, "--clips: cannot read %s as an 8-bit PNG of the first one's size\n", path.c_str() );
					return 2;
				}
				width  = w;
				height = h;
				clips.push_back( std::move( frame ) );
			}
			if( sizeGiven )
			{
				for( Floats& frame : clips )
					frame = resampleRgba( frame, width, height, wantW, wantH );
				width  = wantW;
				height = wantH;
			}
			if( clips.empty() )
			{
				std::fprintf( stderr, "--clips: no PNG in %s\n", clipsDir.c_str() );
				return 2;
			}
		}
		Rig rig( over );
		if( !rig.Init( width, height, !clips.empty() ? &clips[ 0 ] : clip.empty() ? nullptr : &clip ) )
			result = 1;
		else
		{
			rig.bpm = bpm;
			if( !clips.empty() )
				rig.clip = [ & ]( int f ) -> Floats {
					const size_t at = static_cast< size_t >( std::floor( f / rig.fps * clipFps ) ) % clips.size();
					return clips[ at ];
				};
			if( hostFft )
			{
				std::function< double( double ) > source = left;
				if( !wavPath.empty() )
					source = [ & ]( double t ) {
						const long long i = std::llround( t * wav.rate );
						return i >= 0 && i < static_cast< long long >( wav.left.size() ) ? 0.5 * ( wav.left[ i ] + wav.right[ i ] ) : 0.0;
					};
				rig.hostBins = [ source, &rig ]( int f ) { return hostBinsOf( source, ( f + 1 ) / rig.fps ); };
			}
			else if( !wavPath.empty() )
			{
				rig.feeder.wav  = &wav;
				rig.feeder.rate = wav.rate;
			}
			else
			{
				rig.feeder.left  = left;
				rig.feeder.right = right;
			}
			for( const std::string& setting : settings )
			{
				std::string error;
				if( !applySetting( rig.plugin, setting, error ) )
				{
					std::fprintf( stderr, "--set %s: %s\n", setting.c_str(), error.c_str() );
					return 2;
				}
			}
			if( !rig.RenderSeconds( warm ) || !rig.Render( 1 ) )
				result = 1;
			else if( writePng( outPath, width, height, rig.Output() ) )
				std::printf( "wrote %s -- %s, %dx%d, %.2f s\n", outPath.c_str(), over ? "Over" : "source", width, height, rig.frame / rig.fps );
			else
				result = 1;
		}
	}
	else
	{
		static const std::map< std::string, int ( * )( const Perturb& ) > checks = {
			{ "tone", runTone },     { "law", runLaw },       { "silence", runSilence }, { "slice", runSlice }, { "average", runAverage },
			{ "sync", runSync },     { "freeze", runFreeze }, { "hidden", runHidden },   { "camera", runCamera }, { "state", runState },
			{ "mix0", runMix0 },     { "scan", runScan },     { "paint", runPaint },
		};
		if( checks.count( mode ) )
			checks.at( mode )( none );
		else if( mode == "negative" )
			runNegative();
		else if( mode == "bench" )
			runBench();
		if( mode != "bench" )
			std::printf( "\n  %s\n", g_failures == 0 ? "PASS" : "FAIL" );
		result = g_failures == 0 ? 0 : 1;
	}

	CGLSetCurrentContext( nullptr );
	CGLDestroyContext( context );
	return result;
}
