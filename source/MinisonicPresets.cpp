//------------------------------------------------------------------------
// Minisonic - factory presets
//
// Values are PLAIN (what the panel shows: Hz, ms, %, dB). Cables are
// source -> input. OSC FREQ is the pitch the oscillator plays at A4 (the
// keyboard's 0 V), so 110 Hz is two octaves down. PHONES/LEVEL on each is
// the level match measured by tests/DspTests.cpp (testPresets).
//------------------------------------------------------------------------

#include "MinisonicPresets.h"

#include <cmath>
#include <iterator>

namespace Minisonic {

namespace {

struct Value { ParamID id; double plain; };

struct Preset
{
	const char*  name;
	const Value* values;
	int          valueCount;
	const Cable* cables;
	int          cableCount;
};

#define MS_PRESET(name, v, c) { name, v, static_cast<int> (std::size (v)), c, static_cast<int> (std::size (c)) }

//------------------------------------------------------------------------
// 1. CLASSIC BASS - two saws, the second two octaves down, summed into the
//    filter, a snappy +E sweep. Mono, centre.
const Value kBassV[] = {
	{ kOsc1Freq, 110.0 }, { kOsc1Sig, 80.0 },
	{ kOsc2Freq, 55.0 },  { kOsc2Sig, 60.0 },
	{ kFilterFreq, 260.0 }, { kFilterResp, 55.0 }, { kFilterLevel, 80.0 },
	{ kEnvPlus, 46.0 },
	{ kEs1Attack, 2.0 }, { kEs1Decay, 380.0 }, { kEs1Level, 90.0 },
	{ kPan1, 0.0 },
	{ kOutputLevel, -1.5 },
};
const Cable kBassC[] = {
	{ kJackKbdCv1, kJackOsc1Cv1 }, { kJackKbdCv2, kJackOsc2Cv1 },
	{ kJackOsc1Out1, kJackSumIn1 }, { kJackOsc2Out2, kJackSumIn2 },
	{ kJackSumOut, kJackFilterIn },
	{ kJackKbdTrig1, kJackEs1Trig }, { kJackEs1EgOut, kJackEnvIn1 }, { kJackEnvPlus, kJackFilterCv2 },
	{ kJackFilterOut, kJackEs1In }, { kJackEs1Out, kJackPan1 },
};

//------------------------------------------------------------------------
// 2. SYNC LEAD - OSC2 hard-synced to OSC1, its pitch swept by +E through
//    MOD: the classic tearing sync sweep. A little glide.
const Value kSyncV[] = {
	{ kKbdPort, 45.0 },
	{ kOsc1Freq, 440.0 }, { kOsc1Sig, 80.0 },
	{ kOsc2Freq, 1100.0 }, { kOsc2Mod, 35.0 }, { kOsc2Sig, 80.0 }, { kOsc2SyncLev, 100.0 },
	{ kFilterFreq, 4200.0 }, { kFilterResp, 20.0 }, { kFilterLevel, 80.0 },
	{ kEnvPlus, 50.0 },
	{ kEs1Attack, 6.0 }, { kEs1Decay, 900.0 }, { kEs1Level, 80.0 },
	{ kPan1, 0.0 },
	{ kOutputLevel, 4.7 },
};
const Cable kSyncC[] = {
	{ kJackKbdCv1, kJackOsc1Cv1 }, { kJackKbdCv2, kJackOsc2Cv1 },
	{ kJackOsc1Out2, kJackOsc2Sync },
	{ kJackKbdTrig1, kJackEs1Trig }, { kJackEs1EgOut, kJackEnvIn1 }, { kJackEnvPlus, kJackOsc2Cv2 },
	{ kJackOsc2Out1, kJackFilterIn }, { kJackFilterOut, kJackEs1In }, { kJackEs1Out, kJackPan1 },
};

//------------------------------------------------------------------------
// 3. SLOW STRINGS - two detuned saws, filtered, split by the MULT into
//    both VCAs with different swells and panned wide. Drift on.
const Value kStringsV[] = {
	{ kOscDrift, 60.0 },
	{ kOsc1Freq, 440.0 }, { kOsc1Sig, 70.0 },
	{ kOsc2Freq, 442.6 }, { kOsc2Sig, 70.0 },
	{ kFilterFreq, 1800.0 }, { kFilterResp, 15.0 }, { kFilterLevel, 70.0 },
	{ kEnvPlus, 14.0 },
	{ kEs1Attack, 900.0 },  { kEs1Decay, 2500.0 }, { kEs1Level, 80.0 },
	{ kEs2Attack, 1500.0 }, { kEs2Decay, 3200.0 }, { kEs2Level, 80.0 },
	{ kPan1, -65.0 }, { kPan2, 65.0 },
	{ kOutputLevel, -4.8 },
};
const Cable kStringsC[] = {
	{ kJackKbdCv1, kJackOsc1Cv1 }, { kJackKbdCv2, kJackOsc2Cv1 }, { kJackKbdCv3, kJackFilterCv1 },
	{ kJackOsc1Out1, kJackSumIn1 }, { kJackOsc2Out1, kJackSumIn2 }, { kJackSumOut, kJackFilterIn },
	{ kJackFilterOut, kJackMultIn }, { kJackMultOut1, kJackEs1In }, { kJackMultOut2, kJackEs2In },
	{ kJackKbdTrig1, kJackEs1Trig }, { kJackKbdTrig2, kJackEs2Trig },
	{ kJackEs1EgOut, kJackEnvIn1 }, { kJackEnvPlus, kJackFilterCv2 },
	{ kJackEs1Out, kJackPan1 }, { kJackEs2Out, kJackPan2 },
};

//------------------------------------------------------------------------
// 4. RING BELL - OSC1 times an inharmonic OSC2 in the ring modulator, a
//    struck decay; a little of the fundamental on the other side.
const Value kBellV[] = {
	{ kOsc1Freq, 440.0 }, { kOsc1Sig, 90.0 },
	{ kOsc2Freq, 1219.0 }, { kOsc2Sig, 90.0 },
	{ kRingLevel, 100.0 },
	{ kFilterFreq, 6000.0 }, { kFilterResp, 10.0 }, { kFilterLevel, 90.0 },
	{ kEs1Attack, 1.0 }, { kEs1Decay, 2600.0 }, { kEs1Level, 90.0 },
	{ kEs2Attack, 1.0 }, { kEs2Decay, 1400.0 }, { kEs2Level, 25.0 },
	{ kPan1, -20.0 }, { kPan2, 25.0 },
	{ kOutputLevel, -0.7 },
};
const Cable kBellC[] = {
	{ kJackKbdCv1, kJackOsc1Cv1 }, { kJackKbdCv2, kJackOsc2Cv1 },
	{ kJackOsc1Out1, kJackMultIn },
	{ kJackMultOut1, kJackRingA }, { kJackOsc2Out2, kJackRingB },
	{ kJackRingOut, kJackFilterIn }, { kJackFilterOut, kJackEs1In },
	{ kJackMultOut2, kJackEs2In },
	{ kJackKbdTrig1, kJackEs1Trig }, { kJackKbdTrig2, kJackEs2Trig },
	{ kJackEs1Out, kJackPan1 }, { kJackEs2Out, kJackPan2 },
};

//------------------------------------------------------------------------
// 5. HOWLING WIND - noise through the filter near self-oscillation, its
//    pitch following the keyboard; slow swell and a long fall.
const Value kWindV[] = {
	{ kNoiseLevel, 70.0 },
	{ kFilterFreq, 700.0 }, { kFilterResp, 80.0 }, { kFilterLevel, 70.0 },
	{ kEnvPlus, 16.0 },
	{ kEs1Attack, 1200.0 }, { kEs1Decay, 3500.0 }, { kEs1Level, 80.0 },
	{ kPan1, 0.0 },
	{ kOutputLevel, 5.4 },
};
const Cable kWindC[] = {
	{ kJackNoise, kJackFilterIn }, { kJackKbdCv3, kJackFilterCv1 },
	{ kJackKbdTrig1, kJackEs1Trig }, { kJackEs1EgOut, kJackEnvIn1 }, { kJackEnvPlus, kJackFilterCv2 },
	{ kJackFilterOut, kJackEs1In }, { kJackEs1Out, kJackPan1 },
};

//------------------------------------------------------------------------
// 6. PLUCK - a saw through a resonant filter slammed open by a short
//    +E: the filter does the plucking.
const Value kPluckV[] = {
	{ kOsc1Freq, 440.0 }, { kOsc1Sig, 80.0 },
	{ kFilterFreq, 220.0 }, { kFilterResp, 65.0 }, { kFilterLevel, 85.0 },
	{ kEnvPlus, 80.0 },
	{ kEs1Attack, 1.0 }, { kEs1Decay, 320.0 }, { kEs1Level, 90.0 },
	{ kPan1, 0.0 },
	{ kOutputLevel, -1.8 },
};
const Cable kPluckC[] = {
	{ kJackKbdCv1, kJackOsc1Cv1 }, { kJackKbdCv3, kJackFilterCv1 },
	{ kJackOsc1Out2, kJackFilterIn },
	{ kJackKbdTrig1, kJackEs1Trig }, { kJackEs1EgOut, kJackEnvIn1 }, { kJackEnvPlus, kJackFilterCv2 },
	{ kJackFilterOut, kJackEs1In }, { kJackEs1Out, kJackPan1 },
};

//------------------------------------------------------------------------
// 7. ANALOG DRUM - a fixed-pitch body whose pitch drops with +E, and a
//    noise snap on ES2. Every key plays the same drum.
const Value kDrumV[] = {
	{ kOsc1Freq, 70.0 }, { kOsc1Mod, 60.0 }, { kOsc1Sig, 90.0 },
	{ kNoiseLevel, 60.0 },
	{ kFilterFreq, 900.0 }, { kFilterResp, 20.0 }, { kFilterLevel, 90.0 },
	{ kEnvPlus, 40.0 },
	{ kEs1Attack, 1.0 }, { kEs1Decay, 420.0 }, { kEs1Level, 100.0 },
	{ kEs2Attack, 1.0 }, { kEs2Decay, 160.0 }, { kEs2Level, 45.0 },
	{ kPan1, 0.0 }, { kPan2, 0.0 },
	{ kOutputLevel, -3.0 },
};
const Cable kDrumC[] = {
	{ kJackKbdTrig1, kJackEs1Trig }, { kJackKbdTrig2, kJackEs2Trig },
	{ kJackEs1EgOut, kJackEnvIn1 }, { kJackEnvPlus, kJackOsc1Cv2 },
	{ kJackOsc1Out2, kJackFilterIn }, { kJackFilterOut, kJackEs1In }, { kJackEs1Out, kJackPan1 },
	{ kJackNoise, kJackEs2In }, { kJackEs2Out, kJackPan2 },
};

//------------------------------------------------------------------------
// 8. RED ALERT - OSC2 at its 8 Hz floor wobbling OSC1 through MOD, into a
//    singing filter: a siren that follows the keyboard.
const Value kAlertV[] = {
	{ kOsc1Freq, 440.0 }, { kOsc1Mod, 22.0 }, { kOsc1Sig, 80.0 },
	{ kOsc2Freq, 8.0 }, { kOsc2Sig, 100.0 },
	{ kFilterFreq, 2400.0 }, { kFilterResp, 60.0 }, { kFilterLevel, 70.0 },
	{ kEs1Attack, 20.0 }, { kEs1Decay, 1500.0 }, { kEs1Level, 80.0 },
	{ kPan1, 0.0 },
	{ kOutputLevel, 1.7 },
};
const Cable kAlertC[] = {
	{ kJackKbdCv1, kJackOsc1Cv1 }, { kJackOsc2Out1, kJackOsc1Cv2 },
	{ kJackOsc1Out1, kJackFilterIn }, { kJackKbdCv3, kJackFilterCv1 },
	{ kJackKbdTrig1, kJackEs1Trig }, { kJackFilterOut, kJackEs1In }, { kJackEs1Out, kJackPan1 },
};

//------------------------------------------------------------------------
// 9. FM GROWL - OSC2 frequency-modulating OSC1 at audio rate, the depth
//    on OSC1 MOD, a resonant +E sweep over the top.
const Value kGrowlV[] = {
	{ kOsc1Freq, 220.0 }, { kOsc1Mod, 18.0 }, { kOsc1Sig, 80.0 },
	{ kOsc2Freq, 110.0 }, { kOsc2Sig, 100.0 },
	{ kFilterFreq, 500.0 }, { kFilterResp, 50.0 }, { kFilterLevel, 80.0 },
	{ kEnvPlus, 50.0 },
	{ kEs1Attack, 8.0 }, { kEs1Decay, 700.0 }, { kEs1Level, 85.0 },
	{ kPan1, 0.0 },
	{ kOutputLevel, 0.5 },
};
const Cable kGrowlC[] = {
	{ kJackKbdCv1, kJackOsc1Cv1 }, { kJackKbdCv2, kJackOsc2Cv1 },
	{ kJackOsc2Out1, kJackOsc1Cv2 },
	{ kJackOsc1Out1, kJackFilterIn },
	{ kJackKbdTrig1, kJackEs1Trig }, { kJackEs1EgOut, kJackEnvIn1 }, { kJackEnvPlus, kJackFilterCv2 },
	{ kJackFilterOut, kJackEs1In }, { kJackEs1Out, kJackPan1 },
};

//------------------------------------------------------------------------
// 10. FIFTHS GLIDE - two saws a fifth apart, one each side, a slow glide
//     between notes and a gentle -E dip into the filter.
const Value kFifthsV[] = {
	{ kKbdPort, 160.0 },
	{ kOsc1Freq, 440.0 }, { kOsc1Sig, 75.0 },
	{ kOsc2Freq, 659.26 }, { kOsc2Sig, 60.0 },
	{ kFilterFreq, 2600.0 }, { kFilterResp, 30.0 }, { kFilterLevel, 75.0 },
	{ kEnvMinus, 20.0 },
	{ kEs1Attack, 30.0 }, { kEs1Decay, 1200.0 }, { kEs1Level, 80.0 },
	{ kEs2Attack, 30.0 }, { kEs2Decay, 1200.0 }, { kEs2Level, 80.0 },
	{ kPan1, -50.0 }, { kPan2, 50.0 },
	{ kOutputLevel, -4.7 },
};
const Cable kFifthsC[] = {
	{ kJackKbdCv1, kJackOsc1Cv1 }, { kJackKbdCv2, kJackOsc2Cv1 },
	{ kJackOsc1Out1, kJackSumIn1 }, { kJackOsc2Out1, kJackSumIn2 }, { kJackSumOut, kJackFilterIn },
	{ kJackFilterOut, kJackMultIn }, { kJackMultOut1, kJackEs1In }, { kJackMultOut2, kJackEs2In },
	{ kJackKbdTrig1, kJackEs1Trig }, { kJackKbdTrig2, kJackEs2Trig },
	{ kJackEs1EgOut, kJackEnvIn1 }, { kJackEnvMinus, kJackFilterCv2 },
	{ kJackEs1Out, kJackPan1 }, { kJackEs2Out, kJackPan2 },
};

//------------------------------------------------------------------------
// 11. EXT FILTER - no oscillators: the plug-in's audio input (EXT IN)
//     through the filter, into VCA1 with ES1 HOLD on so it passes with no
//     key down, to the outputs. Plays whatever is on the track.
const Value kExtFilterV[] = {
	{ kOsc1Sig, 0.0 }, { kOsc2Sig, 0.0 }, { kNoiseLevel, 0.0 }, { kRingLevel, 0.0 },
	{ kFilterFreq, 1500.0 }, { kFilterResp, 40.0 }, { kFilterLevel, 100.0 },
	{ kEs1Hold, 1.0 }, { kEs1Level, 100.0 },
	{ kPan1, 0.0 },
	{ kOutputLevel, 3.0 },
};
const Cable kExtFilterC[] = {
	{ kJackExtIn, kJackFilterIn }, { kJackFilterOut, kJackEs1In }, { kJackEs1Out, kJackPan1 },
};

//------------------------------------------------------------------------
// 12. TEST SAW - for aliasing tests (Andy's TestRig): one saw, OSC1 only,
//     at concert pitch (A4 = 440 Hz, C4 = 261.6 Hz, no drift), straight
//     into VCA1 - no filter in the path to hide aliases - with a fast,
//     unmodulated envelope. Nothing else is patched.
const Value kTestSawV[] = {
	{ kKbdTune, 0.0 }, { kKbdSpan, 1.0 }, { kOscDrift, 0.0 },
	{ kOsc1Freq, 440.0 }, { kOsc1Mod, 0.0 }, { kOsc1Sig, 80.0 },
	{ kOsc2Sig, 0.0 }, { kNoiseLevel, 0.0 }, { kRingLevel, 0.0 },
	{ kEs1Attack, 1.0 }, { kEs1Decay, 30.0 }, { kEs1Level, 80.0 },
	{ kPan1, 0.0 },
	{ kOutputLevel, 0.0 },
};
const Cable kTestSawC[] = {
	{ kJackKbdCv1, kJackOsc1Cv1 }, { kJackKbdTrig1, kJackEs1Trig },
	{ kJackOsc1Out1, kJackEs1In }, { kJackEs1Out, kJackPan1 },
};

const Preset kPresets[] = {
	MS_PRESET ("Classic Bass", kBassV, kBassC),
	MS_PRESET ("Sync Lead", kSyncV, kSyncC),
	MS_PRESET ("Slow Strings", kStringsV, kStringsC),
	MS_PRESET ("Ring Bell", kBellV, kBellC),
	MS_PRESET ("Howling Wind", kWindV, kWindC),
	MS_PRESET ("Pluck", kPluckV, kPluckC),
	MS_PRESET ("Analog Drum", kDrumV, kDrumC),
	MS_PRESET ("Red Alert", kAlertV, kAlertC),
	MS_PRESET ("FM Growl", kGrowlV, kGrowlC),
	MS_PRESET ("Fifths Glide", kFifthsV, kFifthsC),
	MS_PRESET ("Ext Filter", kExtFilterV, kExtFilterC),
	MS_PRESET ("Test Saw", kTestSawV, kTestSawC),
};
constexpr int kPresetCount = static_cast<int> (std::size (kPresets));

} // namespace

//------------------------------------------------------------------------
int factoryPresetCount () { return kPresetCount; }

const char* factoryPresetName (int index)
{
	return (index >= 0 && index < kPresetCount) ? kPresets[index].name : "";
}

bool factoryPresetValues (int index, double normalizedOut[kNumParams])
{
	if (index < 0 || index >= kPresetCount)
		return false;
	const Preset& p = kPresets[index];

	// Every knob at its default, and NO cables - not the default patch.
	for (int i = 0; i < kParamCount; ++i)
		normalizedOut[i] = isPatchParam (static_cast<ParamID> (i)) ? 0.0 : kParams[i].defaultNormalized ();

	for (int i = 0; i < p.valueCount; ++i)
		if (isTableParam (p.values[i].id) && !isPatchParam (p.values[i].id))
			normalizedOut[p.values[i].id] = paramDef (p.values[i].id).toNormalized (p.values[i].plain);

	for (int i = 0; i < p.cableCount; ++i)
	{
		const int param = patchParamOfJack (p.cables[i].to);
		if (param >= 0 && isOutputJack (p.cables[i].from))
			normalizedOut[param] = patchNormalized (p.cables[i].from);
	}
	return true;
}

int presetIndexFromNormalized (double v)
{
	if (!(v > 0.0))
		return 0;
	const int i = static_cast<int> (std::floor (v * kPresetCount + 1e-4));
	return (i >= kPresetCount) ? kPresetCount - 1 : i;
}

double presetNormalizedFromIndex (int index)
{
	if (kPresetCount <= 1 || index <= 0)
		return 0.0;
	if (index >= kPresetCount - 1)
		return 1.0;
	return static_cast<double> (index) / (kPresetCount - 1);
}

} // namespace Minisonic
