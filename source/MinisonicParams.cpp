//------------------------------------------------------------------------
// Minisonic - parameter table, jack names and the default patch
//
// Columns: id, title, units, type, plain min/max/default, internal
// min/max, step count.
//
// TITLE AND UNITS MUST NEVER BE NULL. RangeParameter hands both to
// UString::assign without a null check, and the symptom is the SDK
// validator segfaulting in the post-build step. Empty string, never null.
//
// TITLES CARRY THEIR MODULE ("OSC1 Freq", "ES2 Decay") because a host's
// automation list has no sections.
//
// THE CV CONVENTION: internal control voltages are in OCTAVES ("volts" at
// 1 V/oct). The keyboard puts out 0 V at A4, so an oscillator whose FREQ
// dial is at 440 Hz plays in tune with CV1 from the keyboard (see
// kCalibrationHz in MinisonicParams.h). Audio
// is nominally +-1; gates are 0 or 1 and read through a Schmitt trigger.
//------------------------------------------------------------------------

#include "MinisonicParams.h"

namespace Minisonic {

//------------------------------------------------------------------------
const ParamDef kParams[kNumParams] = {
//   id               title                 units  type              pMin    pMax     pDef     iMin     iMax    steps
	{kOutputLevel,   "Output Level",       "dB",  ParamType::Float, -48.,   6.,      0.,      -48.,    6.,     0},

	// PORT: the glide, in ms. The bottom of the dial is off (portamentoOn).
	{kKbdPort,       "KBD Portamento",     "ms",  ParamType::Log,   1.,     5000.,   1.,      0.001,   5.,     0},
	// TUNE moves every keyboard CV together, +-1 octave.
	{kKbdTune,       "KBD Tune",           "st",  ParamType::Float, -12.,   12.,     0.,      -1.,     1.,     0},
	// SPAN scales the keyboard's volts per octave: 1.00 is in tune, 0.5 puts
	// a quarter tone between keys, 2 an octave every six keys.
	{kKbdSpan,       "KBD Span",           "x",   ParamType::Float, 0.,     2.,      1.,      0.,      2.,     0},

	{kOsc1Freq,      "OSC1 Freq",          "Hz",  ParamType::Log,   8.,     8000.,   kCalibrationHz, 8., 8000., 0},
	// MOD: the depth of CV2, in octaves per volt. CV1 is unattenuated.
	{kOsc1Mod,       "OSC1 Mod",           "%",   ParamType::Float, 0.,     100.,    0.,      0.,      1.,     0},
	{kOsc1Sig,       "OSC1 Sig",           "%",   ParamType::Float, 0.,     100.,    80.,     0.,      1.,     0},
	// SYNC LEV: how hard OSC2's phase is pulled back on a rising edge at its
	// SYNC input. 0 = free, 100 = hard sync.
	{kOsc2SyncLev,   "OSC2 Sync Level",    "%",   ParamType::Float, 0.,     100.,    0.,      0.,      1.,     0},
	{kOsc2Freq,      "OSC2 Freq",          "Hz",  ParamType::Log,   8.,     8000.,   kCalibrationHz / 2., 8., 8000., 0},
	{kOsc2Mod,       "OSC2 Mod",           "%",   ParamType::Float, 0.,     100.,    0.,      0.,      1.,     0},
	{kOsc2Sig,       "OSC2 Sig",           "%",   ParamType::Float, 0.,     100.,    50.,     0.,      1.,     0},

	{kNoiseLevel,    "Noise Level",        "%",   ParamType::Float, 0.,     100.,    50.,     0.,      1.,     0},
	{kRingLevel,     "Ring Level",         "%",   ParamType::Float, 0.,     100.,    80.,     0.,      1.,     0},

	{kFilterFreq,    "Filter Freq",        "Hz",  ParamType::Log,   20.,    20000.,  700.,    20.,     20000., 0},
	// RESP: the resonance. 100 % is just short of self-oscillation's
	// runaway - it sings, it does not explode (see Filter in the DSP).
	{kFilterResp,    "Filter Response",    "%",   ParamType::Float, 0.,     100.,    35.,     0.,      1.,     0},
	{kFilterLevel,   "Filter Level",       "%",   ParamType::Float, 0.,     100.,    80.,     0.,      1.,     0},

	// ENV: +E and -E are (IN1 + IN2) scaled to up to 5 V (octaves), and inverted.
	{kEnvPlus,       "ENV +E Level",       "%",   ParamType::Float, 0.,     100.,    50.,     0.,      5.,     0},
	{kEnvMinus,      "ENV -E Level",       "%",   ParamType::Float, 0.,     100.,    50.,     0.,      5.,     0},

	{kEs1Attack,     "ES1 Attack",         "ms",  ParamType::Log,   1.,     10000.,  4.,      0.001,   10.,    0},
	{kEs1Decay,      "ES1 Decay",          "ms",  ParamType::Log,   1.,     10000.,  450.,    0.001,   10.,    0},
	{kEs1Level,      "ES1 Level",          "%",   ParamType::Float, 0.,     100.,    80.,     0.,      1.,     0},
	{kEs2Attack,     "ES2 Attack",         "ms",  ParamType::Log,   1.,     10000.,  30.,     0.001,   10.,    0},
	{kEs2Decay,      "ES2 Decay",          "ms",  ParamType::Log,   1.,     10000.,  900.,    0.001,   10.,    0},
	{kEs2Level,      "ES2 Level",          "%",   ParamType::Float, 0.,     100.,    50.,     0.,      1.,     0},

	// PAN: -100 hard left, +100 hard right, equal power.
	{kPan1,          "Pan 1",              "%",   ParamType::Float, -100.,  100.,    -35.,    -1.,     1.,     0},
	{kPan2,          "Pan 2",              "%",   ParamType::Float, -100.,  100.,    35.,     -1.,     1.,     0},

	// ES.1 MANUAL. HOLD latches ES1's gate open; TRIG holds it open while
	// the button is down. Both OR with whatever is patched into ES1 TRIG.
	{kEs1Hold,       "ES1 Hold",           "",    ParamType::Bool,  0.,     1.,      0.,      0.,      1.,     1},
	{kEs1Trig,       "ES1 Trig",           "",    ParamType::Bool,  0.,     1.,      0.,      0.,      1.,     1},

	// THE PATCH. Position n = source jack n (0 = nothing plugged). Defaults
	// are filled in from kDefaultPatch by the patch rows' plainDefault.
#define MS_PATCH(id, title, deflt) \
	{id, title, "", ParamType::Enum, 0., kNumSourcePositions - 1., deflt, 0., kNumSourcePositions - 1., kNumSourcePositions - 1}
	MS_PATCH (kPatchOsc1Cv1,   "Patch OSC1 CV1",   kJackKbdCv1),
	MS_PATCH (kPatchOsc1Cv2,   "Patch OSC1 CV2",   kJackNone),
	MS_PATCH (kPatchOsc2Cv1,   "Patch OSC2 CV1",   kJackKbdCv2),
	MS_PATCH (kPatchOsc2Cv2,   "Patch OSC2 CV2",   kJackNone),
	MS_PATCH (kPatchOsc2Sync,  "Patch OSC2 Sync",  kJackNone),
	MS_PATCH (kPatchRingA,     "Patch Ring A",     kJackNone),
	MS_PATCH (kPatchRingB,     "Patch Ring B",     kJackNone),
	MS_PATCH (kPatchFilterIn,  "Patch Filter In 1", kJackOsc1Out1),
	MS_PATCH (kPatchFilterCv1, "Patch Filter CV1", kJackKbdCv3),
	MS_PATCH (kPatchFilterCv2, "Patch Filter CV2", kJackEnvPlus),
	MS_PATCH (kPatchEs1Trig,   "Patch ES1 Trig",   kJackKbdTrig1),
	MS_PATCH (kPatchEs1In,     "Patch ES1 In",     kJackFilterOut),
	MS_PATCH (kPatchEs2Trig,   "Patch ES2 Trig",   kJackKbdTrig2),
	MS_PATCH (kPatchEs2In,     "Patch ES2 In",     kJackOsc2Out2),
	MS_PATCH (kPatchPan1,      "Patch Pan 1",      kJackEs1Out),
	MS_PATCH (kPatchPan2,      "Patch Pan 2",      kJackEs2Out),
	MS_PATCH (kPatchMultIn,    "Patch Mult In",    kJackNone),
	MS_PATCH (kPatchSumIn1,    "Patch Sum In 1",   kJackNone),
	MS_PATCH (kPatchSumIn2,    "Patch Sum In 2",   kJackNone),
	MS_PATCH (kPatchSumIn3,    "Patch Sum In 3",   kJackNone),

	// DRIFT: 0 = rock steady (the default). At 100 % each oscillator
	// wanders by up to about +-6 cents and starts up to 30 cents out,
	// settling over a minute or two.
	{kOscDrift,      "OSC Drift",          "%",   ParamType::Float, 0.,     100.,    0.,      0.,      1.,     0},

	// FILTER IN2, summed with IN1 before the filter. Unplugged by default.
	MS_PATCH (kPatchFilterIn2, "Patch Filter In 2", kJackNone),

	// SEMI toggles: FREQ snaps to semitones when on.
	{kOsc1Quant,     "OSC1 Semitones",     "",    ParamType::Bool,  0.,     1.,      0.,      0.,      1.,     1},
	{kOsc2Quant,     "OSC2 Semitones",     "",    ParamType::Bool,  0.,     1.,      0.,      0.,      1.,     1},

	// ENV's inputs. IN1 defaults to ES1 EG OUT, which is what ENV was wired
	// to inside before, so the default sound - and a version-1 project,
	// whose stream stops before these - is unchanged.
	MS_PATCH (kPatchEnvIn1,    "Patch Env In 1",   positionOfSourceJack (kJackEs1EgOut)),
	MS_PATCH (kPatchEnvIn2,    "Patch Env In 2",   kJackNone),
#undef MS_PATCH

	// FILTER MODEL: MODERN (the state-variable filter) or ORIGINAL (the
	// diode ladder). MODERN by default: nothing made before changes.
	{kFilterModel,   "Filter Model",       "",    ParamType::Bool,  0.,     1.,      0.,      0.,      1.,     1},

	// ES/VCA MODEL: MODERN or ORIGINAL, per module. MODERN by default.
	{kEs1Model,      "ES1 Model",          "",    ParamType::Bool,  0.,     1.,      0.,      0.,      1.,     1},
	{kEs2Model,      "ES2 Model",          "",    ParamType::Bool,  0.,     1.,      0.,      0.,      1.,     1},

	// RING MODEL: MODERN or ORIGINAL (the SG3402's squared-off modulator).
	{kRingModel,     "Ring Model",         "",    ParamType::Bool,  0.,     1.,      0.,      0.,      1.,     1},

	// NOISE MODEL and COLOUR. MODERN and WHITE by default.
	{kNoiseModel,    "Noise Model",        "",    ParamType::Bool,  0.,     1.,      0.,      0.,      1.,     1},
	{kNoiseColour,   "Noise Colour",       "",    ParamType::Enum,  0.,     2.,      0.,      0.,      2.,     2},

	// QUALITY: LOW (as it was) or HIGH (4x oversampled). LOW by default.
	{kQuality,       "Quality",            "",    ParamType::Bool,  0.,     1.,      0.,      0.,      1.,     1},

	// EXT IN LEVEL: Off (-48) to +6 dB, 0 dB by default.
	{kExtInLevel,    "Ext In Level",       "dB",  ParamType::Float, -48.,   6.,      0.,      -48.,    6.,     0},

	// BEND: the pitch-bend wheel's range, in whole semitones (octaves inside).
	{kKbdBend,       "KBD Bend Range",     "st",  ParamType::Float, 0.,     12.,     2.,      0.,      1.,     12},
};

//------------------------------------------------------------------------
// The default patch, as cables. The table above is the authority (it is
// what a fresh instance loads); this list says the same thing in the form
// the tests and the panel's reset use, and a test checks the two agree.
//
//   keyboard CV1 -> OSC1, CV2 -> OSC2, CV3 -> filter (key tracking)
//   OSC1 sawtooth -> filter -> ES/VCA1 -> PAN 1
//   OSC2 saw (OUT2), an octave down -> ES/VCA2 -> PAN 2
//   +E (ES1's envelope) -> filter CV2: the filter sweep
//   keyboard TRIG1 / TRIG2 -> ES1 / ES2
//------------------------------------------------------------------------
const Cable kDefaultPatch[] = {
	{kJackKbdCv1,    kJackOsc1Cv1},
	{kJackKbdCv2,    kJackOsc2Cv1},
	{kJackKbdCv3,    kJackFilterCv1},
	{kJackOsc1Out1,  kJackFilterIn},
	{kJackEnvPlus,   kJackFilterCv2},
	{kJackKbdTrig1,  kJackEs1Trig},
	{kJackFilterOut, kJackEs1In},
	{kJackKbdTrig2,  kJackEs2Trig},
	{kJackOsc2Out2,  kJackEs2In},
	{kJackEs1Out,    kJackPan1},
	{kJackEs2Out,    kJackPan2},
	{kJackEs1EgOut,  kJackEnvIn1},
};
const int kDefaultPatchCount = static_cast<int> (sizeof (kDefaultPatch) / sizeof (kDefaultPatch[0]));

int defaultSourceOf (int receivingJack)
{
	for (int i = 0; i < kDefaultPatchCount; ++i)
		if (kDefaultPatch[i].to == receivingJack)
			return kDefaultPatch[i].from;
	return kJackNone;
}

//------------------------------------------------------------------------
const char* jackName (int jack)
{
	switch (jack)
	{
		case kJackNone:      return "-";
		case kJackKbdCv1:    return "KBD CV1";
		case kJackKbdCv2:    return "KBD CV2";
		case kJackKbdCv3:    return "KBD CV3";
		case kJackKbdTrig1:  return "KBD TRIG1";
		case kJackKbdTrig2:  return "KBD TRIG2";
		case kJackOsc1Out1:  return "OSC1 OUT1";
		case kJackOsc1Out2:  return "OSC1 OUT2";
		case kJackOsc2Out1:  return "OSC2 OUT1";
		case kJackOsc2Out2:  return "OSC2 OUT2";
		case kJackNoise:     return "NOISE";
		case kJackExtIn:     return "EXT IN";
		case kJackRingOut:   return "RING OUT";
		case kJackEnvPlus:   return "ENV +E1";
		case kJackEnvMinus:  return "ENV -E1";
		case kJackEnvPlus2:  return "ENV +E2";
		case kJackEnvMinus2: return "ENV -E2";
		case kJackEnvIn1:    return "ENV IN1";
		case kJackEnvIn2:    return "ENV IN2";
		case kJackEs1EgOut:  return "ES1 EG OUT";
		case kJackEs2EgOut:  return "ES2 EG OUT";
		case kJackFilterOut: return "FILTER OUT";
		case kJackEs1Out:    return "ES1 AUDIO OUT";
		case kJackEs2Out:    return "ES2 AUDIO OUT";
		case kJackMultOut1:  return "MULT OUT1";
		case kJackMultOut2:  return "MULT OUT2";
		case kJackMultOut3:  return "MULT OUT3";
		case kJackSumOut:    return "SUM OUT";
		case kJackMultIn:    return "MULT IN";
		case kJackSumIn1:    return "SUM IN1";
		case kJackSumIn2:    return "SUM IN2";
		case kJackSumIn3:    return "SUM IN3";
		case kJackOsc1Cv1:   return "OSC1 CV1";
		case kJackOsc1Cv2:   return "OSC1 CV2";
		case kJackOsc2Cv1:   return "OSC2 CV1";
		case kJackOsc2Cv2:   return "OSC2 CV2";
		case kJackOsc2Sync:  return "OSC2 SYNC";
		case kJackRingA:     return "RING A";
		case kJackRingB:     return "RING B";
		case kJackFilterIn:  return "FILTER IN1";
		case kJackFilterIn2: return "FILTER IN2";
		case kJackFilterCv1: return "FILTER CV1";
		case kJackFilterCv2: return "FILTER CV2";
		case kJackEs1Trig:   return "ES1 TRIG IN";
		case kJackEs1In:     return "ES1 AUDIO IN";
		case kJackEs2Trig:   return "ES2 TRIG IN";
		case kJackEs2In:     return "ES2 AUDIO IN";
		case kJackPan1:      return "PAN1";
		case kJackPan2:      return "PAN2";
		case kJackModWheel:  return "MOD WHEEL";
		default:             return "";
	}
}

//------------------------------------------------------------------------
const char* enumName (ParamID id, int position)
{
	if (isPatchParam (id))
		return (position >= 0 && position < kNumSourcePositions) ? jackName (sourceJackOfPosition (position)) : "";
	if (id == kEs1Hold || id == kEs1Trig || id == kOsc1Quant || id == kOsc2Quant)
		return position ? "On" : "Off";
	if (id == kFilterModel || id == kEs1Model || id == kEs2Model || id == kRingModel || id == kNoiseModel)
		return position ? "Original" : "Modern";
	if (id == kQuality)
		return position ? "High" : "Low";
	if (id == kNoiseColour)
		return position == 1 ? "Blue" : (position == 2 ? "Red" : "White");
	return "";
}

} // namespace Minisonic
