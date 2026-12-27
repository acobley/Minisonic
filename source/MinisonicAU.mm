//------------------------------------------------------------------------
// Minisonic - the Audio Unit wrapper, with a working AudioUnitReset
//
// Steinberg's AUWrapper does not override Reset, so a host's AudioUnitReset
// (which hosts send before a render, or when the transport jumps) never
// reached the plug-in: the filter, the envelopes and the smoothers kept what
// they held, and the next render began with a couple of milliseconds of the
// last one - a click, at up to the level the last pass stopped at. (Found in
// REAPER, 27 Dec 2026; the VST3 is fine.) Render asks the
// processor through IMinisonicReset, not setProcessing: see that header.
//
// The SDK is not ours to edit (external/ is not in git), so this INCLUDES
// auwrapper.mm, adds a subclass, and CMakeLists.txt builds this file in
// place of it. au-info.plist's factoryFunction names the factory below.
//------------------------------------------------------------------------

#include "public.sdk/source/vst/auwrapper/auwrapper.mm"

#include "IMinisonicReset.h"

#include <atomic>

namespace Minisonic {

DEF_CLASS_IID (IMinisonicReset)

class MinisonicAU : public Steinberg::Vst::AUWrapper
{
public:
	using AUWrapper::AUWrapper;

	/** Only a note that it was asked for: Reset may come on any thread, and
	    Render may be running. The next Render does it. */
	OSStatus Reset (AudioUnitScope scope, AudioUnitElement element) override
	{
		if (scope == kAudioUnitScope_Global)
			mResetWanted.store (true);
		return AUWrapper::Reset (scope, element);
	}

	ComponentResult Render (AudioUnitRenderActionFlags& flags, const AudioTimeStamp& time, UInt32 frames) override
	{
		if (mResetWanted.exchange (false) && audioProcessor != nullptr)
		{
			if (Steinberg::FUnknownPtr<IMinisonicReset> reset { audioProcessor })
				reset->resetSound ();
		}
		return AUWrapper::Render (flags, time, frames);
	}

private:
	std::atomic<bool> mResetWanted { false };
};

} // namespace Minisonic

extern "C" {
void* MinisonicAUFactory (const AudioComponentDescription* inDesc);
__attribute__ ((visibility ("default"))) void* MinisonicAUFactory (const AudioComponentDescription* inDesc)
{
	return Steinberg::Vst::AUFactory<Minisonic::MinisonicAU>::Factory (inDesc);
}
}
