//------------------------------------------------------------------------
// Minisonic - the synthesiser, SDK-free (see MinisonicDsp.h)
//------------------------------------------------------------------------

#include "MinisonicDsp.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>

namespace Minisonic {

namespace {

/** Knob smoothing: a 10 ms time constant. Long enough that a jump in a
    level is not a click, short enough that a dial feels connected. */
constexpr double kSmoothSeconds = 0.010;
// A patch cable moved from the host (or the panel) crossfades between its
// old and new source over this long: short enough to sound like a switch,
// long enough not to click.
constexpr double kPatchFadeSeconds = 0.005;
// And before it starts to slide, it waits this long for the cable to stop
// moving. A cable swept through the sources (an automation ramp across all
// 26) would otherwise pass through every one on the way, KBD CV and the
// envelopes' DC included, and hit the rails. Each move restarts the wait,
// so a sweep holds the input where it was and then slides once to where
// the cable ends up.
constexpr double kPatchSettleSeconds = 0.003;

/** THE VU METER (IEC 60268-17): a needle that, from rest, reaches 99 % of
    a step in 300 ms and overshoots by about 1.5 % - a second-order
    movement, damping 0.8 at 13.2 rad/s - driven by the full-wave rectified
    signal. 0 VU is a sine at -18 dBFS peak; the rectifier's average is
    scaled so a sine reads its RMS. */
constexpr double kVuOmega = 13.2;
constexpr double kVuDamping = 0.8;
constexpr double kVuZeroRms = 0.12589254117941673 / 1.4142135623730951;   // -18 dBFS sine
constexpr double kVuRectifierToRms = 3.14159265358979323846 / (2.0 * 1.4142135623730951);


/** The highest frequency an oscillator or the filter is allowed to reach,
    as a fraction of the sample rate. Past it the polyBLEP correction and
    the bilinear filter both stop meaning anything. */
constexpr double kMaxFreqFraction = 0.45;

/** The ES envelope is an RC charge toward a target ABOVE full scale, cut
    off at 1 - an analogue attack's shape, convex rather than a ramp. */
constexpr double kAttackTarget = 1.3;

/** DRIFT at 100 %: the wander's reach and the warm-up's worst start, in
    cents, and the warm-up's time constant. 30 cents x e^(-120/30) is 0.55
    cents: settled, by ear, in two minutes. */
constexpr double kWanderCents = 6.0;
constexpr double kWarmUpCents = 30.0;
constexpr double kWarmUpTau   = 30.0;
constexpr double kWanderSmoothSeconds = 1.2;

/** THE VCO, after G.D. Shaw's Fig. 4 (PE Minisonic Mk II, 1975). The core
    is an integrator ramping up to a comparator threshold, reset by a FET:
    a rising sawtooth, nominally 1 V peak to peak. Both of the hardware's
    outputs (MOD LEVEL and SIG LEVEL) carry that same saw through a 22 uF
    coupling capacitor into a 10k pot, so OUT1 and OUT2 here are the same
    saw, AC-coupled at the same corner (Andy, 7 Dec 2026). */
constexpr double kCouplingHz = 0.72;   // 1 / (2 pi x 10k x 22 uF)

/** SYNC, as the hardware does it: VCO1's comparator fires as it resets,
    and that pulse - through D1, R79 and the SYNC pot VR16, at most 4.75 V
    - lands on VCO2's integrator as a spike on top of its ~1 V ramp. VCO2
    resets only if ramp + spike reaches its threshold. So a small spike
    only fires the reset near the end of a cycle: VCO2 pulls into lock at a
    whole-number ratio and its saw stays clean (Fig. 5's 8th, 7th and 3rd
    harmonic locks). More spike, lower ratio and a shorter ramp; a spike of
    a whole ramp height or more resets it every time - hard sync. */
constexpr double kSyncSpikeMax = 4.75;      // the spike at full SYNC LEV, in ramp heights (4.75 V / 1 V)
/** What fires a spike: the input dropping by more than this in one
    sample - a saw's reset (or a gate's release). Small, so OSC1 still
    syncs OSC2 with its SIG turned almost off: on the hardware the sync
    came from the comparator, whatever the SIG pot said. */
constexpr double kSyncStep = 0.05;
/** The spike also shows on VCO2's output where it does not reset it (the
    small spikes in Fig. 5). It is a few microseconds wide - an estimate;
    the article gives none - so it is drawn as one sample of the same area. */
constexpr double kSpikeSeconds = 2.0e-6;

/** ES/VCA ORIGINAL (Fig. 8; Andy, 7 Dec 2026). IC11 is a linear
    integrator on a 10 uF capacitor, charged and discharged through the
    ATTACK and DECAY pots (each with 1k in series): straight-line ramps,
    and - from those values - about 10-20 ms at the fastest (an estimate
    from the parts list; the article gives no times). */
constexpr double kOriginalEsMinSeconds = 0.015;
/** TR7 turns the straight ramp into the MFC6040's control current and,
    the article says, "the linear envelope of IC11 is converted into a
    negative exponential characteristic": the gain rises fast and levels
    off, so an attack swells then plateaus and a decay holds its level and
    then drops away. The article gives no figure; this curve is by ear. */
constexpr double kOriginalVcaCurve = 3.0;
inline double originalVcaGain (double ramp)
{
	return (1.0 - std::exp (-kOriginalVcaCurve * ramp)) / (1.0 - std::exp (-kOriginalVcaCurve));
}

/** RING ORIGINAL (Fig. 16 and the SG3402 datasheet; Andy, 7 Dec 2026).
    The SG3402 is a Gilbert-cell multiplier. A is the carrier (pin 7, VCO1
    through R128/R131, 40-80 mV): its input pair is degenerated, so linear
    at that level. B is the modulator (the control pins, VCO2 + EXT through
    R129/R132, 200-500 mV): that pair is not degenerated and the datasheet
    (Fig. 2) has its gain saturating by +-120 mV, about tanh (V / 70 mV).
    So the modulator is overdriven several times and squared off:
    out = carrier x tanh (5 x B), where a full-level saw (1.0) on B is
    350 mV at the chip. The output follows A's level and barely B's. */
constexpr double kRingModulatorDrive = 5.0;
/** The carrier side's headroom. At the article's setting (VCO level at
    three-quarters, A = 0.75 here) each output pin swings 1.5 V; the chip
    gives about 1.8 V into the 741's 47k (datasheet Fig. 6), so a louder
    carrier soft-clips, never past 4/3 of nominal (1.0 here). */
constexpr double kRingCarrierKnee = 0.75;
constexpr double kRingCarrierCeiling = 1.0;
inline double originalRing (double a, double b)
{
	const double m = std::fabs (a);
	double c = a;
	if (m > kRingCarrierKnee)
	{
		constexpr double span = kRingCarrierCeiling - kRingCarrierKnee;
		const double out = kRingCarrierKnee + span * std::tanh ((m - kRingCarrierKnee) / span);
		c = (a < 0.0) ? -out : out;
	}
	return c * std::tanh (kRingModulatorDrive * b);
}

/** NOISE ORIGINAL (Fig. 17; Andy, 7 Dec 2026, option (b)). C35 (0.01 uF)
    into R140 || R139a (about 140k) is a ~110 Hz high-pass; IC17, a 741 at a
    gain of 48, has about 21 kHz of bandwidth. The output's C38 into the
    10k LEVEL pot (a 1.6 kHz cut) is left out at Andy's choice. */
constexpr double kNoiseHpHz = 110.0;
constexpr double kNoiseLpHz = 21000.0;
/** NOISE COLOUR. BLUE: zeros at 10 Hz x 4^k, poles an octave above each,
    so +3 dB/oct (within about 0.5 dB) from 10 Hz to 20 kHz. RED: one pole
    at 40 Hz, -6 dB/oct above it. Each colour is scaled to the same RMS
    (above 20 Hz) as its model's WHITE, which puts RED about level with
    WHITE at 1 kHz. */
constexpr double kBlueLowestZeroHz = 10.0;
constexpr double kRedPoleHz = 40.0;
constexpr double kColourMatchHpHz = 20.0;

/** A bilinear first-order section (s + wz) / (s + wp), prewarped; wz = 0
    is a high-pass, and a negative wz means a low-pass wp / (s + wp). Both
    corners are kept under 0.45 x the sample rate. */
template <typename Section>
void designFirstOrder (Section& f, double zeroHz, double poleHz, double sampleRate)
{
	const double K = 2.0 * sampleRate;
	auto warp = [&] (double hz) {
		return K * std::tan (3.14159265358979323846 * std::min (hz, 0.45 * sampleRate) / sampleRate);
	};
	const double wp = warp (poleHz);
	const double d = K + wp;
	if (zeroHz < 0.0)
	{
		f.b0 = wp / d;
		f.b1 = wp / d;
	}
	else
	{
		const double wz = (zeroHz > 0.0) ? warp (zeroHz) : 0.0;
		f.b0 = (K + wz) / d;
		f.b1 = (wz - K) / d;
	}
	f.a1 = (wp - K) / d;
}

/** One sample of uniform noise in [-1, 1) from an xorshift stream. */
inline double xorshiftUniform (uint32_t& state)
{
	state ^= state << 13;
	state ^= state >> 17;
	state ^= state << 5;
	return static_cast<double> (state) * (2.0 / 4294967296.0) - 1.0;
}

/** HIGH QUALITY (Andy, 7 Dec 2026): the engine runs at 4x the host's
    rate, between two half-band stages each way (HalfBand.h). Stage 1
    (host <-> 2x) is sharp: 12 coefficients, flat to 20 kHz at 44.1 and
    48 kHz, aliases down by 90 dB or more. Stage 2 (2x <-> 4x) has room
    to spare: 6 coefficients, 100 dB. These take the outputs down. */
constexpr double kHalfBand1Transition = 0.04;
constexpr double kHalfBand2Transition = 0.1;
constexpr int kHighQualityFactor = 4;
/** EXT IN goes up through LINEAR-phase FIR half-bands instead (79 and 23
    taps, Kaiser, 100 dB): the IIR's phase shift near the top changes the
    waveform, and the ring and the filter's drive would make different
    harmonics of it. EXT IN is about 0.45 ms late in HIGH QUALITY. */
constexpr int kExtUpTaps1 = 79;
constexpr int kExtUpTaps2 = 23;
constexpr double kExtUpAttenuationDb = 100.0;

/** polyBLEP: the band-limiting correction at a waveform step. */
inline double polyBlep (double t, double dt)
{
	if (t < dt)
	{
		t /= dt;
		return t + t - t * t - 1.0;
	}
	if (t > 1.0 - dt)
	{
		t = (t - 1.0) / dt;
		return t * t + t + t + 1.0;
	}
	return 0.0;
}

/** LOW QUALITY's band-limited step: a windowed-sinc BLEP reaching
    kBlepHalf samples either side of the saw's reset (polyBLEP reaches
    one), Blackman window, cut off at 0.40 of the sample rate. Measured
    (Andy's test rig case, default patch, C8 at 44.1 kHz): worst alias
    -37.6 dBc instead of polyBLEP's -24.7, with the top end as bright as
    before (within 1 dB to 13 kHz). The samples before a reset are
    predicted from the phase and this sample's increment. Above
    1 / (2 kBlepHalf) of the sample rate the windows of neighbouring
    resets would overlap: polyBLEP there. HIGH QUALITY keeps polyBLEP (at
    4x it is already clean, and its sync smoothing is built on it). */
constexpr int kBlepHalf = 4;
constexpr double kBlepCutoff = 0.40;   // of the sample rate
constexpr int kBlepRes = 2048;       // table points per sample
struct BlepTable
{
	double r[kBlepHalf * kBlepRes + 2];   // residual for x = 0 .. kBlepHalf samples AFTER the step
	BlepTable ()
	{
		// h(x) = Blackman-windowed sinc, x in [-K, K]; S = its running
		// integral normalised to 1; residual after the step = S - 1, and
		// by symmetry before it = 1 - S(-x) ... = -(residual after)(-x).
		const int n = 2 * kBlepHalf * kBlepRes;
		static double h[2 * kBlepHalf * kBlepRes + 1];
		double sum = 0.0;
		for (int i = 0; i <= n; ++i)
		{
			const double x = (i - n / 2) / static_cast<double> (kBlepRes);
			const double a = 2.0 * kBlepCutoff * x;
			const double sinc = (a == 0.0) ? 1.0 : std::sin (kPi * a) / (kPi * a);
			const double w = 0.42 + 0.5 * std::cos (kPi * x / kBlepHalf) + 0.08 * std::cos (2.0 * kPi * x / kBlepHalf);
			h[i] = sinc * w;
			sum += h[i];
		}
		double acc = 0.0;
		for (int i = 0; i <= n; ++i)
		{
			acc += h[i] / sum;
			if (i >= n / 2)
				r[i - n / 2] = acc - 0.5 * h[i] / sum - 1.0;
		}
		r[kBlepHalf * kBlepRes + 1] = 0.0;
	}
	double after (double x) const   // x >= 0 samples after the step
	{
		if (x >= kBlepHalf) return 0.0;
		const double f = x * kBlepRes;
		const int i = static_cast<int> (f);
		return r[i] + (r[i + 1] - r[i]) * (f - i);
	}
};
inline double blepSinc (double t, double dt)
{
	static const BlepTable table;
	// Faded into polyBLEP over the last fifth below the limit, so a note
	// gliding up through it does not change character in one step.
	const double use = std::min (1.0, std::max (0.0, (1.0 - dt * 2 * kBlepHalf) * 5.0));
	if (use <= 0.0)
		return polyBlep (t, dt);
	// polyBLEP's sign: what is SUBTRACTED, for a fall of 2, is 2 x the
	// residual after the reset and -2 x the mirrored residual before it.
	const double sinc = 2.0 * table.after (t / dt) - 2.0 * table.after ((1.0 - t) / dt);
	return (use >= 1.0) ? sinc : polyBlep (t, dt) + (sinc - polyBlep (t, dt)) * use;
}

inline double clampd (double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

/** A NaN or infinity anywhere in a feedback patch would latch for ever;
    anything not finite becomes 0. Relies on the build NOT using
    -ffinite-math-only (see PORT_FINITE_MATH_FLAGS in CMakeLists.txt). */
inline double finite (double v) { return std::isfinite (v) ? v : 0.0; }

/** A sample for the host: finite, and a value too small for a float to
    hold normally (a filter's tail ringing out) goes out as 0. */
inline float toOutput (double v)
{
	v = finite (v);
	return static_cast<float> (std::fabs (v) < 1e-30 ? 0.0 : v);
}

/** THE SUPPLY RAILS. A patch can feed any output back into any input, and
    some loops have gain above one (ring out into ring A, the filter into
    itself) - in hardware they stop at the rails. Every module that can
    gain does the same here: untouched up to +-2 (twice the nominal audio
    level, so normal patches never meet it), then a smooth knee that never
    passes +-4. The knee joins with the same slope, so there is no edge. */
inline double rail (double v)
{
	constexpr double kKnee = 2.0;
	const double a = std::fabs (v);
	if (!(a > kKnee))
		return finite (v);
	const double out = kKnee + kKnee * std::tanh ((a - kKnee) / kKnee);
	return (v < 0.0) ? -out : out;
}

} // anonymous namespace

//------------------------------------------------------------------------
MinisonicDsp::MinisonicDsp ()
{
	// Every parameter to its table default, so an engine nobody configures
	// still plays the default patch.
	mUp1.design (kExtUpTaps1, kExtUpAttenuationDb);
	mUp2.design (kExtUpTaps2, kExtUpAttenuationDb);
	for (int ch = 0; ch < 2; ++ch)
	{
		mDown1[ch].design (kHalfBand1Transition);
		mDown2[ch].design (kHalfBand2Transition);
		mNoiseUp1[ch].design (kHalfBand1Transition);
		mNoiseUp2[ch].design (kHalfBand2Transition);
	}
	std::fill (std::begin (mFade), std::end (mFade), 1.0);   // no cable on its way
	for (int i = 0; i < kParamCount; ++i)
		setParam (kParams[i].id, kParams[i].toInternal (kParams[i].defaultNormalized ()));
	setSampleRate (44100.0);

	reset ();   // seeds the random streams too (rewindRandom)
}

/** Every random stream back to its seed, so the same input after a reset()
    gives the same output, bit for bit (Andy's TestRig plays a passage,
    resets and plays it again, and compares). Two different drift streams,
    and each oscillator's own warm-up start: one sharp, one flat, by
    different amounts. The warm-up CLOCK (mWarmSeconds) is left alone, as
    before: a reset does not make a warm instrument cold again. */
void MinisonicDsp::rewindRandom ()
{
	constexpr uint32_t kDriftSeed[2] = { 0x2545F491u, 0x9E3779B1u };
	for (int o = 0; o < 2; ++o)
	{
		Drift& d = mDrift[o];
		d.rng = kDriftSeed[o];
		const double r = d.nextRandom ();
		d.warmStart = (o == 0 ? 1.0 : -1.0) * (0.5 + 0.5 * std::fabs (r));
		d.target = d.nextRandom ();
		d.stage1 = d.wander = d.cents = 0.0;
		d.samplesToNext = 0;
	}
	mNoiseState = kNoiseSeed;
	mGaussState = kGaussSeed;
}

double MinisonicDsp::Drift::nextRandom ()
{
	rng ^= rng << 13;
	rng ^= rng >> 17;
	rng ^= rng << 5;
	return static_cast<double> (rng) * (2.0 / 4294967296.0) - 1.0;
}

//------------------------------------------------------------------------
void MinisonicDsp::setSampleRate (double sampleRate)
{
	mHostRate = (sampleRate > 1000.0) ? sampleRate : 44100.0;
	applyRate ();
}

//------------------------------------------------------------------------
// Everything that depends on the internal rate: the host's x QUALITY's
// oversampling.
void MinisonicDsp::applyRate ()
{
	mSampleRate = mHostRate * mOs;
	mHostSmoothCoeff = 1.0 - std::exp (-1.0 / (kSmoothSeconds * mHostRate));
	mSmoothCoeff = 1.0 - std::exp (-1.0 / (kSmoothSeconds * mSampleRate));
	mDriftSmoothCoeff = 1.0 - std::exp (-1.0 / (kWanderSmoothSeconds * mSampleRate));
	mCouplingR = std::exp (-2.0 * 3.14159265358979323846 * kCouplingHz / mSampleRate);
	mFadeStep = 1.0 / (kPatchFadeSeconds * mSampleRate);
	updateEsCoeffs (mEs[0]);
	updateEsCoeffs (mEs[1]);
	updatePortCoeff ();
	updateNoiseCoeffs ();
}

//------------------------------------------------------------------------
void MinisonicDsp::updateNoiseCoeffs ()
{
	// Level matching first, always at the HOST's rate: in HIGH QUALITY the
	// noise is made at the host's rate and brought up, so the band it
	// fills - and each colour's level in it - is the same as in LOW.
	auto designAll = [this] (double rate) {
		designFirstOrder (mNoiseHp, 0.0, kNoiseHpHz, rate);
		designFirstOrder (mNoiseLp, -1.0, kNoiseLpHz, rate);
		for (int k = 0; k < kBlueSections; ++k)
		{
			const double zero = kBlueLowestZeroHz * std::pow (4.0, k);
			designFirstOrder (mBlue[k], zero, 2.0 * zero, rate);
		}
		designFirstOrder (mRed, -1.0, kRedPoleHz, rate);
	};
	const double sr = mHostRate;
	designAll (sr);

	// Each colour's power gain (its impulse response's energy, heard
	// through a 20 Hz high-pass) against its model's WHITE.
	const int n = static_cast<int> (sr);
	for (int model = 0; model < 2; ++model)
	{
		double power[3] = { 0.0, 0.0, 0.0 };
		for (int colour = 0; colour < 3; ++colour)
		{
			FirstOrder hp = mNoiseHp, lp = mNoiseLp, red = mRed, measure;
			FirstOrder blue[kBlueSections];
			for (int k = 0; k < kBlueSections; ++k)
				blue[k] = mBlue[k];
			designFirstOrder (measure, 0.0, kColourMatchHpHz, sr);
			for (int i = 0; i < n; ++i)
			{
				double x = (i == 0) ? 1.0 : 0.0;
				if (model == 1)
					x = hp.process (lp.process (x));
				if (colour == 1)
					for (auto& b : blue)
						x = b.process (x);
				else if (colour == 2)
					x = red.process (x);
				x = measure.process (x);
				power[colour] += x * x;
			}
		}
		for (int colour = 0; colour < 3; ++colour)
			mColourGain[model][colour] = (power[colour] > 0.0) ? std::sqrt (power[0] / power[colour]) : 1.0;
	}

	// Then the filters themselves, at the internal rate.
	designAll (mSampleRate);
}

//------------------------------------------------------------------------
void MinisonicDsp::reset ()
{
	for (Smoothed* s : { &mDriftAmount, &mTune, &mSpan, &mBend, &mBendRange, &mModWheel, &mOscFreqOct[0], &mOscFreqOct[1], &mOscMod[0], &mOscMod[1],
	                     &mOscSig[0], &mOscSig[1], &mSyncLev, &mNoiseLevel, &mNoiseModel, &mNoiseColour[0], &mNoiseColour[1], &mNoiseColour[2],
	                     &mRingLevel, &mRingModel,
	                     &mFilterFreqOct, &mFilterResp, &mFilterLevel, &mFilterModel, &mEnvPlus, &mEnvMinus,
	                     &mEsLevel[0], &mEsLevel[1], &mEsModel[0], &mEsModel[1], &mPan[0], &mPan[1], &mOutGain, &mExtGain })
		s->snap ();
	mVuPos = mVuVel = 0.0;

	// The two oscillators start a third of a cycle apart, so a patch with
	// both at the same pitch does not begin phase-locked.
	mPassiveLast[0] = mPassiveLast[1] = 0.0;
	mOsc[0] = Osc ();
	mOsc[1] = Osc ();
	mOsc[1].phase = 1.0 / 3.0;
	mFilter = Filter ();
	mLadder = Ladder ();
	mNoiseHp.clear ();
	mNoiseLp.clear ();
	mRed.clear ();
	for (auto& b : mBlue)
		b.clear ();
	for (Es& es : mEs)
	{
		es.env = es.ramp = es.eg = es.gain = 0.0;
		es.gate = GateReader ();
	}
	std::fill (std::begin (mJack), std::end (mJack), 0.0);
	// Any cable still sliding arrives now.
	std::fill (std::begin (mFade), std::end (mFade), 1.0);
	mFading = 0;

	// The oversampling filters' memories, as a QUALITY change clears them.
	mUp1.clear ();
	mUp2.clear ();
	for (int ch = 0; ch < 2; ++ch)
	{
		mNoiseUp1[ch].clear ();
		mNoiseUp2[ch].clear ();
		mDown1[ch].clear ();
		mDown2[ch].clear ();
		mGuard[ch].clear ();
	}
	rewindRandom ();

	// The keyboard CV holds the last note played, like a sample-and-hold -
	// but not across a reset: otherwise the oscillator runs at whatever
	// note the LAST pass ended on until the first key, and a repeat of the
	// same passage meets it at a different phase. Not while a key is down
	// (a preset changed mid-note keeps its note).
	if (mHeldCount == 0)
		mLastNote = kStartNote;
	mKbdVolts = kbdTargetVolts ();
}

//------------------------------------------------------------------------
void MinisonicDsp::updateEsCoeffs (Es& es)
{
	// Attack: the time to charge from 0 to 1 toward kAttackTarget is
	// tau * ln (T / (T - 1)), so tau = attack / that.
	const double attackTau = es.attackSec / std::log (kAttackTarget / (kAttackTarget - 1.0));
	es.attackCoeff = 1.0 - std::exp (-1.0 / (std::max (attackTau, 1.0e-5) * mSampleRate));
	// Decay: the dial is the time to fall 60 dB.
	const double decayTau = es.decaySec / std::log (1000.0);
	es.decayCoeff = std::exp (-1.0 / (std::max (decayTau, 1.0e-5) * mSampleRate));
	// ORIGINAL: the knob is the time of the whole ramp, up or down, but
	// no faster than the hardware could go.
	es.rampUp   = 1.0 / (std::max (es.attackSec, kOriginalEsMinSeconds) * mSampleRate);
	es.rampDown = 1.0 / (std::max (es.decaySec,  kOriginalEsMinSeconds) * mSampleRate);
}

void MinisonicDsp::updatePortCoeff ()
{
	// PORT is the time constant of a one-pole glide in volts - the RC lag
	// of the original's portamento.
	mPortCoeff = portamentoOn (mPortSec) ? 1.0 - std::exp (-1.0 / (mPortSec * mSampleRate)) : 1.0;
}

//------------------------------------------------------------------------
/** The dial, snapped to a semitone if SEMI is on, as the smoother's target:
    flicking SEMI glides the few cents in the knob smoother's time. */
void MinisonicDsp::updateOscFreq (int o)
{
	const double hz = mOscQuant[o] ? quantiseOscHz (mOscFreqHz[o]) : mOscFreqHz[o];
	mOscFreqOct[o].set (std::log2 (hz));
}

//------------------------------------------------------------------------
void MinisonicDsp::setParam (ParamID id, double v)
{
	if (isPatchParam (id))
	{
		setPatch (jackOfPatchParam (id), sourceJackOfPosition (static_cast<int> (v)), true);
		return;
	}

	switch (id)
	{
		case kOutputLevel:  mOutGain.set (std::pow (10.0, v / 20.0)); break;
		case kExtInLevel:   // Off at the bottom; exactly unity at 0 dB, so EXT IN is untouched by default
			mExtGain.set (v <= kExtInOffDb ? 0.0 : (std::fabs (v) < 1e-6 ? 1.0 : std::pow (10.0, v / 20.0)));
			break;
		case kKbdPort:      mPortSec = v; updatePortCoeff (); break;
		case kKbdTune:      mTune.set (v); break;
		case kKbdSpan:      mSpan.set (v); break;
		case kKbdBend:      mBendRange.set (v); break;

		// Frequencies are smoothed in OCTAVES, so a sweep of the dial is
		// even across the range rather than slow at the bottom.
		case kOsc1Freq:     mOscFreqHz[0] = v; updateOscFreq (0); break;
		case kOsc1Quant:    mOscQuant[0] = (v >= 0.5); updateOscFreq (0); break;
		case kOsc2Quant:    mOscQuant[1] = (v >= 0.5); updateOscFreq (1); break;
		case kOsc1Mod:      mOscMod[0].set (v); break;
		case kOsc1Sig:      mOscSig[0].set (v); break;
		case kOsc2SyncLev:  mSyncLev.set (v); break;
		case kOsc2Freq:     mOscFreqHz[1] = v; updateOscFreq (1); break;
		case kOsc2Mod:      mOscMod[1].set (v); break;
		case kOsc2Sig:      mOscSig[1].set (v); break;

		case kNoiseLevel:   mNoiseLevel.set (v); break;
		case kNoiseModel:   mNoiseModel.set (v >= 0.5 ? 1.0 : 0.0); break;
		case kNoiseColour:
			for (int k = 0; k < 3; ++k)
				mNoiseColour[k].set (static_cast<int> (v + 0.5) == k ? 1.0 : 0.0);
			break;
		case kRingLevel:    mRingLevel.set (v); break;
		case kRingModel:    mRingModel.set (v >= 0.5 ? 1.0 : 0.0); break;
		case kQuality:      mOsRequested = (v >= 0.5) ? kHighQualityFactor : 1; break;

		case kFilterFreq:   mFilterFreqOct.set (std::log2 (v)); break;
		case kFilterResp:   mFilterResp.set (v); break;
		case kFilterLevel:  mFilterLevel.set (v); break;
		case kFilterModel:  mFilterModel.set (v >= 0.5 ? 1.0 : 0.0); break;
		case kEs1Model:     mEsModel[0].set (v >= 0.5 ? 1.0 : 0.0); break;
		case kEs2Model:     mEsModel[1].set (v >= 0.5 ? 1.0 : 0.0); break;

		case kEnvPlus:      mEnvPlus.set (v); break;
		case kEnvMinus:     mEnvMinus.set (v); break;

		case kEs1Attack:    mEs[0].attackSec = v; updateEsCoeffs (mEs[0]); break;
		case kEs1Decay:     mEs[0].decaySec  = v; updateEsCoeffs (mEs[0]); break;
		case kEs1Level:     mEsLevel[0].set (v); break;
		case kEs2Attack:    mEs[1].attackSec = v; updateEsCoeffs (mEs[1]); break;
		case kEs2Decay:     mEs[1].decaySec  = v; updateEsCoeffs (mEs[1]); break;
		case kEs2Level:     mEsLevel[1].set (v); break;

		case kPan1:         mPan[0].set (v); break;
		case kPan2:         mPan[1].set (v); break;

		case kEs1Hold:      mHold = (v >= 0.5); break;
		case kEs1Trig:      mTrigButton = (v >= 0.5); break;

		case kOscDrift:     mDriftAmount.set (v); break;

		default:
			// A parameter in the table that nothing reads. Appending one
			// and forgetting this switch is the quiet failure, so it is
			// named here.
			break;
	}
}

//------------------------------------------------------------------------
void MinisonicDsp::setPatch (int to, int from, bool crossfade)
{
	if (!isInputJack (to))
		return;
	if (!(from == kJackNone || isOutputJack (from)))
		from = kJackNone;
	if (from == mSource[to])
		return;
	const bool wasFading = mFade[to] < 1.0;
	if (crossfade)
	{
		// From where it is NOW. A cable moved again mid-slide (a fast sweep
		// through the sources) starts from the value it had reached, held,
		// so the input never jumps however fast the cable moves.
		if (wasFading)
		{
			mOldHeld[to] = readInput (to);
			mOldIsHeld[to] = true;
		}
		else
		{
			mOldSource[to] = mSource[to];
			mOldIsHeld[to] = false;
		}
		mFade[to] = -kPatchSettleSeconds / kPatchFadeSeconds;   // below 0: still waiting
		if (!wasFading)
			++mFading;
	}
	else if (wasFading)
	{
		mFade[to] = 1.0;
		--mFading;
	}
	mSource[to] = from;
}

void MinisonicDsp::advancePatchFades ()
{
	for (int j = 0; j < kNumJacks && mFading > 0; ++j)
	{
		if (mFade[j] >= 1.0)
			continue;
		mFade[j] += mFadeStep;
		if (mFade[j] >= 1.0)
		{
			mFade[j] = 1.0;
			--mFading;
		}
	}
}

int MinisonicDsp::patchSource (int to) const
{
	return (to > 0 && to < kNumJacks) ? mSource[to] : kJackNone;
}

//------------------------------------------------------------------------
double MinisonicDsp::sourceValue (int src) const
{
	if (src == kJackNone)
		return 0.0;
	return isPassiveOutput (src) ? passiveValue (src) : mJack[src];
}

double MinisonicDsp::readInput (int jack) const
{
	const double v = sourceValue (mSource[jack]);
	if (mFade[jack] >= 1.0)
		return v;
	const double f = std::max (0.0, mFade[jack]);
	// An equal-gain slide: a cable is a CV as often as audio, and a CV must
	// arrive at exactly its value, not dip in the middle.
	const double old = mOldIsHeld[jack] ? mOldHeld[jack] : sourceValue (mOldSource[jack]);
	return v * f + old * (1.0 - f);
}

//------------------------------------------------------------------------
// MULT and SUM have no state and no place in the module order: their
// outputs are worked out when read, from whatever their inputs carry at
// that moment, so a cable through them is exactly as fast as a direct one.
//
//   MULT OUT1..3 = MULT IN, exactly
//   SUM OUT      = IN1 + IN2 + IN3, unity gain, not averaged, not limited
//
// A loop back into itself (SUM OUT -> SUM IN1, or round through the other)
// reads the value from the last time round - a one-sample delay, as for
// any backward cable - so it is defined. The sum is clamped at +-16 only as
// a guard against such a loop running away; nothing in normal use is near.
//------------------------------------------------------------------------
double MinisonicDsp::passiveValue (int src) const
{
	const int node = (src == kJackSumOut) ? 1 : 0;
	if (mPassiveBusy[node])
		return mPassiveLast[node];
	mPassiveBusy[node] = true;
	const double v = (node == 0)
	                 ? readInput (kJackMultIn)
	                 : clampd (readInput (kJackSumIn1) + readInput (kJackSumIn2) + readInput (kJackSumIn3), -16.0, 16.0);
	mPassiveBusy[node] = false;
	mPassiveLast[node] = v;
	return v;
}

double MinisonicDsp::jackValue (int jack) const
{
	if (jack <= 0 || jack >= kNumJacks)
		return 0.0;
	if (isOutputJack (jack))
		return isPassiveOutput (jack) ? passiveValue (jack) : mJack[jack];
	return readInput (jack);
}

//------------------------------------------------------------------------
// The keyboard: monophonic, LAST-NOTE PRIORITY, SINGLE TRIGGER. The gate
// stays high while any key is down, so a legato phrase does not restart
// the envelopes - the behaviour of a keyboard whose gate comes from a
// key-down detector. Releasing the sounding key falls back to the most
// recent key still held.
//------------------------------------------------------------------------
void MinisonicDsp::noteOn (int pitch)
{
	noteOff (pitch);   // a repeated note-on moves the key to the top
	if (mHeldCount < kMaxHeld)
		mHeld[mHeldCount++] = pitch;
	mLastNote = pitch;
}

void MinisonicDsp::noteOff (int pitch)
{
	int w = 0;
	for (int r = 0; r < mHeldCount; ++r)
		if (mHeld[r] != pitch)
			mHeld[w++] = mHeld[r];
	mHeldCount = w;
	if (mHeldCount > 0)
		mLastNote = mHeld[mHeldCount - 1];
	// With no key held the CV stays on the last note, as a sample-and-hold
	// keyboard's does, so a release tail does not jump in pitch.
}

void MinisonicDsp::allNotesOff ()
{
	mHeldCount = 0;
}

double MinisonicDsp::kbdTargetVolts () const
{
	return (mLastNote - kCalibrationNote) / 12.0;   // 0 V at A4
}

//------------------------------------------------------------------------
// The filter: a state-variable low-pass in the topology-preserving form,
// which stays stable when the cutoff is modulated at audio rate - and on
// this instrument it will be. RESP takes the damping from 2 (no peak) down
// to 0.04 (a Q of 25: it rings, and sings with a little drive). The band
// state is soft-limited so a resonant peak saturates instead of growing
// without bound.
//------------------------------------------------------------------------
double MinisonicDsp::Filter::process (double x, double cutoffHz, double response, double sampleRate)
{
	const double g = std::tan (kPi * cutoffHz / sampleRate);
	const double k = 2.0 - 1.96 * response;
	const double a1 = 1.0 / (1.0 + g * (g + k));
	const double a2 = g * a1;
	const double a3 = g * a2;

	const double v3 = x - ic2;
	const double v1 = a1 * ic1 + a2 * v3;
	const double v2 = ic2 + a2 * ic1 + a3 * v3;
	ic1 = 2.0 * v1 - ic1;
	ic2 = 2.0 * v2 - ic2;

	ic1 = 3.0 * std::tanh (ic1 / 3.0);
	ic1 = finite (ic1);
	ic2 = finite (ic2);
	return v2;
}

//------------------------------------------------------------------------
// THE ORIGINAL FILTER: G.D. Shaw's diode ladder (PE Minisonic Mk II,
// Figs. 11-13; Andy, 7 Dec 2026).
//
// Four 0.047 uF capacitors between pairs of diodes, the diodes' resistance
// set by the control current. NO BUFFERS between the stages, so each
// loads the one before: as an RC ladder,
//
//     v1' = w (u  - 2 v1 + v2)      v3' = w (v2 - 2 v3 + v4)
//     v2' = w (v1 - 2 v2 + v3)      v4' = w (v3 - v4)
//
// Its poles are spread out, so it rolls off at about 6 dB/oct near the
// top of the passband and only reaches 12-15 dB/oct (24 in the end) well
// above it - the article's "tone control" with RESPONSE at minimum, and
// its 12-15 dB/oct "in practice".
//
// RESPONSE feeds the output back to TR10, the other half of the input
// pair: u = x - k v4. That attenuates everything but the frequency where
// the ladder turns 180 degrees - 1.195 w - so the passband DROPS as the
// peak grows (1 / (1 + k) at DC; the article: the level is "significantly
// greater" at minimum). Past k = 18.39 it self-oscillates, a sine. The
// hardware only manages that from about 2 kHz up, so the feedback is
// weakened below there.
//
// The input pair saturates: u goes through tanh. Loud signals compress,
// and it is what holds self-oscillation at a steady level.
//
// Solved by the trapezoidal rule (stable at any cutoff), with the
// feedback inside the solve (no unit delay, so the peak stays where the
// FREQ dial says); the tanh is linearised by its secant at the last
// sample's value.
//------------------------------------------------------------------------
namespace {
/** Where the ladder turns 180 degrees, in units of its w. FREQ is the
    peak (and the self-oscillation), as it is for the MODERN filter. */
constexpr double kLadderPeak = 1.1954;
/** Feedback for self-oscillation at that frequency. */
constexpr double kLadderCritical = 18.392;
/** RESPONSE at 100 %: this much past critical (where the hardware allows it). */
constexpr double kLadderMaxFeedback = 1.2 * kLadderCritical;
/** Below about this, the feedback fades: the hardware oscillates only
    from around 2 kHz up. */
constexpr double kLadderFeedbackKnee = 300.0;
/** The input pair's drive: a 0.8 saw is compressed by about 2 dB. */
constexpr double kLadderDrive = 1.2;
/** The output stage makes back part of the level the feedback takes: at
    full RESPONSE the passband is about 6 dB down, not 25. */
constexpr double kLadderMakeUp = 0.5;
} // anonymous namespace

double MinisonicDsp::Ladder::process (double x, double resonanceHz, double response, double sampleRate)
{
	// FREQ is the resonance peak, which sits kLadderPeak above the RC
	// corner. Prewarp the PEAK, not the corner, so the bilinear map puts
	// the peak (and self-oscillation) on FREQ at any sample rate: warping
	// the corner left a 12 kHz peak 50 cents flat at 48 kHz.
	const double g = std::tan (kPi * std::min (resonanceHz, 0.49 * sampleRate) / sampleRate) / kLadderPeak;
	const double k = response * kLadderMaxFeedback * resonanceHz / (resonanceHz + kLadderFeedbackKnee);

	// The drive's secant gain at last sample's operating point.
	const double s = kLadderDrive * (x - k * v[3]);
	const double G = (std::fabs (s) < 1.0e-6) ? 1.0 : std::tanh (s) / s;

	// (I - gA) v' + g G k v4' e1 = v + gA v + g u e1 + g G x e1
	const double a[4][4] = {
		{ 1.0 + 2.0 * g, -g,            0.0,           g * G * k },
		{ -g,            1.0 + 2.0 * g, -g,            0.0 },
		{ 0.0,           -g,            1.0 + 2.0 * g, -g },
		{ 0.0,           0.0,           -g,            1.0 + g },
	};
	double m[4][5];
	const double rhs[4] = {
		v[0] + g * (u - 2.0 * v[0] + v[1]) + g * G * x,
		v[1] + g * (v[0] - 2.0 * v[1] + v[2]),
		v[2] + g * (v[1] - 2.0 * v[2] + v[3]),
		v[3] + g * (v[2] - v[3]),
	};
	for (int r = 0; r < 4; ++r)
	{
		for (int c = 0; c < 4; ++c)
			m[r][c] = a[r][c];
		m[r][4] = rhs[r];
	}
	// Gaussian elimination with partial pivoting (row 1's feedback term
	// can outweigh its diagonal).
	for (int i = 0; i < 4; ++i)
	{
		int p = i;
		for (int r = i + 1; r < 4; ++r)
			if (std::fabs (m[r][i]) > std::fabs (m[p][i]))
				p = r;
		if (p != i)
			for (int c = 0; c < 5; ++c)
				std::swap (m[i][c], m[p][c]);
		for (int r = i + 1; r < 4; ++r)
		{
			const double f = m[r][i] / m[i][i];
			for (int c = i; c < 5; ++c)
				m[r][c] -= f * m[i][c];
		}
	}
	double nv[4];
	for (int i = 3; i >= 0; --i)
	{
		double acc = m[i][4];
		for (int c = i + 1; c < 4; ++c)
			acc -= m[i][c] * nv[c];
		nv[i] = acc / m[i][i];
	}
	for (int i = 0; i < 4; ++i)
		v[i] = finite (nv[i]);
	// The drive actually applied, through the real tanh, for next time.
	u = std::tanh (kLadderDrive * (x - k * v[3])) / kLadderDrive;
	return v[3] * (1.0 + kLadderMakeUp * k);
}

//------------------------------------------------------------------------
void MinisonicDsp::render (float* left, float* right, int numSamples, const float* ext)
{
	if (left == nullptr || right == nullptr || numSamples <= 0)
		return;

	// QUALITY is changed between blocks, never inside one.
	if (mOsRequested != mOs)
	{
		mOs = mOsRequested;
		applyRate ();
		mUp1.clear ();
		mUp2.clear ();
		for (int k = 0; k < 2; ++k)
		{
			mNoiseUp1[k].clear ();
			mNoiseUp2[k].clear ();
		}
		for (int ch = 0; ch < 2; ++ch)
		{
			mDown1[ch].clear ();
			mDown2[ch].clear ();
			mGuard[ch].clear ();
		}
	}

	for (int i = 0; i < numSamples; ++i)
	{
		// EXT IN LEVEL, then the VU meter reads what the modules get.
		const double x = ext ? finite (static_cast<double> (ext[i])) * mExtGain.step (mHostSmoothCoeff) : 0.0;
		{
			const double dt = 1.0 / mHostRate;
			const double drive = std::fabs (x) * kVuRectifierToRms / kVuZeroRms;
			const double accel = kVuOmega * kVuOmega * (drive - mVuPos) - 2.0 * kVuDamping * kVuOmega * mVuVel;
			mVuVel += accel * dt;
			mVuPos += mVuVel * dt;
			// The movement's end stops, a little past the scale's ends.
			if (mVuPos < 0.0) { mVuPos = 0.0; mVuVel = std::max (0.0, mVuVel); }
			if (mVuPos > 2.0) { mVuPos = 2.0; mVuVel = std::min (0.0, mVuVel); }
		}

		// NOISE, made at the host's rate in both qualities, so it fills the
		// same band at the same level. MODERN: uniform white, the stream it
		// always was. ORIGINAL: near-Gaussian (four uniforms: the same RMS,
		// peaks to 3.5 x RMS like diode noise), from its own stream.
		const double white = xorshiftUniform (mNoiseState);
		const double gauss = 0.5 * (xorshiftUniform (mGaussState) + xorshiftUniform (mGaussState)
		                            + xorshiftUniform (mGaussState) + xorshiftUniform (mGaussState));

		double l = 0.0, r = 0.0;
		if (mOs == 1)
			tick (x, white, gauss, l, r);   // LOW QUALITY: the engine at the host's rate
		else
		{
			// HIGH QUALITY: the engine at 4x, EXT IN and the noise up
			// through two half-band stages, the outputs down through two.
			double e[4], w[4], g[4], L[4], R[4];
			auto up = [] (auto& s1, auto& s2, double in, double* out) {
				double u0 = 0.0, u1 = 0.0;
				s1.process (in, u0, u1);
				s2.process (u0, out[0], out[1]);
				s2.process (u1, out[2], out[3]);
			};
			up (mUp1, mUp2, x, e);
			up (mNoiseUp1[0], mNoiseUp2[0], white, w);
			up (mNoiseUp1[1], mNoiseUp2[1], gauss, g);
			for (int k = 0; k < 4; ++k)
				tick (e[k], w[k], g[k], L[k], R[k]);
			// Each stage-2 call in its own statement: C++ leaves the order
			// of a function's arguments unspecified, and nested in one call
			// GCC and MSVC run the second pair first, which wrecks the
			// filter (the test rig's aliasing under HIGH on those builds).
			const double l0 = mGuard[0].process (mDown2[0].process (L[0], L[1]));
			const double l1 = mGuard[0].process (mDown2[0].process (L[2], L[3]));
			const double r0 = mGuard[1].process (mDown2[1].process (R[0], R[1]));
			const double r1 = mGuard[1].process (mDown2[1].process (R[2], R[3]));
			l = mDown1[0].process (l0, l1);
			r = mDown1[1].process (r0, r1);
		}
		left[i]  = toOutput (l);
		right[i] = toOutput (r);
	}
	// Belt and braces under the processor's FTZ: with nothing going in, the
	// filters' state rings down geometrically into denormals if nothing
	// flushes them. Once a block, anything below 1e-30 becomes 0.
	auto flush = [] (double& v) { if (std::fabs (v) < 1e-30) v = 0.0; };
	flush (mFilter.ic1);
	flush (mFilter.ic2);
	for (double& v : mLadder.v)
		flush (v);
	flush (mLadder.u);
	flush (mVuPos);
	flush (mVuVel);
	if (mOs > 1)
	{
		// Likewise under the processor's FTZ: the resamplers ring
		// down into denormals after the sound stops if nothing flushes them.
		for (int ch = 0; ch < 2; ++ch)
		{
			mDown1[ch].flushTiny ();
			mDown2[ch].flushTiny ();
			mGuard[ch].flushTiny ();
			mNoiseUp1[ch].flushTiny ();
			mNoiseUp2[ch].flushTiny ();
		}
	}
}

//------------------------------------------------------------------------
// One sample of the whole engine at the internal rate (mSampleRate: the
// host's rate in LOW QUALITY, 4x it in HIGH).
void MinisonicDsp::tick (double extIn, double whiteIn, double gaussIn, double& outL, double& outR)
{
	const double c = mSmoothCoeff;
	const double sr = mSampleRate;
	// The top of every frequency range follows the HOST's rate, so HIGH
	// QUALITY plays the same notes and filter settings as LOW.
	const double maxHz = kMaxFreqFraction * mHostRate;
	if (mFading > 0)
		advancePatchFades ();

	{
		//---- KEYBOARD --------------------------------------------------
		const double target = kbdTargetVolts ();
		mKbdVolts += (target - mKbdVolts) * mPortCoeff;
		const double kbdCv = mKbdVolts * mSpan.step (c) + mTune.step (c)
		                   + mBend.step (c) * mBendRange.step (c);
		const double gate = (mHeldCount > 0) ? 1.0 : 0.0;
		mJack[kJackKbdCv1] = mJack[kJackKbdCv2] = mJack[kJackKbdCv3] = kbdCv;
		mJack[kJackKbdTrig1] = mJack[kJackKbdTrig2] = gate;
		mJack[kJackModWheel] = mModWheel.step (c);

		//---- NOISE, EXT ------------------------------------------------
		// xorshift32: white, uniform in -1..1.
		{
			// The raw noise comes in from render (): made at the host's
			// rate (see there). ORIGINAL: through the article's 110 Hz
			// high-pass and the 741's roll-off. Both run; MODEL crossfades.
			const double white = whiteIn, gauss = gaussIn;
			const double original = mNoiseHp.process (mNoiseLp.process (gauss));
			const double mm = mNoiseModel.step (c);
			const double src = white + (original - white) * mm;

			// COLOUR, after the source, each level-matched to WHITE.
			double blue = src;
			for (auto& b : mBlue)
				blue = b.process (blue);
			const double red = mRed.process (src);
			const double gBlue = mColourGain[0][1] + (mColourGain[1][1] - mColourGain[0][1]) * mm;
			const double gRed = mColourGain[0][2] + (mColourGain[1][2] - mColourGain[0][2]) * mm;
			const double wWhite = mNoiseColour[0].step (c), wBlue = mNoiseColour[1].step (c), wRed = mNoiseColour[2].step (c);
			const double y = wWhite * src + wBlue * gBlue * blue + wRed * gRed * red;
			mJack[kJackNoise] = y * mNoiseLevel.step (c);
		}
		// EXT IN: the plug-in's audio input (the "Ext In" side-chain bus),
		// mixed to mono, at its own level - a 0 dBFS input is +-1, like
		// every other audio jack. Not routed anywhere unless patched.
		mJack[kJackExtIn] = extIn;

		//---- ENVELOPE SHAPERS: the envelope half -----------------------
		for (int e = 0; e < 2; ++e)
		{
			Es& es = mEs[e];
			bool high = es.gate.read (readInput (e == 0 ? kJackEs1Trig : kJackEs2Trig));
			if (e == 0)
				high = high || mHold || mTrigButton;

			if (high)
			{
				if (es.env < 1.0)
					es.env = std::min (1.0, es.env + (kAttackTarget - es.env) * es.attackCoeff);
			}
			else
			{
				es.env *= es.decayCoeff;
				if (es.env < 1.0e-7)
					es.env = 0.0;
			}

			// ORIGINAL: the integrator's straight ramps. Both run all the
			// time, so the MODEL switch crossfades without a jump.
			es.ramp = high ? std::min (1.0, es.ramp + es.rampUp) : std::max (0.0, es.ramp - es.rampDown);
			const double mix = mEsModel[e].step (c);
			es.eg   = es.env + (es.ramp - es.env) * mix;
			es.gain = es.env + (originalVcaGain (es.ramp) - es.env) * mix;
		}

		// EG OUT: each envelope on its own jack, 0..1. The envelope also
		// drives its own VCA inside - the one internal connection left.
		mJack[kJackEs1EgOut] = mEs[0].eg;
		mJack[kJackEs2EgOut] = mEs[1].eg;

		//---- ENV: +E and -E --------------------------------------------
		// No internal routing: ENV shapes whatever is patched into its two
		// (summed) inputs - normally an ES EG OUT - into +E (x +E LEV) and
		// -E (x -E LEV, inverted), each on two jacks.
		{
			const double in = readInput (kJackEnvIn1) + readInput (kJackEnvIn2);
			// Clamped at +-16 like SUM OUT: +E or -E patched back into ENV's
			// own input (directly or through MULT) with a LEVEL above 1 is a
			// loop gain above 1, which otherwise grows to infinity in
			// microseconds (the test rig's NaN/Inf failure, random params).
			mJack[kJackEnvPlus]  = mJack[kJackEnvPlus2]  = clampd (in * mEnvPlus.step (c), -16.0, 16.0);
			mJack[kJackEnvMinus] = mJack[kJackEnvMinus2] = clampd (-in * mEnvMinus.step (c), -16.0, 16.0);
		}

		//---- DRIFT -----------------------------------------------------
		{
			mWarmSeconds += 1.0 / sr;
			const double amount = mDriftAmount.step (c);
			const double warm = std::exp (-mWarmSeconds / kWarmUpTau);
			const double smooth = mDriftSmoothCoeff;
			for (Drift& d : mDrift)
			{
				// The wander runs whatever the amount, so turning DRIFT up
				// joins a meander already under way rather than starting one.
				if (--d.samplesToNext <= 0)
				{
					d.target = d.nextRandom ();
					d.samplesToNext = static_cast<int> ((1.4 + d.nextRandom ()) * sr);
				}
				d.stage1 += (d.target - d.stage1) * smooth;
				d.wander += (d.stage1 - d.wander) * smooth;
				d.cents = amount * (kWanderCents * d.wander + kWarmUpCents * d.warmStart * warm);
			}
		}

		//---- OSCILLATORS -----------------------------------------------
		for (int o = 0; o < 2; ++o)
		{
			Osc& osc = mOsc[o];
			const int cv1 = (o == 0) ? kJackOsc1Cv1 : kJackOsc2Cv1;
			const int cv2 = (o == 0) ? kJackOsc1Cv2 : kJackOsc2Cv2;
			const double oct = mOscFreqOct[o].step (c) + mDrift[o].cents / 1200.0
			                 + clampd (readInput (cv1) + mOscMod[o].step (c) * readInput (cv2), -14.0, 14.0);
			const double hz = clampd (std::exp2 (oct), 0.01, maxHz);
			const double dt = hz / sr;

			// SYNC (OSC2 only): a reset step at the SYNC input is VCO1's
			// comparator firing; it puts a spike of SYNC LEV x 4.75 ramp
			// heights on this ramp, which resets only if the two together
			// reach the threshold. Otherwise the spike just shows.
			double spike = 0.0;
			if (o == 1 && mOs == 1)
			{
				// LOW QUALITY: exactly as before.
				const double syncLev = mSyncLev.step (c);
				const double in = readInput (kJackOsc2Sync);
				const double step = in - osc.lastSync;
				osc.lastSync = in;
				if (step >= 0.0)
					osc.syncArmed = true;
				else if (osc.syncArmed && step < -kSyncStep && syncLev > 0.0)
				{
					osc.syncArmed = false;
					const double height = syncLev * kSyncSpikeMax;
					if (osc.phase + height >= 1.0)
						osc.phase = 0.0;
					else
						spike = height * kSpikeSeconds * sr;
				}
			}
			else if (o == 1)
			{
				// HIGH QUALITY: band-limited sync. Each reset is placed in
				// time to a fraction of a sample and its jump smoothed with
				// the same polyBLEP as the saw's own; a spike that does not
				// reset is shared between the two samples around it.
				const double syncLev = mSyncLev.step (c);
				const double in = readInput (kJackOsc2Sync);
				const double step = in - osc.lastSync;
				osc.lastSync = in;
				const int src = mSource[kJackOsc2Sync];
				const bool fromOsc1 = (src == kJackOsc1Out1 || src == kJackOsc1Out2);
				bool fire = false;
				double f = 0.0;   // when, as a fraction of the way to the next sample
				if (fromOsc1)
				{
					// Straight from OSC1: its wrap's exact time is known. Its
					// edge must be big enough to trip the comparator, as below.
					fire = mOsc1Wrapped && 2.0 * std::fabs (mOscSig[0].current) > kSyncStep / mOs;
					f = mOsc1WrapFraction;
				}
				else if (step >= 0.0)
					osc.syncArmed = true;
				else if (osc.syncArmed && step < -kSyncStep / mOs)
				{
					// Any other source: the step happened by now; put it here.
					osc.syncArmed = false;
					fire = true;
				}
				if (fire && syncLev > 0.0)
				{
					const double height = syncLev * kSyncSpikeMax;
					const double t = osc.phase;
					double atReset = t + f * dt;
					if (atReset >= 1.0)
						atReset -= 1.0;   // its own reset came first (rare)
					if (atReset + height >= 1.0)
					{
						// The jump: from 2 x atReset - 1 down to -1.
						const double jump = -2.0 * atReset;
						osc.syncPre = 0.5 * jump * (1.0 - f) * (1.0 - f);
						osc.syncPost = -0.5 * jump * f * f;
						osc.resetTo = (1.0 - f) * dt;
						osc.resetFrac = f;
						osc.syncReset = true;
					}
					else
					{
						const double area = 2.0 * height * kSpikeSeconds * sr;
						osc.syncPre = area * (1.0 - f);
						osc.syncPost = area * f;
					}
				}
			}

			const double t = osc.phase;
			double blep = (mOs == 1) ? blepSinc (t, dt) : polyBlep (t, dt);
			if (osc.skipPostBlep && t < dt)
				blep = 0.0;   // just reset by sync: its jump is already smoothed
			if (osc.syncReset && t > 1.0 - dt && t + osc.resetFrac * dt < 1.0)
				blep = 0.0;   // reset before reaching its own threshold: no wrap to smooth
			const double ramp = 2.0 * t - 1.0 - blep + 2.0 * spike + osc.syncPre + osc.carry;
			osc.carry = osc.syncPost;
			osc.syncPre = osc.syncPost = 0.0;
			osc.skipPostBlep = false;

			// The coupling capacitor: no DC, so a ramp shortened by sync
			// stays centred (and a very slow one sags, as the hardware's did).
			const double ac = ramp - osc.dcX + mCouplingR * osc.dcY;
			osc.dcX = ramp;
			osc.dcY = ac;

			// OUT1 and OUT2: the same saw - the hardware's MOD and SIG
			// outputs, both taken from the integrator.
			const double out = ac * mOscSig[o].step (c);
			mJack[(o == 0) ? kJackOsc1Out1 : kJackOsc2Out1] = out;
			mJack[(o == 0) ? kJackOsc1Out2 : kJackOsc2Out2] = out;

			if (osc.syncReset)
			{
				osc.phase = osc.resetTo;
				osc.syncReset = false;
				osc.skipPostBlep = true;
			}
			else
			{
				osc.phase += dt;
				if (o == 0)
				{
					// For HIGH QUALITY sync: did OSC1 wrap, and when.
					mOsc1Wrapped = osc.phase >= 1.0;
					mOsc1WrapFraction = mOsc1Wrapped ? (1.0 - t) / dt : 0.0;
				}
				if (osc.phase >= 1.0)
					osc.phase -= std::floor (osc.phase);
			}
		}

		//---- RING MODULATOR --------------------------------------------
		{
			// MODERN: an ideal A x B. ORIGINAL: the SG3402 as the article
			// drives it (A = carrier, B = modulator, squared off). Both run;
			// RING MODEL crossfades.
			const double a = readInput (kJackRingA), b = readInput (kJackRingB);
			const double modern = a * b;
			const double mix = mRingModel.step (c);
			const double y = modern + (originalRing (a, b) - modern) * mix;
			mJack[kJackRingOut] = rail (y * mRingLevel.step (c));
		}

		//---- FILTER ----------------------------------------------------
		// Two CV inputs, each at 1 V/oct and unattenuated: the attenuators
		// are at the sources (ENV's levels, the keyboard's span).
		{
			const double oct = mFilterFreqOct.step (c)
			                 + clampd (readInput (kJackFilterCv1) + readInput (kJackFilterCv2), -14.0, 14.0);
			const double hz = clampd (std::exp2 (oct), 10.0, maxHz);
			const double in = readInput (kJackFilterIn) + readInput (kJackFilterIn2);
			const double resp = mFilterResp.step (c);
			// Both models run all the time; FILTER MODEL crossfades them.
			const double modern = mFilter.process (in, hz, resp, sr);
			const double original = mLadder.process (in, hz, resp, sr);
			const double mix = mFilterModel.step (c);
			const double y = modern + (original - modern) * mix;
			mJack[kJackFilterOut] = rail (y * mFilterLevel.step (c));
		}

		//---- ENVELOPE SHAPERS: the VCA half ----------------------------
		mJack[kJackEs1Out] = rail (readInput (kJackEs1In) * mEs[0].gain * mEsLevel[0].step (c));
		mJack[kJackEs2Out] = rail (readInput (kJackEs2In) * mEs[1].gain * mEsLevel[1].step (c));

		//---- PANNERS and LEVEL -----------------------------------------
		double l = 0.0, r = 0.0;
		for (int p = 0; p < 2; ++p)
		{
			const double in = readInput (p == 0 ? kJackPan1 : kJackPan2);
			const double angle = (mPan[p].step (c) + 1.0) * (kPi / 4.0);   // equal power
			l += in * std::cos (angle);
			r += in * std::sin (angle);
		}
		const double gain = mOutGain.step (c);
		outL = l * gain;
		outR = r * gain;
	}
}

} // namespace Minisonic
