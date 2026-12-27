//------------------------------------------------------------------------
// Minisonic - the Audio Unit wrapper, with what Steinberg's leaves out:
// a working AudioUnitReset, and preset changes the host can see
//
// Steinberg's AUWrapper does not override Reset, so a host's AudioUnitReset
// (which hosts send before a render, or when the transport jumps) never
// reached the plug-in: the filter, the envelopes and the smoothers kept what
// they held, and the next render began with a couple of milliseconds of the
// last one - a click, at up to the level the last pass stopped at. (Found in
// REAPER, 27 Dec 2026; the VST3 is fine.) Render asks the
// processor through IMinisonicReset, not setProcessing: see that header.
//
// PRESETS. A host can choose one two ways, and the SDK's wrapper lost
// something in each (REAPER and SimpleDaw, 27 Dec 2026):
//   * by setting the Preset PARAMETER: the sound changed, but the controller
//     was never told, so the host and the panel kept the old knobs and cables;
//   * by the PresentPreset PROPERTY: the wrapper sends index / count, ours is
//     index / (count - 1), so Preset read back as another preset's name.
// And in neither was the host told that the other values had moved.
//
// SAVING. The host's changes wait for the next Render, and SaveState asked
// the processor without them (see IMinisonicTold.h). And one still waiting
// when a state was restored was then applied on top of it.
//
// The SDK is not ours to edit (external/ is not in git), so this INCLUDES
// auwrapper.mm, adds a subclass, and CMakeLists.txt builds this file in
// place of it. au-info.plist's factoryFunction names the factory below.
//------------------------------------------------------------------------

#include "public.sdk/source/vst/auwrapper/auwrapper.mm"

#include "IMinisonicReset.h"
#include "IMinisonicTold.h"
#include "MinisonicParams.h"
#include "MinisonicPresets.h"

#include <atomic>
#include <pthread.h>

namespace Minisonic {

DEF_CLASS_IID (IMinisonicReset)
DEF_CLASS_IID (IMinisonicTold)

class MinisonicAU : public Steinberg::Vst::AUWrapper
{
public:
	MinisonicAU (ComponentInstanceRecord* instance) : AUWrapper (instance)
	{
		for (auto& later : mSetSince)
			later.store (kNone);
	}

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

	ComponentResult SetParameter (AudioUnitParameterID id, AudioUnitScope scope, AudioUnitElement element,
	                              AudioUnitParameterValue value, UInt32 offset) override
	{
		const ComponentResult result = AUWrapper::SetParameter (id, scope, element, value, offset);
		if (scope != kAudioUnitScope_Global || editController == nullptr)
			return result;

		if (Steinberg::FUnknownPtr<IMinisonicTold> processor { audioProcessor })
			processor->told (id, value);

		if (id == kProgram)
		{
			// The base takes value * count as the index, so the last is missed.
			if (value >= 1.f && presets != nullptr && numPresets > 0)
			{
				SetAFactoryPresetAsCurrent (presets[numPresets - 1]);
				PropertyChanged (kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0);
				PropertyChanged (kAudioUnitProperty_CurrentPreset, kAudioUnitScope_Global, 0);
			}
			// The controller is the main thread's. Automation comes on the
			// audio thread, and waits for onTimer.
			for (auto& later : mSetSince)
				later.store (kNone);
			if (pthread_main_np ())
			{
				mProgramWanted.store (kNone);
				showProgram (value);
			}
			else
				mProgramWanted.store (value);
		}
		else if (isTableParam (id) && mProgramWanted.load () != kNone)
			mSetSince[id].store (value);   // set after the preset: it must win
		return result;
	}

	ComponentResult RestoreState (CFPropertyListRef data) override
	{
		Steinberg::FUnknownPtr<IMinisonicTold> processor { audioProcessor };
		const bool waiting = processor && processor->anyTold ();
		mProgramWanted.store (kNone);
		for (auto& later : mSetSince)
			later.store (kNone);
		const ComponentResult result = AUWrapper::RestoreState (data);
		// The queue is Render's to empty, so follow what is in it with the
		// restored values: the last of each wins, and the preset goes first.
		if (result == noErr && waiting && editController != nullptr)
		{
			transferParamChanges.addChange (kProgram, editController->getParamNormalized (kProgram), 0);
			for (int i = 0; i < kParamCount; ++i)
				transferParamChanges.addChange (i, editController->getParamNormalized (i), 0);
		}
		return result;
	}

	/** Preset moves the other parameters, and an AU must own up to that:
	    without the flag auval fails, and Logic goes by auval. */
	ComponentResult GetParameterInfo (AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo& info) override
	{
		const ComponentResult result = AUWrapper::GetParameterInfo (scope, id, info);
		if (result == noErr && scope == kAudioUnitScope_Global && id == kProgram)
			info.flags |= kAudioUnitParameterFlag_IsGlobalMeta;
		return result;
	}

	OSStatus NewFactoryPresetSet (const AUPreset& preset) override
	{
		if (presets == nullptr || editController == nullptr || preset.presetNumber < 0 || preset.presetNumber >= numPresets)
			return kAudioUnitErr_InvalidPropertyValue;
		// presetNormalizedFromIndex, whose file is not in this binary.
		const double value = numPresets > 1 ? static_cast<double> (preset.presetNumber) / (numPresets - 1) : 0.0;
		transferParamChanges.addChange (kProgram, value, 0);
		SetAFactoryPresetAsCurrent (presets[preset.presetNumber]);
		mProgramWanted.store (kNone);
		showProgram (value);
		return noErr;
	}

protected:
	void onTimer (Steinberg::Timer* t) override
	{
		float program = mProgramWanted.load ();
		if (program != kNone && editController != nullptr)
		{
			showProgram (program);
			mProgramWanted.compare_exchange_strong (program, kNone);
			for (int i = 0; i < kParamCount; ++i)
			{
				const float value = mSetSince[i].exchange (kNone);
				if (value == kNone)
					continue;
				editController->setParamNormalized (i, value);
				GlobalScope ().GetElement (0)->SetParameter (i, value);
			}
		}
		AUWrapper::onTimer (t);
	}

	/** The controller calls this once a preset's values are in place. The
	    base copies them to where the host reads them; tell the host too. */
	Steinberg::tresult PLUGIN_API restartComponent (Steinberg::int32 flags) override
	{
		const Steinberg::tresult result = AUWrapper::restartComponent (flags);
		if ((flags & Steinberg::Vst::kParamValuesChanged) && paramListenerRef != nullptr)
		{
			AudioUnitParameter any = { GetComponentInstance (), kAUParameterListener_AnyParameter, kAudioUnitScope_Global, 0 };
			AUParameterListenerNotify (paramListenerRef, nullptr, &any);
		}
		return result;
	}

private:
	static constexpr float kNone = -1.f;

	/** Main thread: the controller loads the preset's values, and calls
	    restartComponent above. */
	void showProgram (double value) { editController->setParamNormalized (kProgram, value); }

	std::atomic<bool> mResetWanted { false };
	std::atomic<float> mProgramWanted { kNone };   // chosen off the main thread
	std::atomic<float> mSetSince[kNumParams];      // set while that waits
};

} // namespace Minisonic

extern "C" {
void* MinisonicAUFactory (const AudioComponentDescription* inDesc);
__attribute__ ((visibility ("default"))) void* MinisonicAUFactory (const AudioComponentDescription* inDesc)
{
	return Steinberg::Vst::AUFactory<Minisonic::MinisonicAU>::Factory (inDesc);
}
}
