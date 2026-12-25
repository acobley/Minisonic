//------------------------------------------------------------------------
// Minisonic - parameter table and the patch-bay jack list
//
// SDK-FREE ON PURPOSE, like MinisonicDsp: the tests compile this with a
// plain c++ and no VST3 headers, so ParamID is our own uint32_t here (it is
// the same type as Steinberg::Vst::ParamID).
//
// THREE RANGES PER PARAMETER: normalised (0..1, what the host stores),
// plain (what the user sees) and internal (what the DSP is handed), via
// toInternal(). The DSP never sees a plain value.
//
// THE PATCH IS PARAMETERS TOO. Every jack that RECEIVES a cable - the 16
// module inputs and the 4 mult jacks - is one Enum parameter whose value is
// the jack it is plugged into (0 = nothing). So the patch is saved with the
// project, travels controller -> processor through the normal parameter
// queue (no messages, which a host may never deliver), and undo works in
// hosts that undo parameter edits. They are NOT automatable.
//------------------------------------------------------------------------

#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>

namespace Minisonic {

using ParamID = uint32_t;

//------------------------------------------------------------------------
// THE JACKS
//
// Every socket on the patch panel, in one list. The numbers are stored in
// projects (as patch-parameter positions), so APPEND, NEVER INSERT - exactly
// like the parameter ids.
//
// Kinds: an OUTPUT drives cables (any number), an INPUT takes one.
//
// MULT and SUM (Andy, 6 Dec 2026; they replaced a 4-jack summing mult):
//   MULT  IN -> OUT1, OUT2, OUT3, each an exact copy of IN
//   SUM   IN1 + IN2 + IN3 -> OUT, unity gain, not averaged, not limited
// Jacks 18..21, the old mult's, are now MULT OUT1..3 and SUM OUT, so a
// patch position (source jack number) still means the same range; the
// inputs are appended (39..42) and take over the old mult's four patch
// parameters (ids 44..47).
//------------------------------------------------------------------------
enum Jack : int
{
	kJackNone = 0,

	// ---- outputs (sources), 1..17 ----
	kJackKbdCv1,
	kJackKbdCv2,
	kJackKbdCv3,
	kJackKbdTrig1,
	kJackKbdTrig2,
	kJackOsc1Out1,
	kJackOsc1Out2,
	kJackOsc2Out1,
	kJackOsc2Out2,
	kJackNoise,
	kJackExtIn,
	kJackRingOut,
	kJackEnvPlus,
	kJackEnvMinus,
	kJackFilterOut,
	kJackEs1Out,
	kJackEs2Out,

	// ---- outputs of MULT and SUM, 18..21 (the old mult's jacks) ----
	kJackMultOut1,
	kJackMultOut2,
	kJackMultOut3,
	kJackSumOut,

	// ---- inputs, 22..37 ----
	kJackOsc1Cv1,
	kJackOsc1Cv2,
	kJackOsc2Cv1,
	kJackOsc2Cv2,
	kJackOsc2Sync,
	kJackRingA,
	kJackRingB,
	kJackFilterIn,
	kJackFilterCv1,
	kJackFilterCv2,
	kJackEs1Trig,
	kJackEs1In,
	kJackEs2Trig,
	kJackEs2In,
	kJackPan1,
	kJackPan2,

	// ---- appended inputs (after 0.1.0.0's first builds) ----
	kJackFilterIn2,         // 38: the filter's second audio input, summed with IN1
	kJackMultIn,            // 39
	kJackSumIn1,            // 40
	kJackSumIn2,            // 41
	kJackSumIn3,            // 42

	// ---- ES/VCA and ENV with no internal routing (Andy, 6 Dec 2026) ----
	kJackEs1EgOut,          // 43 output: ES1's envelope, 0..1
	kJackEs2EgOut,          // 44 output: ES2's envelope, 0..1
	kJackEnvPlus2,          // 45 output: a second +E
	kJackEnvMinus2,         // 46 output: a second -E
	kJackEnvIn1,            // 47 input: ENV's IN1, summed with IN2
	kJackEnvIn2,            // 48 input

	// ---- the modulation wheel (Andy, 25 Dec 2026) ----
	kJackModWheel,          // 49 output: MIDI CC1, 0..1

