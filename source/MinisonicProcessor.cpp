//------------------------------------------------------------------------
// Minisonic - audio processor implementation
//------------------------------------------------------------------------

#include "MinisonicProcessor.h"
#include "DenormalGuard.h"
#include "MinisonicIDs.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <algorithm>
#include <cmath>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace Minisonic {

DEF_CLASS_IID (IMinisonicReset)
DEF_CLASS_IID (IMinisonicTold)

//------------------------------------------------------------------------
/** The state stream's layout version. Version 1 is COUNTED - it says how
    many normalised values follow - so a stream from a build with fewer
    parameters loads, and the rest take their defaults. That is what
    "append, never insert" buys. Version 2 (6 Dec 2026): the patch
    parameters' positions grew from 22 to 26; a version-1 stream's patch
    values are rescaled by migrateNormalized. Version 3 (25 Dec 2026): 26
    to 27, for the MOD WHEEL jack, likewise. kStateVersion is in
    MinisonicParams.h so the controller and the tests share it. */

//------------------------------------------------------------------------
MinisonicProcessor::MinisonicProcessor ()
{
	setControllerClass (kMinisonicControllerUID);
	for (int i = 0; i < kParamCount; ++i)
		mNormalized[i] = kParams[i].defaultNormalized ();
	std::fill (std::begin (mPendingParam), std::end (mPendingParam), -1.0);
	for (auto& value : mTold)
		value.store (-1.0);
}

//------------------------------------------------------------------------
tresult PLUGIN_API MinisonicProcessor::initialize (FUnknown* context)
{
	const tresult result = AudioEffect::initialize (context);
	if (result != kResultOk)
		return result;

	// Notes in, audio out. The one audio input is an AUX (side-chain) bus,
	// "Ext In": it feeds the EXT IN jack and nothing else, so the plug-in is
	// still an instrument (aumu) whose sound needs no input. Not default-
	// active: a DAW turns it on when a side-chain is routed to it.
	addAudioInput (STR16 ("Ext In"), SpeakerArr::kStereo, kAux, 0);
	addAudioOutput (STR16 ("Stereo Out"), SpeakerArr::kStereo);
	// 16 channels, the MIDI convention; the keyboard listens to all of them.
	addEventInput (STR16 ("Event In"), 16);

	for (int i = 0; i < kParamCount; ++i)
		applyParam (kParams[i].id, mNormalized[i]);
	mDsp.reset ();
	return kResultOk;
}

//------------------------------------------------------------------------
tresult PLUGIN_API MinisonicProcessor::setBusArrangements (SpeakerArrangement* inputs, int32 numIns,
                                                           SpeakerArrangement* outputs, int32 numOuts)
{
	// Stereo out; Ext In stereo or mono. The AU's au-info.plist lists the
	// same pairs (2 in / 2 out, 1 in / 2 out), or auval rejects the AU.
	if (numOuts != 1 || outputs[0] != SpeakerArr::kStereo || numIns != 1)
		return kResultFalse;
	if (inputs[0] != SpeakerArr::kStereo && inputs[0] != SpeakerArr::kMono)
		return kResultFalse;
	return AudioEffect::setBusArrangements (inputs, numIns, outputs, numOuts);
}

tresult PLUGIN_API MinisonicProcessor::canProcessSampleSize (int32 symbolicSampleSize)
{
	return (symbolicSampleSize == kSample32 || symbolicSampleSize == kSample64) ? kResultTrue : kResultFalse;
}

//------------------------------------------------------------------------
tresult PLUGIN_API MinisonicProcessor::setupProcessing (ProcessSetup& setup)
{
	mSampleRate = setup.sampleRate;
	mDsp.setSampleRate (mSampleRate);
	// ALLOCATION BELONGS HERE: the only place the host says how big a block
	// to expect.
	mScratch.assign (static_cast<size_t> (std::max<int32> (setup.maxSamplesPerBlock, 1)) * kChannelCount, 0.f);
	mExtScratch.assign (static_cast<size_t> (std::max<int32> (setup.maxSamplesPerBlock, 1)), 0.f);
	return AudioEffect::setupProcessing (setup);
}

//------------------------------------------------------------------------
/** For the About box (MinisonicIDs.h): the setup the host has just given
    us, from setActive - the UI thread, where a message is delivered. */
