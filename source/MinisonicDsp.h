//------------------------------------------------------------------------
// Minisonic - the synthesiser, SDK-free
//
// NO SDK HEADER MAY ENTER THIS FILE OR ITS .cpp. They compile with a plain
// `c++ -std=c++17`, so tests/DspTests.cpp can measure the sound before
// anything is built, and anything the panel shows that the DSP computes
// comes from a function here that both sides call.
//
// WHAT IT IS. Not an emulation of the 1975 Practical Electronics circuit,
// but the same set of modules - keyboard, two oscillators, noise, ring
// modulator, filter, an envelope with +E/-E outputs, two envelope
// shaper/VCAs and two panners - wired the way Andy's own unit was: every
// module input and output is a jack on a patch panel, and NOTHING IS
// CONNECTED INTERNALLY. If a cable is not patched, the input reads 0.
//
// ONE SAMPLE AT A TIME, IN A FIXED ORDER. Each sample the modules run in
// signal order (keyboard, noise, envelopes, oscillators, ring, filter,
// VCAs, panners), each reading its inputs from the jack values written so
// far. A cable that runs backwards in that order - ES1 OUT into OSC1 CV2,
// say - therefore carries the previous sample's value: a one-sample delay,
// like any digital feedback path, and the reason feedback patches are
// stable rather than undefined.
//------------------------------------------------------------------------

#pragma once

#include "MinisonicParams.h"
#include "HalfBand.h"

#include <cstdint>

namespace Minisonic {

constexpr double kPi = 3.14159265358979323846;

/** The panel's ES lamps and the tests read this: how ES n's envelope
    maps to the lamp's brightness. 0..1 in, 0..1 out. */
inline double lampBrightness (double envelope)
{
	return envelope <= 0.0 ? 0.0 : (envelope >= 1.0 ? 1.0 : std::sqrt (envelope));
}

/** True when the PORT dial is far enough off its stop to glide at all. */
inline bool portamentoOn (double seconds) { return seconds > 0.0015; }

//------------------------------------------------------------------------
/** A one-pole smoother for a knob, so a move is never a step. */
struct Smoothed
{
	double current = 0.0;
	double target  = 0.0;
	void set (double v) { target = v; }
	void snap () { current = target; }
	/** One step towards the target. Lands on it exactly once within 1e-12,
	    so a smoother heading for 0 never decays into denormals (in a host
	    that does not flush them, and in the tests). */
	double step (double coeff)
	{
		const double d = target - current;
		current = (std::fabs (d) < 1e-12) ? target : current + d * coeff;
		return current;
	}
};

/** Schmitt-trigger gate reader: high above 0.5, low below 0.25, so a
    slow CV or an audio wave makes clean edges. */
struct GateReader
{
	bool high = false;
	bool read (double v)
	{
		if (high) { if (v < 0.25) high = false; }
		else      { if (v > 0.5)  high = true; }
		return high;
	}
};

//------------------------------------------------------------------------
class MinisonicDsp
{
public:
	MinisonicDsp ();

	void setSampleRate (double sampleRate);

	/** Clear every oscillator, filter and envelope, and jump every knob
	    to its target. After setState, or the knobs glide from the last
	    project's values. Also rewinds the noise and drift streams to their
	    seeds and the keyboard CV to its start note, so the same input after
	    a reset gives the same output (only DRIFT's warm-up, which a reset
	    does not restart, can make two passes differ). */
	void reset ();

	/** A table parameter's INTERNAL value (ParamDef::toInternal). Patch
	    parameters are accepted here too: the internal value is the source
	    jack. */
	void setParam (ParamID id, double internal);

	/** Plug receiving jack `to` (an input or a mult jack) into source
	    jack `from` (an output or a mult jack; 0 unplugs). At once, unless
	    `crossfade`: then the input slides from its old source to the new
	    one over kPatchFadeSeconds, so moving a cable does not click (the
	    host's patch parameters come this way, through setParam). */
	void setPatch (int to, int from, bool crossfade = false);
	int  patchSource (int to) const;

	void noteOn (int pitch);
	void noteOff (int pitch);
	void allNotesOff ();

	/** The player's wheels. Pitch bend, -1..+1, moves all three keyboard
	    CVs by up to KBD BEND (after SPAN, so in true semitones); the mod
	    wheel, 0..1, is the MOD WHEEL jack and does nothing unless patched.
	    Both glide over the knobs' 10 ms. reset() leaves them where the
	    player has them, as it does a held key. */
	void setPitchBend (double bend)  { mBend.set (bend); }
	void setModWheel (double amount) { mModWheel.set (amount); }

	/** Render n samples. Never allocates. `ext`, if given, is n samples of
	    the plug-in's audio input (mixed to mono): the EXT IN jack. Without
	    it EXT IN reads 0. */
	void render (float* left, float* right, int numSamples, const float* ext = nullptr);