	kNumJacks
};

constexpr int kFirstOutputJack = kJackKbdCv1;
constexpr int kLastOutputJack  = kJackSumOut;
constexpr int kFirstInputJack  = kJackOsc1Cv1;
constexpr int kLastInputJack   = kJackPan2;
constexpr int kNumInputJacks   = kLastInputJack - kFirstInputJack + 1;   // the first 16 only

/** Inputs appended later, after the first block: they sit past
    kNumInputJacks, so every range test below names them too. */
constexpr int kFirstLateInputJack = kJackFilterIn2;
constexpr int kLastLateInputJack  = kJackSumIn3;
constexpr int kNumLateInputJacks  = (kLastLateInputJack - kFirstLateInputJack + 1) + 2;   // + ENV IN1, IN2

/** Outputs appended after the first block (ES EG OUTs, the second +E/-E). */
constexpr int kFirstLateOutputJack = kJackEs1EgOut;
constexpr int kLastLateOutputJack  = kJackEnvMinus2;

inline bool isOutputJack (int j) { return (j >= kFirstOutputJack && j <= kLastOutputJack) || (j >= kFirstLateOutputJack && j <= kLastLateOutputJack) || j == kJackModWheel; }
inline bool isLateInputJack (int j) { return (j >= kFirstLateInputJack && j <= kLastLateInputJack) || j == kJackEnvIn1 || j == kJackEnvIn2; }
inline bool isInputJack (int j)  { return (j >= kFirstInputJack && j <= kLastInputJack) || isLateInputJack (j); }
/** MULT and SUM's outputs: worked out when read (no module behind them). */
inline bool isPassiveOutput (int j) { return j >= kJackMultOut1 && j <= kJackSumOut; }

/** The label printed under the jack, and the name a host shows in a patch
    parameter's value ("OSC1 OUT1"). */
const char* jackName (int jack);

/** THE SOURCE POSITIONS: a patch parameter's value is a position in this
    list (0 = nothing). Positions 0..21 are jacks 0..21; the outputs added
    later follow in order. APPEND ONLY, and every append needs a new state
    version: a patch value is stored as position / (count - 1), so setState
    rescales an older stream's (migrateNormalized). Version 1 had 22
    positions, version 2 had 26. */
constexpr int kSourcePositionJacks[] = {
	0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21,
	kJackEs1EgOut, kJackEs2EgOut, kJackEnvPlus2, kJackEnvMinus2,
	kJackModWheel,
};
constexpr int kNumSourcePositions = static_cast<int> (sizeof (kSourcePositionJacks) / sizeof (kSourcePositionJacks[0]));

constexpr int sourceJackOfPosition (int position)
{
	return (position > 0 && position < kNumSourcePositions) ? kSourcePositionJacks[position] : kJackNone;
}
constexpr int positionOfSourceJack (int jack)
{
	for (int p = 1; p < kNumSourcePositions; ++p)
		if (kSourcePositionJacks[p] == jack)
			return p;
	return 0;
}

//------------------------------------------------------------------------
// THE PARAMETER IDS.  APPEND, NEVER INSERT.
//
// A parameter added in the middle renumbers every id after it, and a project
// saved by an older build then loads its values into the wrong parameters,
// quietly. New ones go immediately before kNumParams; a parameter no longer
// wanted stays in place, hidden.
//------------------------------------------------------------------------
enum Param : ParamID
{
	kOutputLevel = 0,      // LEVEL (was PHONES) - the scaffold's output trim, kept at id 0

	kKbdPort,
	kKbdTune,
	kKbdSpan,

	kOsc1Freq,
	kOsc1Mod,
	kOsc1Sig,
	kOsc2SyncLev,
	kOsc2Freq,
	kOsc2Mod,
	kOsc2Sig,

	kNoiseLevel,
	kRingLevel,

	kFilterFreq,
	kFilterResp,
	kFilterLevel,

	kEnvPlus,
	kEnvMinus,

	kEs1Attack,
	kEs1Decay,
	kEs1Level,
	kEs2Attack,
	kEs2Decay,
	kEs2Level,

	kPan1,
	kPan2,

	kEs1Hold,
	kEs1Trig,

	// ---- the patch: one per receiving jack, in jack order ----
	kPatchOsc1Cv1,
	kPatchOsc1Cv2,
	kPatchOsc2Cv1,
	kPatchOsc2Cv2,
	kPatchOsc2Sync,
	kPatchRingA,
	kPatchRingB,
	kPatchFilterIn,
	kPatchFilterCv1,
	kPatchFilterCv2,
	kPatchEs1Trig,
	kPatchEs1In,
	kPatchEs2Trig,
	kPatchEs2In,
	kPatchPan1,
	kPatchPan2,
	kPatchMultIn,           // 44..47 were the old mult's four jacks
	kPatchSumIn1,
	kPatchSumIn2,
	kPatchSumIn3,

