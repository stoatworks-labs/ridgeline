#include "Ridgeline.h"

/**
    The source: sound drawn as a landscape of ridges.

    Listed directly in the RidgelineSource target, not in ridgeline_core: both
    plugins share the class and not the `CFFGLPluginInfo` below, and putting
    either registration in the shared library would register both plugins
    into both bundles. The core is an OBJECT library because this registers
    itself from a file-scope constructor nothing references (CMakeLists.txt).

    `SW Ridgeline` is twelve characters; the FFGL name field is char[ 16 ] and
    not null-terminated. `oxbow probe` reads it back the way a host does.
*/
namespace
{
class RidgelineSource : public ridgeline::RidgelinePlugin
{
public:
	RidgelineSource() :
		RidgelinePlugin( false )
	{
	}
};
} // namespace

static CFFGLPluginInfo PluginInfo(
	PluginFactory< RidgelineSource >,// Create method
	"RJ01",                          // Plugin unique ID of maximum length 4
	"SW Ridgeline",                  // Plugin name
	2,                               // API major version number
	1,                               // API minor version number
	0,                               // Plugin major version number
	1,                               // Plugin minor version number
	FF_SOURCE,                       // Plugin type
	"An audio waterfall drawn as a landscape: every slice of time (0.05 s by default) becomes one ridge, the "
	"log-frequency spectrum from Low to High (30 Hz to 12 kHz), and the ridges recede into the distance, the "
	"near hiding the far.\n\n"
	"The sound is a capture device (Audio Input) or Resolume's FFT (None, the default). 96 ridges by default, "
	"seen from 25 degrees above; Tilt at its top is the flat stacked plot. Slice Sync puts a ridge on each "
	"beat division instead; Freeze holds the terrain.",
	"Ridgeline FFGL source"          // About
);

extern "C" const char* RidgelineSourceBuildStamp()
{
	return "ridgeline " RIDGELINE_VERSION " source, built " __DATE__ " " __TIME__;
}