	/** The EXT IN VU meter's needle: the signal after EXT IN LEVEL, with a
	    VU meter's ballistics (300 ms to 99 %, 1.5 % overshoot), in VU
	    units: 1.0 = 0 VU = a -18 dBFS sine (peak), the usual alignment. */
	double extMeter () const { return mVuPos; }

	/** ES1 / ES2's envelope right now, 0..1 - for the lamps. */
	double envelope (int es) const { return (es == 0) ? mEs[0].eg : mEs[1].eg; }

	/** A jack's value after the last sample rendered. For the tests: an
	    input jack reads what is patched into it. */
	double jackValue (int jack) const;

	bool gateHeld () const { return mHeldCount > 0; }

	/** Oscillator o's drift right now, in cents (0 when DRIFT is 0). */
	double driftCents (int o) const { return (o == 0 ? mDrift[0] : mDrift[1]).cents; }

private:
	struct Osc
	{
		double phase = 0.0;      // the integrator's ramp: 0 = discharged, 1 = the comparator's threshold
		double lastSync = 0.0;   // the SYNC input last sample, to find its reset step
		bool   syncArmed = true; // a step fires one spike; re-armed once the input rises again
		double dcX = 0.0, dcY = 0.0;   // the output coupling capacitor (a one-pole high-pass)
		// HIGH QUALITY sync: the smoothing either side of a reset or spike.
		double syncPre = 0.0, syncPost = 0.0, carry = 0.0, resetTo = 0.0, resetFrac = 0.0;
		bool   syncReset = false, skipPostBlep = false;
	};
	bool   mOsc1Wrapped = false;       // OSC1 wrapped during this sample's step
	double mOsc1WrapFraction = 0.0;    // and how far into it

	/** DRIFT. Real oscillators are never quite still: the pitch wanders
	    by a few cents as components warm and cool, and a cold instrument
	    starts audibly out and settles as it warms up. Two parts, per
	    oscillator, each its own random stream so the two never move
	    together:

	      wander   a new random target every 0.4 to 2.4 s, smoothed by two
	               one-poles (1.2 s) into a slow, smooth meander, +-1
	      warm-up  a random start offset, sharp or flat, decaying with a
	               time constant of kWarmUpTau - under a cent of a 30-cent
	               start by two minutes

	    The warm-up clock starts when the DSP is created (the plug-in is
	    "switched on") and is NOT restarted by reset(), so loading a
	    project does not make a warm instrument cold again. */
	struct Drift
	{
		uint32_t rng = 1;
		double target = 0.0;
		double stage1 = 0.0;
		double wander = 0.0;
		int    samplesToNext = 0;
		double warmStart = 0.0;     // -1..+1, signed
		double cents = 0.0;
		double nextRandom ();       // -1..+1
	};

	struct Es
	{
		double env = 0.0;
		double attackCoeff = 0.0;
		double decayCoeff  = 0.0;
		double attackSec = 0.004;
		double decaySec  = 0.45;
		GateReader gate;

		// ORIGINAL (Fig. 8): IC11 integrates at a constant rate, so the
		// envelope is straight ramps - per-sample steps up and down.
		double ramp = 0.0;
		double rampUp = 0.0;
		double rampDown = 0.0;

		// What the module puts out, MODERN and ORIGINAL crossfaded by its
		// MODEL switch: EG OUT (and the lamp), and the VCA's gain.
		double eg = 0.0;
		double gain = 0.0;
	};

	struct Filter
	{
		double ic1 = 0.0;
		double ic2 = 0.0;
		double process (double x, double cutoffHz, double response, double sampleRate);
	};

	double readInput (int jack) const;
	double passiveValue (int outputJack) const;
	void   updateEsCoeffs (Es& es);
	void   updatePortCoeff ();
	double kbdTargetVolts () const;
	void   updateOscFreq (int o);
	void   rewindRandom ();

	double mSampleRate = 44100.0;   // the INTERNAL rate: mHostRate x mOs
	double mHostRate = 44100.0;
	/** QUALITY: 1 = LOW (the engine at the host's rate), 4 = HIGH (4x
	    oversampled, band-limited sync). Changed between blocks. */
	int mOs = 1, mOsRequested = 1;
	HalfBand::FirUpsampler2x mUp1, mUp2;   // EXT IN: linear phase, so its waveform is kept
	HalfBand::Upsampler2x<12> mNoiseUp1[2];   // the noise (white, Gaussian): made at the host's rate
	HalfBand::Upsampler2x<6> mNoiseUp2[2];
	HalfBand::Downsampler2x<12> mDown1[2];
	HalfBand::Downsampler2x<6> mDown2[2];
	HalfBand::GuardLowpass mGuard[2];   // between them: see HalfBand.h
	void applyRate ();
	void tick (double extIn, double whiteIn, double gaussIn, double& outL, double& outR);
	double mCouplingR = 0.0;   // the coupling capacitor's pole, per sample
	double mSmoothCoeff = 0.0;