	// ---- appended after 0.1.0.0's first builds ----
	/** DRIFT: how far the oscillators wander and how far out of tune they
	    start when the plug-in is switched on (see Drift in MinisonicDsp).
	    0 by default, so A = 440 calibration is exact unless turned up. */
	kOscDrift,

	/** FILTER IN2's cable (patch parameter for kJackFilterIn2). Patch
	    parameters for late inputs follow kFirstLatePatchParam in jack order. */
	kPatchFilterIn2,

	/** SEMI toggles: OSC n's FREQ dial snaps to equal-tempered semitones
	    of A = 440 (quantiseOscHz). Off by default: the dial is continuous. */
	kOsc1Quant,
	kOsc2Quant,

	/** ENV's two inputs (summed): ENV is no longer fed by ES1 inside. */
	kPatchEnvIn1,
	kPatchEnvIn2,

	/** FILTER MODEL (Andy, 7 Dec 2026): 0 = MODERN, the plug-in's own
	    state-variable low-pass; 1 = ORIGINAL, a model of the article's
	    diode ladder (Figs. 11-12). MODERN by default, so projects and
	    presets made before it sound as they did. */
	kFilterModel,

	/** ES/VCA MODEL (Andy, 7 Dec 2026), one per module: 0 = MODERN, the
	    plug-in's RC attack, exponential decay and linear VCA; 1 = ORIGINAL,
	    the article's (Fig. 8): straight-line ramps from the integrator,
	    the VCA's curved law, 15 ms at the fastest. MODERN by default. */
	kEs1Model,
	kEs2Model,

	/** RING MODEL (Andy, 7 Dec 2026): 0 = MODERN, an ideal A x B; 1 =
	    ORIGINAL, the SG3402 as Fig. 16 drives it: A the carrier (soft-clips
	    above the article's level), B the modulator, squared off. MODERN by
	    default. */
	kRingModel,

	/** NOISE MODEL (Andy, 7 Dec 2026): 0 = MODERN, uniform white; 1 =
	    ORIGINAL, Fig. 17's diode noise: Gaussian, a ~110 Hz high-pass and
	    the 741's ~21 kHz roll-off. NOISE COLOUR: 0 = WHITE, 1 = BLUE
	    (+3 dB/oct), 2 = RED (-6 dB/oct), after the source, level-matched.
	    MODERN and WHITE by default: nothing made before changes. */
	kNoiseModel,
	kNoiseColour,

	/** QUALITY (Andy, 7 Dec 2026): 0 = LOW, the engine at the host's rate
	    (light on CPU, for trying things out); 1 = HIGH, 4x oversampled with
	    band-limited sync (for final mixes). LOW by default: nothing made
	    before changes. */
	kQuality,

	/** EXT IN LEVEL (Andy, 8 Dec 2026): the side-chain input's trim, from
	    Off (the bottom of the travel, -48 dB) to +6 dB. 0 dB by default:
	    nothing made before changes. Like QUALITY, a plug-in setting that a
	    factory preset leaves alone. */
	kExtInLevel,

	/** BEND (Andy, 25 Dec 2026): how far the pitch-bend wheel moves the
	    keyboard's CVs at the end of its travel, 0..12 semitones, 2 by
	    default. A plug-in setting, like EXT IN LEVEL: a factory preset
	    leaves it alone. */
	kKbdBend,

	kNumParams,

	/** Standard VST3 bypass. 1000, FAR PAST THE END OF THE TABLE: kParams
	    is indexed by id, and every id is range-checked (paramDef) first. */
	kBypass = 1000,

	/** READ-ONLY OUTPUTS for the two ES lamps: each envelope's level right
	    now, 0..1. Hidden, not in the table, not saved. A message from
	    process() is silently dropped by the host's connection proxy;
	    outputParameterChanges is the route that arrives. */
	kEs1Live = 1001,
	kEs2Live = 1002,

	/** READ-ONLY OUTPUT for the EXT IN VU meter: the needle's position,
	    0..1 = 0..2 x the 0 VU level (see MinisonicDsp::extMeter). */
	kExtInMeter = 1004,   // 1003 is kProgram (MinisonicPresets.h)