void MinisonicProcessor::sendAudioSettings ()
{
	if (IPtr<IMessage> message = owned (allocateMessage ()))
	{
		message->setMessageID (kAudioSettingsMessage);
		auto* attrs = message->getAttributes ();
		SpeakerArrangement arrangement = SpeakerArr::kStereo;
		getBusArrangement (kOutput, 0, arrangement);
		attrs->setFloat (kSampleRateAttribute, processSetup.sampleRate);
		attrs->setInt (kMaxBlockAttribute, processSetup.maxSamplesPerBlock);
		attrs->setInt (kSampleBitsAttribute, processSetup.symbolicSampleSize == kSample64 ? 64 : 32);
		attrs->setInt (kProcessModeAttribute, processSetup.processMode);
		attrs->setInt (kChannelsAttribute, SpeakerArr::getChannelCount (arrangement));
		sendMessage (message);
	}
}

tresult PLUGIN_API MinisonicProcessor::setActive (TBool state)
{
	if (state)
	{
		applyPendingSwitches ();   // anything still waiting lands now
		clearPendingSwitches ();
		mDsp.reset ();
		mLastLamp[0] = mLastLamp[1] = mLastLamp[2] = -1.0;
		sendAudioSettings ();
	}
	else
	{
		mDsp.allNotesOff ();
	}
	return AudioEffect::setActive (state);
}

void PLUGIN_API MinisonicProcessor::resetSound ()
{
	applyPendingSwitches ();
	clearPendingSwitches ();
	mDsp.allNotesOff ();
	mDsp.reset ();
	mLastLamp[0] = mLastLamp[1] = mLastLamp[2] = -1.0;
}

//------------------------------------------------------------------------
void PLUGIN_API MinisonicProcessor::told (ParamID id, ParamValue normalized)
{
	if (id == kBypass)
		mToldBypass.store (normalized);
	else if (id == kProgram)
	{
		// The preset overwrites what was asked for before it (as queueParam).
		for (int i = 0; i < kParamCount; ++i)
			if (!isGlobalSetting (static_cast<ParamID> (i)))
				mTold[i].store (-1.0);
		mToldPreset.store (presetIndexFromNormalized (normalized));
	}
	else if (isTableParam (id))
		mTold[id].store (normalized);
	else
		return;
	mAnyTold.store (true);
}

void MinisonicProcessor::forgetTold ()
{
	if (!mAnyTold.exchange (false))
		return;
	for (auto& value : mTold)
		value.store (-1.0);
	mToldBypass.store (-1.0);
	mToldPreset.store (-1);
}

tresult PLUGIN_API MinisonicProcessor::notify (IMessage* message)
{
	if (message != nullptr && FIDStringsEqual (message->getMessageID (), kParamToldMessage))
	{
		IAttributeList* attrs = message->getAttributes ();
		int64 id = 0;
		double value = 0.0;
		if (attrs && attrs->getInt (kParamIdAttribute, id) == kResultOk && attrs->getFloat (kValueAttribute, value) == kResultOk)
			told (static_cast<ParamID> (id), value);
		return kResultOk;
	}
	return AudioEffect::notify (message);
}

uint32 PLUGIN_API MinisonicProcessor::getTailSamples ()
{
	return kInfiniteTail;
}

//------------------------------------------------------------------------
bool MinisonicProcessor::readExtInput (ProcessData& data)
{
	const int32 n = data.numSamples;
	if (data.numInputs < 1 || data.inputs == nullptr || n <= 0 || mExtScratch.size () < static_cast<size_t> (n))
		return false;
	const AudioBusBuffers& bus = data.inputs[0];
	const int32 channels = std::min<int32> (bus.numChannels, 2);
	if (channels < 1)
		return false;
	float* const out = mExtScratch.data ();
	const float gain = (channels == 2) ? 0.5f : 1.0f;    // mono sum of L and R

	if (data.symbolicSampleSize == kSample64)
	{
		if (bus.channelBuffers64 == nullptr)
			return false;
		for (int32 c = 0; c < channels; ++c)
			if (bus.channelBuffers64[c] == nullptr)
				return false;
		for (int32 i = 0; i < n; ++i)
		{
			double v = bus.channelBuffers64[0][i];
			if (channels == 2) v += bus.channelBuffers64[1][i];
			out[i] = static_cast<float> (v) * gain;
		}
	}
	else
	{
		if (bus.channelBuffers32 == nullptr)
			return false;
		for (int32 c = 0; c < channels; ++c)
			if (bus.channelBuffers32[c] == nullptr)
				return false;
		for (int32 i = 0; i < n; ++i)
		{
			float v = bus.channelBuffers32[0][i];
			if (channels == 2) v += bus.channelBuffers32[1][i];
			out[i] = v * gain;
		}
	}
	return true;
}

