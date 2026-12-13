#pragma once

#include "Controls.h"

#include <earshot/earshot.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace earshot::testing
{
class CaptureBackend;
}

/**
    Where the sound comes from: earshot (a snapshot in external/earshot;
    SNAPSHOT says which commit). The wiring is rubens' and marbling's,
    trimmed to what a spectrum needs.

    **A device** (earshot's own capture, opened by its worker thread, never on
    the render thread): the waveform tap at 48 kHz (or the device's rate if it
    is lower), contiguous, every sample once, Channel picking L+R, Left or
    Right. Spectrum.cpp analyses it. More than a second queued (a stalled
    host): the oldest is dropped, as rubens does.

    **Resolume's FFT** (no device chosen, or a chosen one Opening, Missing or
    Failed: earshot's `fallbackWhenDeviceDown`): the 64 bins, read under FFT
    Law at the host's rate (FFGL SetSampleRate; 48 kHz, the measured rate,
    until a host says). Lost against a device: the resolution (375 Hz a bin
    at 48 kHz, so everything under 375 Hz is one bin), the time resolution
    (Arena refreshes the bins about every 43 ms and holds them), Channel and
    the calibration.

    **The device menu** follows spasis, with earshot's rule that a device is
    remembered by name: element 0 "None (host FFT)" = 0, element 1 "System
    default" = deviceKey( kDefaultDevice ), then each device with
    deviceKey( name ), then "(none)" spares (value 0), kInputSlots in all.
    `Select` acts only when the value changes, so the initial state never
    calls selectDevice( "" ) -- which would end a feed() (woofer's wiring).
    RIDGELINE_NO_DEVICES=1 never asks the OS for its devices (verify.sh sets
    it for oxbow).
*/
namespace ridgeline
{

using BackendFactory = std::unique_ptr< earshot::testing::CaptureBackend > ( * )();

struct DeviceSlot
{
	std::string label;///< what the menu shows (30 characters at most)
	std::string name; ///< what selectDevice is given ("" for the host FFT)
	float value;      ///< the element's value: the device key
};

class AudioInput
{
public:
	/// The tap's rate: 48 kHz, earshot's top (a slower device gives its own).
	static constexpr int kTapRate = 48000;

	/// For the harness: every AudioInput constructed afterwards uses this
	/// backend (a scripted device) and lists ITS devices. Never set by the plugin.
	static void SetBackendFactoryForTest( BackendFactory factory );

	AudioInput();
	~AudioInput();

	/// Enumerate again (constructor and Rescan). Never per frame.
	void Refresh();
	const std::vector< DeviceSlot >& Slots() const
	{
		return slots;
	}

	/// The Audio Input value the host stored; acts only when it changes.
	void Select( float value );

	/// The host's audio engine rate (FFGL SetSampleRate), the axis of its FFT
	/// bins. 0, or a rate no engine runs at, keeps the last (48 kHz at first).
	void SetHostRate( unsigned int rate );
	double HostRate() const
	{
		return hostRate > 0 ? static_cast< double >( hostRate ) : 48000.0;
	}

	/// One frame: earshot's update, then every tap sample since the last frame
	/// into `out` (Channel's mix) when the analysis came from a device. Returns
	/// true for a device frame; false means the host's bins are the source.
	bool Pull( double hostSeconds, const float* bins, int binCount, Channel channel, FftLaw law, std::vector< float >& out );
	/// The tap's rate as earshot runs it (the device's, if under 48 kHz).
	int TapRate() const;
	/// Bumps whenever the stream restarts: the analysis starts again.
	uint32_t Generation() const;

	const earshot::Frame& Frame() const;
	earshot::CaptureState State() const;

	//-- Harness ------------------------------------------------------------------
	/// Audio as if from a device, without one: earshot's feed().
	void Feed( const float* interleaved, int frames, int rate, int channels );
	earshot::Engine& Engine()
	{
		return *engine;
	}
	bool menuByIndex = false;///< negative: element values are positions

private:
	std::unique_ptr< earshot::Engine > engine;
	std::vector< DeviceSlot > slots;
	std::map< float, std::string > seen;///< every device key met, and its name
	float applied         = 0.0f;
	bool feeding          = false;
	int appliedLaw        = -1;
	unsigned int hostRate = 0;
	bool hostDirty        = false;
	std::vector< float > left, right;
};

} // namespace ridgeline