	/** THE PLAYER'S WHEELS, which the host drives from MIDI pitch bend and
	    CC1 (IMidiMapping in the controller): VST3 delivers controllers as
	    parameters, never as events. Pitch bend is 0..1 with 0.5 the
	    centre, the mod wheel 0..1. Performance, not patch: not in the
	    table, not saved with the project, untouched by a preset. */
	kPitchBendWheel = 1005,
	kModWheel = 1006
};

constexpr int kParamCount = static_cast<int> (kNumParams);
constexpr int kFirstPatchParam = kPatchOsc1Cv1;
constexpr int kLastPatchParam  = kPatchPan2;   // the first block: inputs 22..37, in order
constexpr int kNumPatchParams  = kNumInputJacks;
static_assert (kLastPatchParam - kFirstPatchParam + 1 == kNumPatchParams, "one patch parameter per first-block input");

/** Late inputs and their patch parameters, which are NOT one contiguous
    run: FILTER IN2 was appended at 49, MULT/SUM reuse 44..47. */
struct LatePatch { int jack; ParamID param; };
constexpr LatePatch kLatePatches[] = {
	{ kJackFilterIn2, kPatchFilterIn2 },
	{ kJackMultIn,    kPatchMultIn },
	{ kJackSumIn1,    kPatchSumIn1 },
	{ kJackSumIn2,    kPatchSumIn2 },
	{ kJackSumIn3,    kPatchSumIn3 },
	{ kJackEnvIn1,    kPatchEnvIn1 },
	{ kJackEnvIn2,    kPatchEnvIn2 },
};
static_assert (sizeof (kLatePatches) / sizeof (kLatePatches[0]) == kNumLateInputJacks, "one patch parameter per late input");

/** The patch parameter that belongs to an input jack, or -1. */
inline int patchParamOfJack (int jack)
{
	for (const auto& l : kLatePatches)
		if (l.jack == jack)
			return static_cast<int> (l.param);
	if (jack >= kFirstInputJack && jack <= kLastInputJack)
		return kFirstPatchParam + (jack - kFirstInputJack);
	return -1;
}

/** The input jack a patch parameter belongs to. */
inline int jackOfPatchParam (ParamID id)
{
	for (const auto& l : kLatePatches)
		if (l.param == id)
			return l.jack;
	const int i = static_cast<int> (id) - kFirstPatchParam;
	if (i < 0 || i >= kNumPatchParams)
		return kJackNone;
	return kFirstInputJack + i;
}

inline bool isPatchParam (ParamID id) { return jackOfPatchParam (id) != kJackNone; }

//------------------------------------------------------------------------
enum class ParamType
{
	Float,   // linear plain <-> internal; stepped if stepCount > 0
	Log,     // logarithmic; both ends > 0
	Bool,
	Enum     // stepCount + 1 named positions
};

struct ParamDef
{
	ParamID     id;
	const char* title;          // shown by the host - NEVER null
	const char* units;          // likewise
	ParamType   type;
	double      plainMin;
	double      plainMax;
	double      plainDefault;
	double      internalMin;
	double      internalMax;
	int         stepCount;      // 0 = continuous

	/** A Float with a step count moves in whole steps (KBD BEND). */
	double stepped (double normalized) const
	{
		return (type == ParamType::Float && stepCount > 0)
		           ? std::floor (normalized * stepCount + 0.5) / stepCount : normalized;
	}

	double toPlain (double normalized) const
	{
		normalized = stepped (normalized);
		if (type == ParamType::Log)
			return plainMin * std::pow (plainMax / plainMin, normalized);
		const double v = plainMin + normalized * (plainMax - plainMin);
		if (type == ParamType::Enum || type == ParamType::Bool)
			return std::floor (v + 0.5);
		return v;
	}

	double toNormalized (double plain) const
	{
		if (type == ParamType::Log)
		{
			if (plain <= plainMin) return 0.0;
			if (plain >= plainMax) return 1.0;
			return std::log (plain / plainMin) / std::log (plainMax / plainMin);
		}
		if (plainMax == plainMin)
			return 0.0;
		const double n = (plain - plainMin) / (plainMax - plainMin);
		return n < 0.0 ? 0.0 : (n > 1.0 ? 1.0 : n);
	}

	double toInternal (double normalized) const
	{
		normalized = stepped (normalized);
		if (type == ParamType::Bool)
			return (normalized < 0.5) ? 0.0 : 1.0;
		if (type == ParamType::Log)
			return internalMin * std::pow (internalMax / internalMin, normalized);
		const double v = internalMin + normalized * (internalMax - internalMin);
		if (type == ParamType::Enum)
			return std::floor (v + 0.5);
		return v;
	}