//------------------------------------------------------------------------
/** A factory preset: every knob and cable at once, and a clean start -
    the smoothers jump, the oscillators and envelopes restart - because a
    whole new patch gliding in from the last one is a mess, not a sweep. */
void MinisonicProcessor::applyPreset (int index)
{
	double values[kNumParams];
	if (!factoryPresetValues (index, values))
		return;
	mProgram = index;
	for (int i = 0; i < kParamCount; ++i)
		if (!isGlobalSetting (static_cast<ParamID> (i)))
			applyParam (static_cast<ParamID> (i), values[i]);
	mDsp.reset ();
}

//------------------------------------------------------------------------
void MinisonicProcessor::applyParam (ParamID id, double normalized)
{
	// kBypass first: it is 1000 and not in the table.
	if (id == kBypass)
	{
		mBypass = (normalized >= 0.5);
		return;
	}
	// The wheels: not in the table and not in the state (see kPitchBendWheel).
	if (id == kPitchBendWheel)
	{
		mDsp.setPitchBend (bendOf (normalized));
		return;
	}
	if (id == kModWheel)
	{
		mDsp.setModWheel (std::clamp (normalized, 0.0, 1.0));
		return;
	}
	if (!isTableParam (id))
		return;

	mNormalized[id] = normalized;
	// toInternal, not toPlain: the DSP is handed seconds, octaves, gains.
	mDsp.setParam (id, paramDef (id).toInternal (normalized));
}

//------------------------------------------------------------------------
void MinisonicProcessor::queueParam (ParamID id, double normalized)
{
	if (id == kBypass)
	{
		const int want = (normalized >= 0.5) ? 1 : 0;
		// Already there (and nothing on its way to change it): nothing to do.
		mPendingBypass = (want == (mBypass ? 1 : 0)) ? -1 : want;
		return;
	}
	if (id == kProgram)
	{
		mPendingPreset = presetIndexFromNormalized (normalized);
		// The preset overwrites anything that was waiting for it.
		if (mAnyPendingParam)
			for (int i = 0; i < kParamCount; ++i)
				if (!isGlobalSetting (static_cast<ParamID> (i)))
					mPendingParam[i] = -1.0;
		return;
	}
	if (id == kQuality)
	{
		// Only a real change waits for a fade: automation repeats a value
		// every block, and each repeat would be a 10 ms dip.
		const double now = (mPendingQuality >= 0.0) ? mPendingQuality : mNormalized[kQuality];
		if ((normalized >= 0.5) != (now >= 0.5))
			mPendingQuality = normalized;
		else if (mPendingQuality < 0.0)
			mNormalized[kQuality] = normalized;   // the same setting: just remember it
		return;
	}
	if (mPendingPreset >= 0 && isTableParam (id))
	{
		mPendingParam[id] = normalized;
		mAnyPendingParam = true;
		return;
	}
	applyParam (id, normalized);
}

void MinisonicProcessor::applyPendingSwitches ()
{
	if (mPendingBypass >= 0)
		mBypass = (mPendingBypass != 0);
	if (mPendingPreset >= 0)
		applyPreset (mPendingPreset);
	if (mPendingQuality >= 0.0)
		applyParam (kQuality, mPendingQuality);
	if (mAnyPendingParam)
		for (int i = 0; i < kParamCount; ++i)
			if (mPendingParam[i] >= 0.0)
			{
				applyParam (static_cast<ParamID> (i), mPendingParam[i]);
				mPendingParam[i] = -1.0;
			}
	mPendingBypass = -1;
	mPendingPreset = -1;
	mPendingQuality = -1.0;
	mAnyPendingParam = false;
}

void MinisonicProcessor::clearPendingSwitches ()
{
	mPendingBypass = -1;
	mPendingPreset = -1;
	mPendingQuality = -1.0;
	std::fill (std::begin (mPendingParam), std::end (mPendingParam), -1.0);
	mAnyPendingParam = false;
	mSwitchGain = mBypass ? 0.0 : 1.0;
}