	// ---- EXT IN LEVEL and its VU meter, at the host's rate ----
	Smoothed mExtGain { 1.0, 1.0 };   // unity until EXT IN LEVEL says otherwise
	double mHostSmoothCoeff = 0.0;
	double mVuPos = 0.0, mVuVel = 0.0;   // the needle: position (VU units) and speed

	// ---- the patch: source jack for each receiving jack ----
	int mSource[kNumJacks] = {};
	// A cable being moved: the source it came from, and how far it has
	// gone, 0..1 (1 = done). mFading counts the jacks still on their way.
	int    mOldSource[kNumJacks] = {};
	double mOldHeld[kNumJacks] = {};      // when moved again mid-slide: where it was
	bool   mOldIsHeld[kNumJacks] = {};
	double mFade[kNumJacks] = {};
	int    mFading = 0;
	double mFadeStep = 0.0;   // per internal sample
	double sourceValue (int src) const;
	void   advancePatchFades ();

	// ---- jack values (outputs written each sample) ----
	double mJack[kNumJacks] = {};
	// MULT (0) and SUM (1): re-entry guard and last value, for loops.
	mutable bool   mPassiveBusy[2] = { false, false };
	mutable double mPassiveLast[2] = { 0.0, 0.0 };

	// ---- keyboard ----
	static constexpr int kMaxHeld = 32;
	int    mHeld[kMaxHeld] = {};
	int    mHeldCount = 0;
	static constexpr int kStartNote = 60;   // the keyboard CV before any key (and after a reset)
	int    mLastNote = kStartNote;
	double mKbdVolts = 0.0;
	double mPortSec = 0.001;
	double mPortCoeff = 1.0;
	Smoothed mTune, mSpan;
	Smoothed mBend, mBendRange, mModWheel;

	// ---- modules ----
	Osc mOsc[2];
	Drift mDrift[2];
	Smoothed mDriftAmount;
	double mDriftSmoothCoeff = 0.0;
	double mWarmSeconds = 0.0;
	Smoothed mOscFreqOct[2], mOscMod[2], mOscSig[2], mSyncLev;
	double mOscFreqHz[2] = { kCalibrationHz, kCalibrationHz / 2.0 };   // the dial, unquantised
	bool   mOscQuant[2] = { false, false };
	static constexpr uint32_t kNoiseSeed = 0x9E3779B9u, kGaussSeed = 0x6C8E9CF5u;
	uint32_t mNoiseState = kNoiseSeed;
	Smoothed mNoiseLevel, mRingLevel, mRingModel;

	/** A first-order section (bilinear, prewarped): the noise's shaping. */
	struct FirstOrder
	{
		double b0 = 1.0, b1 = 0.0, a1 = 0.0, x1 = 0.0, y1 = 0.0;
		double process (double x)
		{
			const double y = b0 * x + b1 * x1 - a1 * y1;
			x1 = x;
			y1 = y;
			return y;
		}
		void clear () { x1 = y1 = 0.0; }
	};
	/** NOISE MODEL ORIGINAL (Fig. 17): Gaussian diode noise from its own
	    random stream (so MODERN's stays as it was), the input cap's
	    ~110 Hz high-pass and the 741's ~21 kHz roll-off. NOISE COLOUR:
	    WHITE, BLUE (+3 dB/oct, six pole-zero pairs) or RED (-6 dB/oct, one
	    pole at 40 Hz), after the source, each level-matched to its
	    model's WHITE (mColourGain, worked out per sample rate). */
	static constexpr int kBlueSections = 6;
	uint32_t mGaussState = kGaussSeed;
	FirstOrder mNoiseHp, mNoiseLp, mBlue[kBlueSections], mRed;
	Smoothed mNoiseModel, mNoiseColour[3];
	double mColourGain[2][3] = { { 1.0, 1.0, 1.0 }, { 1.0, 1.0, 1.0 } };
	void updateNoiseCoeffs ();
	/** ORIGINAL: the article's diode ladder (Figs. 11-12), see
	    MinisonicDsp.cpp. Runs alongside the state-variable filter all the
	    time, so the FILTER MODEL switch crossfades without a click. */
	struct Ladder
	{
		double v[4] = { 0.0, 0.0, 0.0, 0.0 };   // the four capacitors
		double u = 0.0;                         // the drive into the ladder, last sample
		double process (double x, double resonanceHz, double response, double sampleRate);
	};

	Filter mFilter;
	Ladder mLadder;
	Smoothed mFilterFreqOct, mFilterResp, mFilterLevel, mFilterModel;
	Smoothed mEnvPlus, mEnvMinus;
	Es mEs[2];
	Smoothed mEsLevel[2];
	Smoothed mEsModel[2];
	bool mHold = false;
	bool mTrigButton = false;
	Smoothed mPan[2];
	Smoothed mOutGain;
};

} // namespace Minisonic