	double defaultNormalized () const { return toNormalized (plainDefault); }
};

extern const ParamDef kParams[kNumParams];

inline bool isTableParam (ParamID id) { return id < static_cast<ParamID> (kNumParams); }

/** A setting of the plug-in, not of the patch: a factory preset leaves it
    as it is (QUALITY: choosing a sound does not change the CPU it costs). */
/** EXT IN LEVEL at or below this is Off (silence), not -48 dB. */
constexpr double kExtInOffDb = -47.95;

inline bool isGlobalSetting (ParamID id) { return id == kQuality || id == kExtInLevel || id == kKbdBend; }

/** THE ONLY PLACE kParams IS INDEXED. Anything outside the table gets
    entry 0 rather than a read off the end. */
inline const ParamDef& paramDef (ParamID id)
{
	return kParams[isTableParam (id) ? id : 0];
}

/** A patch parameter's normalised value for a source JACK, and back. */
inline double patchNormalized (int sourceJack)
{
	return static_cast<double> (positionOfSourceJack (sourceJack)) / static_cast<double> (kNumSourcePositions - 1);
}
inline int patchSourceOf (double normalized)
{
	const int s = static_cast<int> (std::floor (normalized * (kNumSourcePositions - 1) + 0.5));
	return sourceJackOfPosition ((s < 0) ? 0 : (s >= kNumSourcePositions ? kNumSourcePositions - 1 : s));
}

/** The state stream: version 2 since the source positions grew past 22, 3
    since they grew past 26 (MOD WHEEL). A value from an older stream, made
    current (patch positions rescaled; everything else unchanged). Both
    setState and setComponentState use it. */
constexpr int kStateVersion = 3;
static_assert (kNumSourcePositions == 27, "source positions changed: new kStateVersion, and migrateNormalized must know the old count");
inline double migrateNormalized (int version, ParamID id, double normalized)
{
	if (version < 3 && isPatchParam (id))
	{
		const int oldLast = (version < 2) ? 21 : 25;   // the last position it had
		const int oldPos = static_cast<int> (std::floor (normalized * oldLast + 0.5));
		return patchNormalized ((oldPos >= 0 && oldPos <= oldLast) ? sourceJackOfPosition (oldPos) : kJackNone);
	}
	return normalized;
}

//------------------------------------------------------------------------
// CALIBRATION: A = 440.
//
// The keyboard puts out 0 V at A4 (MIDI note 69), so an oscillator whose
// FREQ dial reads 440 Hz, with TUNE centred and SPAN at 1.00 (A to A on the
// keyboard is one octave at the oscillator), plays concert pitch. The CAL
// button on each oscillator puts those three controls there - one place,
// read by the DSP, the panel and the tests.
//------------------------------------------------------------------------
constexpr int    kCalibrationNote = 69;      // A4
constexpr double kCalibrationHz   = 440.0;
constexpr double kCalibrationTune = 0.0;     // st: TUNE centred
constexpr double kCalibrationSpan = 1.0;     // A-A is one octave

/** The pitch-bend wheel's 0..1 as -1..+1. MIDI's centre, 8192 of 16383, is
    not quite 0.5, so anything within one step of the middle is exactly 0:
    A = 440 stays exact with the wheel at rest. */
inline double bendOf (double normalized)
{
	const double b = 2.0 * normalized - 1.0;
	if (!(std::fabs (b) > 1.5 / 16383.0))
		return 0.0;
	return b < -1.0 ? -1.0 : (b > 1.0 ? 1.0 : b);
}

/** The SEMI toggle: an oscillator FREQ in Hz moved to the nearest
    equal-tempered semitone of A = 440. Both the DSP and the readout use it. */
inline double quantiseOscHz (double hz)
{
	if (!(hz > 0.0))
		return hz;
	const double semis = std::floor (12.0 * std::log2 (hz / kCalibrationHz) + 0.5);
	return kCalibrationHz * std::exp2 (semis / 12.0);
}

/** "A4", "C#3"...: the note a frequency is nearest to (A4 = 440). */
inline void noteNameOf (double hz, char* out, int size)
{
	static const char* const names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
	const int midi = static_cast<int> (std::floor (12.0 * std::log2 (hz / kCalibrationHz) + 0.5)) + kCalibrationNote;
	const int octave = (midi >= 0 ? midi / 12 : (midi - 11) / 12) - 1;
	const int n = ((midi % 12) + 12) % 12;
	std::snprintf (out, static_cast<size_t> (size), "%s%d", names[n], octave);
}

/** Enum position names, for the controller's toString and the panel. */
const char* enumName (ParamID id, int position);

//------------------------------------------------------------------------
// THE DEFAULT PATCH: what makes sound out of the box. Also used by the
// tests and by the panel's "default patch" reset.
//------------------------------------------------------------------------
struct Cable { int from; int to; };   // from = source jack, to = receiving jack

extern const Cable kDefaultPatch[];
extern const int   kDefaultPatchCount;

/** The default source of a receiving jack under kDefaultPatch (0 = none). */
int defaultSourceOf (int receivingJack);

} // namespace Minisonic