//------------------------------------------------------------------------
void MinisonicProcessor::renderFaded (float* left, float* right, int n, const float* ext)
{
	const double step = 1.0 / std::max (1.0, kSwitchFadeSeconds * mSampleRate);
	int done = 0;
	while (done < n)
	{
		if (switchPending () && mSwitchGain <= 0.0)
			applyPendingSwitches ();
		const double target = (switchPending () || mBypass) ? 0.0 : 1.0;
		float* const l = left + done;
		float* const r = right + done;
		const int remaining = n - done;

		if (target == 0.0 && mSwitchGain <= 0.0)
		{
			// AN INSTRUMENT'S BYPASS IS SILENCE, not a dry path. The engine
			// stands still while bypassed.
			std::fill (l, l + remaining, 0.f);
			std::fill (r, r + remaining, 0.f);
			return;
		}

		int m = remaining;
		if (mSwitchGain != target)
			m = std::min (m, static_cast<int> (std::ceil (std::fabs (target - mSwitchGain) / step - 1e-9)));
		m = std::max (m, 1);
		mDsp.render (l, r, m, ext ? ext + done : nullptr);
		if (mSwitchGain != target || target != 1.0)
		{
			for (int i = 0; i < m; ++i)
			{
				mSwitchGain = (target > mSwitchGain) ? std::min (target, mSwitchGain + step)
				                                     : std::max (target, mSwitchGain - step);
				const float g = static_cast<float> (mSwitchGain);
				l[i] *= g;
				r[i] *= g;
			}
		}
		done += m;
	}
}

//------------------------------------------------------------------------
void MinisonicProcessor::writeOutput (ProcessData& data, int32 offset, int32 numSamples)
{
	if (data.numOutputs < 1 || data.outputs[0].numChannels < kChannelCount || numSamples <= 0)
		return;

	const float* const left  = mScratch.data ();
	const float* const right = mScratch.data () + numSamples;

	if (data.symbolicSampleSize == kSample64)
	{
		double** out = data.outputs[0].channelBuffers64;
		for (int32 i = 0; i < numSamples; ++i)
		{
			out[0][offset + i] = left[i];
			out[1][offset + i] = right[i];
		}
	}
	else
	{
		float** out = data.outputs[0].channelBuffers32;
		std::copy (left, left + numSamples, out[0] + offset);
		std::copy (right, right + numSamples, out[1] + offset);
	}
}

