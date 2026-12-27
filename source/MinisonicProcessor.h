//------------------------------------------------------------------------
// Minisonic - audio processor
//
// An INSTRUMENT: an event input and one stereo output, no audio input.
// Four places must agree or the plug-in lands in the wrong list or auval
// rejects the AU:
//
//   * PlugType::kInstrumentSynth in MinisonicEntry.cpp
//   * the buses added in initialize()
//   * what setBusArrangements accepts
//   * the single 0-in / 2-out entry in resource/au-info.plist
//
// (EXT IN on the patch panel therefore carries silence for now. Giving it
// a real input means an aux input bus here AND a 2-in entry in the plist,
// changed together.)
//
// THE BLOCK IS RENDERED IN SEGMENTS split at every note's sampleOffset, so
// a note is not quantised to the block size.
//
// THE PROCESS CONTEXT IS NOT ASKED FOR. Since VST3 3.7 it is opt-in and the
// default is no flags: anything reading the tempo silently gets 120 in
// every host, and the validator prints "- None" rather than complaining.
// Nothing here reads the tempo. The moment something does, add:
//
//     Steinberg::uint32 PLUGIN_API getProcessContextRequirements () SMTG_OVERRIDE
//     {
//         processContextRequirements.needTempo ();
//         return AudioEffect::getProcessContextRequirements ();
//     }
//------------------------------------------------------------------------

#pragma once

#include "IMinisonicReset.h"
#include "IMinisonicTold.h"
#include "MinisonicDsp.h"
#include "MinisonicParams.h"
#include "MinisonicPresets.h"

#include "public.sdk/source/vst/vstaudioeffect.h"

#include <atomic>
#include <vector>

namespace Minisonic {

class MinisonicProcessor : public Steinberg::Vst::AudioEffect, public IMinisonicReset, public IMinisonicTold
{
public:
	MinisonicProcessor ();

	static Steinberg::FUnknown* createInstance (void*)
	{
		return (Steinberg::Vst::IAudioProcessor*)new MinisonicProcessor;
	}

	Steinberg::tresult PLUGIN_API initialize (Steinberg::FUnknown* context) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API setBusArrangements (Steinberg::Vst::SpeakerArrangement* inputs,
	                                                  Steinberg::int32 numIns,
	                                                  Steinberg::Vst::SpeakerArrangement* outputs,
	                                                  Steinberg::int32 numOuts) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API canProcessSampleSize (Steinberg::int32 symbolicSampleSize) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API setupProcessing (Steinberg::Vst::ProcessSetup& setup) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API setActive (Steinberg::TBool state) SMTG_OVERRIDE;
	/** IMinisonicReset, for the Audio Unit only. setProcessing is left alone
	    on purpose: see IMinisonicReset.h. */
	void PLUGIN_API resetSound () SMTG_OVERRIDE;
	/** IMinisonicTold: for getState, until the next block. */
	void PLUGIN_API told (Steinberg::Vst::ParamID id, Steinberg::Vst::ParamValue normalized) SMTG_OVERRIDE;
	bool PLUGIN_API anyTold () SMTG_OVERRIDE { return mAnyTold.load (); }
	/** kParamToldMessage, from the controller. */
	Steinberg::tresult PLUGIN_API notify (Steinberg::Vst::IMessage* message) SMTG_OVERRIDE;
	/** The About box's audio settings, to the controller (MinisonicIDs.h). */
	void sendAudioSettings ();
	Steinberg::tresult PLUGIN_API process (Steinberg::Vst::ProcessData& data) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API setState (Steinberg::IBStream* state) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API getState (Steinberg::IBStream* state) SMTG_OVERRIDE;

	/** INFINITE. A patch needs no key to sound - OSC1 straight into PAN 1
	    drones for ever - so a host must never stop calling process() just
	    because the notes have stopped. */
	Steinberg::uint32 PLUGIN_API getTailSamples () SMTG_OVERRIDE;

	OBJ_METHODS (MinisonicProcessor, Steinberg::Vst::AudioEffect)
	DEFINE_INTERFACES
		DEF_INTERFACE (IMinisonicReset)
		DEF_INTERFACE (IMinisonicTold)
	END_DEFINE_INTERFACES (Steinberg::Vst::AudioEffect)
	REFCOUNT_METHODS (Steinberg::Vst::AudioEffect)

private:
	/** The single place a parameter id turns into DSP state. */
	void applyParam (Steinberg::Vst::ParamID id, double normalized);

	void writeOutput (Steinberg::Vst::ProcessData& data, Steinberg::int32 offset, Steinberg::int32 numSamples);

	/** The ES lamps, out through outputParameterChanges at most 30 times a
	    second, each only when it has moved. */
	void publishLamps (Steinberg::Vst::ProcessData& data);

	MinisonicDsp mDsp;

	static constexpr int kMaxEventsPerBlock = 256;
	static constexpr int kChannelCount = 2;

	double mSampleRate = 44100.0;
	bool   mBypass = false;

	/** SWITCHES THAT CANNOT GLIDE - BYPASS, a factory preset (it resets the
	    engine), QUALITY (it clears the resamplers) - would each be a step in
	    the output. So they wait: the output fades to silence over
	    kSwitchFadeSeconds, the change is made at zero, and it fades back in
	    (unless now bypassed). Anything else that arrives while a preset is
	    waiting waits with it, so it lands after the preset, as before. */
	static constexpr double kSwitchFadeSeconds = 0.005;
	double mSwitchGain = 1.0;            // 0..1, on the output
	int    mPendingBypass = -1;          // -1 none, else 0/1
	int    mPendingPreset = -1;          // -1 none, else the index
	double mPendingQuality = -1.0;       // -1 none, else normalised
	double mPendingParam[kNumParams];    // < 0: none
	bool   mAnyPendingParam = false;
	bool   switchPending () const { return mPendingBypass >= 0 || mPendingPreset >= 0 || mPendingQuality >= 0.0; }
	/** Make every waiting change, at zero gain. */
	void   applyPendingSwitches ();
	/** Forget every waiting change, gain to 1 (after setState/setActive). */
	void   clearPendingSwitches ();
	/** Take one host parameter change, holding a switch back for its fade. */
	void   queueParam (Steinberg::Vst::ParamID id, double normalized);
	/** Render n samples into left/right, with the switch fade applied. */
	void   renderFaded (float* left, float* right, int n, const float* ext);
	int    mProgram = 0;           // the last factory preset chosen, for the state
	void   applyPreset (int index);

	/** What the host last sent for each table parameter, normalised -
	    what getState writes. Initialised from the table's defaults. */
	double mNormalized[kNumParams] = {};

	/** What the host has been asked for since the last block (IMinisonicTold).
	    Written on the UI thread, forgotten on the audio thread. < 0: none. */
	std::atomic<double> mTold[kNumParams];
	std::atomic<double> mToldBypass { -1.0 };
	std::atomic<int>    mToldPreset { -1 };
	std::atomic<bool>   mAnyTold { false };
	void forgetTold ();

	double mLastLamp[3] = { -1.0, -1.0, -1.0 };   // ES1, ES2, the EXT IN meter
	double mSamplesSinceLamp = 0.0;

	/** The 32-bit scratch the DSP renders into, sized in setupProcessing
	    and never on the audio thread. */
	std::vector<float> mScratch;
	/** The Ext In bus, mixed to mono, for the whole block (EXT IN jack). */
	std::vector<float> mExtScratch;
	/** Mix the Ext In bus into mExtScratch; false if there is none. */
	bool readExtInput (Steinberg::Vst::ProcessData& data);
};

} // namespace Minisonic
