#include "Ridgeline.h"

/**
    The Over: the same terrain over a clip, whose rows can be the signal. See
    SourcePlugin.cpp for why this registration lives in its own target.

    The spec names it `SW Ridgeline Over`: seventeen characters, one past
    FFGL's sixteen (the name field is char[ 16 ], not null-terminated, so a
    host would show "SW Ridgeline Ove"). It is `SW Ridge Over`, thirteen, as
    coralline's Over is `SW Coral Over`; the bundle keeps the full name,
    Ridgeline Over.bundle.
*/
namespace
{
class RidgelineOver : public ridgeline::RidgelinePlugin
{
public:
	RidgelineOver() :
		RidgelinePlugin( true )
	{
	}
};
} // namespace

static CFFGLPluginInfo PluginInfo(
	PluginFactory< RidgelineOver >,// Create method
	"RJ02",                        // Plugin unique ID of maximum length 4
	"SW Ridge Over",               // Plugin name
	2,                             // API major version number
	1,                             // API minor version number
	0,                             // Plugin major version number
	1,                             // Plugin minor version number
	FF_EFFECT,                     // Plugin type
	"The ridgeline terrain over a clip. By default the clip is the signal: each slice (0.05 s) one row of it "
	"(Scan Row, the middle by default) is read and its luma is the ridge's height, so the clip's history is "
	"drawn as a landscape: white lines on black, Height 0.3, 128 points a ridge. Colour By Clip paints each "
	"ridge in the colours of the row it read.\n\n"
	"Signal Audio draws the sound's spectrum instead, Both the higher of the two. Composite Over lays the "
	"terrain on the clip itself (the silhouettes are the clip); Mix 0 is the clip.",
	"Ridgeline Over FFGL effect"   // About
);

extern "C" const char* RidgelineOverBuildStamp()
{
	return "ridgeline " RIDGELINE_VERSION " Over, built " __DATE__ " " __TIME__;
}