//------------------------------------------------------------------------
tresult PLUGIN_API MinisonicProcessor::process (ProcessData& data)
{
	ScopedFlushDenormals noDenormals;

	// This block brings the host's own changes (IMinisonicTold.h).
	forgetTold ();

	// PARAMETERS FIRST, before any early return, or a parameter-only block
	// (numSamples == 0) would be thrown away. The last point in each queue:
	// the DSP's smoothers keep a mid-block move from being a step.
	// TWO PASSES: a preset change first, then any other changes in the same
	// block, so a knob moved with the preset is not overwritten by it.
	if (IParameterChanges* changes = data.inputParameterChanges)
	{
		const int32 count = changes->getParameterCount ();
		for (int pass = 0; pass < 2; ++pass)
		{
			for (int32 i = 0; i < count; ++i)
			{
				IParamValueQueue* queue = changes->getParameterData (i);
				if (queue == nullptr)
					continue;
				const int32 points = queue->getPointCount ();
				int32 offset = 0;
				ParamValue value = 0.0;
				if (points <= 0 || queue->getPoint (points - 1, offset, value) != kResultTrue)
					continue;
				const ParamID id = queue->getParameterId ();
				if (id == kPitchBendWheel || id == kModWheel)
					continue;   // played, not set: with the notes, below
				if ((id == kProgram) != (pass == 0))
					continue;
				queueParam (id, value);
			}
		}
	}

	const int32 numSamples = data.numSamples;

	// The notes, with offsets, SORTED: nothing in the spec promises order.
	// The wheels go in the same list, EVERY point of theirs: taking only a
	// block's last one would make a bend a staircase at big block sizes.
	struct NoteEvent { int32 offset; int16 pitch; bool on; ParamID wheel; double value; };   // wheel 0: a note
	NoteEvent events[kMaxEventsPerBlock];
	int eventCount = 0;

	if (data.inputEvents != nullptr)
	{
		const int32 count = data.inputEvents->getEventCount ();
		for (int32 i = 0; i < count && eventCount < kMaxEventsPerBlock; ++i)
		{
			Event e = {};
			if (data.inputEvents->getEvent (i, e) != kResultOk)
				continue;
			NoteEvent n {};
			n.offset = std::max<int32> (0, std::min<int32> (e.sampleOffset, std::max<int32> (0, numSamples - 1)));
			if (e.type == Event::kNoteOnEvent)
			{
				n.pitch = e.noteOn.pitch;
				n.on = (e.noteOn.velocity > 0.f);   // velocity 0 is a note-off
			}
			else if (e.type == Event::kNoteOffEvent)
			{
				n.pitch = e.noteOff.pitch;
				n.on = false;
			}
			else
				continue;
			events[eventCount++] = n;
		}
	}
	// The wheels after the notes, so a flood of controller data can never
	// push a note out; if it does not all fit, each wheel's last point wins.
	double wheelEnd[2] = { -1.0, -1.0 };
	if (IParameterChanges* changes = data.inputParameterChanges)
	{
		const int32 count = changes->getParameterCount ();
		for (int32 i = 0; i < count; ++i)
		{
			IParamValueQueue* queue = changes->getParameterData (i);
			if (queue == nullptr)
				continue;
			const ParamID id = queue->getParameterId ();
			if (id != kPitchBendWheel && id != kModWheel)
				continue;
			const int32 points = queue->getPointCount ();
			for (int32 p = 0; p < points; ++p)
			{
				int32 offset = 0;
				ParamValue value = 0.0;
				if (queue->getPoint (p, offset, value) != kResultTrue)
					continue;
				wheelEnd[id == kModWheel ? 1 : 0] = value;
				if (eventCount >= kMaxEventsPerBlock)
					continue;
				NoteEvent n {};
				n.offset = std::max<int32> (0, std::min<int32> (offset, std::max<int32> (0, numSamples - 1)));
				n.wheel = id;
				n.value = value;
				events[eventCount++] = n;
			}
		}
	}
	std::stable_sort (events, events + eventCount,
	                  [] (const NoteEvent& a, const NoteEvent& b) { return a.offset < b.offset; });

	auto play = [this] (const NoteEvent& e) {
		if (e.wheel != 0)
			applyParam (e.wheel, e.value);
		else if (e.on)
			mDsp.noteOn (e.pitch);
		else
			mDsp.noteOff (e.pitch);
	};
	auto settleWheels = [this, &wheelEnd] {
		if (wheelEnd[0] >= 0.0) applyParam (kPitchBendWheel, wheelEnd[0]);
		if (wheelEnd[1] >= 0.0) applyParam (kModWheel, wheelEnd[1]);
	};

	if (numSamples <= 0 || data.numOutputs < 1)
	{
		// A key released in an empty block must still release.
		for (int i = 0; i < eventCount; ++i)
			play (events[i]);
		settleWheels ();
		return kResultOk;
	}

	// Never grow the scratch on the audio thread: an oversize block is refused.
	if (mScratch.size () < static_cast<size_t> (numSamples) * kChannelCount)
		return kResultFalse;

	const bool haveExt = readExtInput (data);

	// Bypassed, faded out and nothing about to change, BEFORE this block: the
	// whole of it will be silence. (The block that holds the fade-out also
	// ENDS that way, but is not silent - see the silence flags below.)
	const bool silentBlock = mBypass && mSwitchGain <= 0.0 && !switchPending ();

	int32 position = 0;
	int next = 0;
	while (position < numSamples)
	{
		while (next < eventCount && events[next].offset <= position)
			play (events[next++]);
		const int32 end = (next < eventCount) ? events[next].offset : numSamples;
		const int32 length = end - position;

		float* const left  = mScratch.data ();
		float* const right = mScratch.data () + length;
		renderFaded (left, right, length, haveExt ? mExtScratch.data () + position : nullptr);
		writeOutput (data, position, length);
		position = end;
	}
	settleWheels ();

	// Never flagged silent unless bypassed: a patch can drone with no key,
	// and a bus flagged silent that is not is far worse than the reverse.
	// Not in the block the fade-out finishes in, either: REAPER believes the
	// flag and drops the block, so the fade became a hard cut (27 Dec 2026).
	data.outputs[0].silenceFlags = silentBlock ? 3 : 0;

	mSamplesSinceLamp += numSamples;
	publishLamps (data);
	return kResultOk;
}

//------------------------------------------------------------------------
void MinisonicProcessor::publishLamps (ProcessData& data)
{
	if (data.outputParameterChanges == nullptr || data.numSamples <= 0)
		return;
	const bool forced = mLastLamp[0] < 0.0 || mLastLamp[1] < 0.0 || mLastLamp[2] < 0.0;
	if (!forced && mSamplesSinceLamp < mSampleRate / 30.0)
		return;

	const ParamID ids[3] = { kEs1Live, kEs2Live, kExtInMeter };
	bool published = false;
	for (int i = 0; i < 3; ++i)
	{
		// The lamps: each envelope, 0..1. The meter: the needle, 0..1 = 0..2 VU units.
		const double raw = (i < 2) ? mDsp.envelope (i) : mDsp.extMeter () / 2.0;
		const double v = mBypass ? 0.0 : std::clamp (raw, 0.0, 1.0);
		if (mLastLamp[i] >= 0.0 && std::fabs (v - mLastLamp[i]) < 2.0e-3)
			continue;
		int32 index = 0;
		if (IParamValueQueue* queue = data.outputParameterChanges->addParameterData (ids[i], index))
		{
			int32 point = 0;
			queue->addPoint (data.numSamples - 1, v, point);
			mLastLamp[i] = v;
			published = true;
		}
	}
	if (published || forced)
		mSamplesSinceLamp = 0.0;
}

//------------------------------------------------------------------------
tresult PLUGIN_API MinisonicProcessor::getState (IBStream* state)
{
	if (state == nullptr)
		return kResultFalse;
	IBStreamer streamer (state, kLittleEndian);
	streamer.writeInt32 (kStateVersion);
	streamer.writeInt32 (kNumParams);
	// What the host has ASKED FOR, including a switch still waiting for its
	// fade (renderFaded): the state must not lag the controller by 5 ms.
	double values[kNumParams];
	std::copy (std::begin (mNormalized), std::end (mNormalized), values);
	int program = mProgram;
	auto overlayPreset = [&] (int index) {
		double preset[kNumParams];
		if (index < 0 || !factoryPresetValues (index, preset))
			return;
		program = index;
		for (int i = 0; i < kParamCount; ++i)
			if (!isGlobalSetting (static_cast<ParamID> (i)))
				values[i] = preset[i];
	};
	overlayPreset (mPendingPreset);
	if (mPendingQuality >= 0.0)
		values[kQuality] = mPendingQuality;
	for (int i = 0; i < kParamCount; ++i)
		if (mPendingParam[i] >= 0.0)
			values[i] = mPendingParam[i];
	bool bypass = (mPendingBypass >= 0) ? (mPendingBypass != 0) : mBypass;

	// ... and what no block has brought yet: a host may save before one runs.
	if (mAnyTold.load ())
	{
		overlayPreset (mToldPreset.load ());
		for (int i = 0; i < kParamCount; ++i)
			if (const double v = mTold[i].load (); v >= 0.0)
				values[i] = v;
		if (const double v = mToldBypass.load (); v >= 0.0)
			bypass = (v >= 0.5);
	}

	// NORMALISED: a plain range may change between versions.
	for (int i = 0; i < kParamCount; ++i)
		streamer.writeDouble (values[i]);
	streamer.writeInt32 (bypass ? 1 : 0);
	streamer.writeInt32 (program);   // the preset's NAME, for the host's menu
	return kResultOk;
}

tresult PLUGIN_API MinisonicProcessor::setState (IBStream* state)
{
	if (state == nullptr)
		return kResultFalse;
	IBStreamer streamer (state, kLittleEndian);

	int32 version = 0, count = 0;
	if (!streamer.readInt32 (version) || version > kStateVersion)
		return kResultFalse;   // unreadable, or from a newer build: do not guess
	if (!streamer.readInt32 (count))
		return kResultFalse;

	// EVERYTHING THE STREAM DOES NOT MENTION GOES BACK TO ITS DEFAULT, or a
	// short stream inherits the previous project's values - including its
	// patch cables. The controller's setComponentState does the same.
	for (int i = 0; i < kParamCount; ++i)
		applyParam (kParams[i].id, kParams[i].defaultNormalized ());
	mBypass = false;
	clearPendingSwitches ();
	forgetTold ();

	for (int32 i = 0; i < count; ++i)
	{
		double v = 0.0;
		if (!streamer.readDouble (v))
			return kResultFalse;
		if (i < kParamCount)
			applyParam (static_cast<ParamID> (i), migrateNormalized (version, static_cast<ParamID> (i), v));
	}
	// The momentary TRIG button is never restored held down.
	applyParam (kEs1Trig, 0.0);

	int32 bypass = 0;
	if (streamer.readInt32 (bypass))
		mBypass = (bypass != 0);
	int32 program = 0;
	mProgram = (streamer.readInt32 (program) && program >= 0 && program < factoryPresetCount ()) ? program : 0;

	// The smoothers must not glide from the last project's values.
	mDsp.reset ();
	return kResultOk;
}

} // namespace Minisonic
