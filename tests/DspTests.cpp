//------------------------------------------------------------------------
// Minisonic - SDK-free DSP tests
//
//   tests/run-tests.sh        (or: ctest --test-dir build -C Release)
//
// Compiled directly against MinisonicDsp.cpp and MinisonicParams.cpp with a
// plain c++: no VST3 SDK, so the sound can be measured before anything is
// built. Each check prints PASS/FAIL; the exit code is the failure count.
//------------------------------------------------------------------------

#include "AboutInfo.h"
#include "DenormalGuard.h"
#include "MinisonicDsp.h"
#include "MinisonicLayout.h"
#include "MinisonicParams.h"
#include "MinisonicPresets.h"

#include <algorithm>
#include <cfloat>
#include <cctype>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <string>
#include <vector>

using namespace Minisonic;

namespace {

int gFailures = 0;

void check (bool ok, const char* what)
{
	std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok)
		++gFailures;
}

constexpr double kRate = 48000.0;

void setPlain (MinisonicDsp& dsp, ParamID id, double plain)
{
	const ParamDef& d = paramDef (id);
	dsp.setParam (id, d.toInternal (d.toNormalized (plain)));
}

void unplugAll (MinisonicDsp& dsp)
{
	for (int j = 0; j < kNumJacks; ++j)
		if (isInputJack (j))
			dsp.setPatch (j, kJackNone);
}

/** Render n samples one at a time, calling probe after each. */
template <typename F>
void renderProbe (MinisonicDsp& dsp, int n, F probe)
{
	float l = 0.f, r = 0.f;
	for (int i = 0; i < n; ++i)
	{
		dsp.render (&l, &r, 1);
		probe (l, r);
	}
}

/** Frequency of a jack's signal from its rising zero crossings. */
double measureHz (MinisonicDsp& dsp, int jack, double seconds)
{
	const int n = static_cast<int> (seconds * kRate);
	double prev = dsp.jackValue (jack);
	int first = -1, last = -1, crossings = 0;
	for (int i = 0; i < n; ++i)
	{
		float l, r;
		dsp.render (&l, &r, 1);
		const double v = dsp.jackValue (jack);
		if (prev < 0.0 && v >= 0.0)
		{
			if (first < 0) first = i;
			last = i;
			++crossings;
		}
		prev = v;
	}
	if (crossings < 2)
		return 0.0;
	return (crossings - 1) * kRate / (last - first);
}

double dbfs (double peak) { return 20.0 * std::log10 (std::max (peak, 1.0e-12)); }

//------------------------------------------------------------------------
void testParamTable ()
{
	bool ok = true;
	for (int i = 0; i < kParamCount; ++i)
		ok = ok && kParams[i].id == static_cast<ParamID> (i) && kParams[i].title && kParams[i].units;
	check (ok, "table: ids dense and in order, no null title or units");

	const ParamDef& freq = paramDef (kOsc1Freq);
	check (std::fabs (freq.toPlain (0.0) - 8.0) < 1e-9 && std::fabs (freq.toPlain (1.0) - 8000.0) < 1e-6
	           && std::fabs (freq.toPlain (0.5) - std::sqrt (8.0 * 8000.0)) < 1e-6,
	       "OSC1 Freq: log 8 Hz .. 8 kHz, geometric middle");
	check (std::fabs (paramDef (kEs1Decay).toInternal (paramDef (kEs1Decay).toNormalized (450.0)) - 0.45) < 1e-9,
	       "ES1 Decay: 450 ms plain is 0.45 s internal");
	check (std::fabs (paramDef (kPan1).toInternal (0.5)) < 1e-12, "Pan: centre is 0");
	check (paramDef (kBypass).id == 0, "paramDef(kBypass) falls back to entry 0, no read past the end");

	// Patch parameters: every position round-trips.
	ok = true;
	for (int s = 0; s < kNumSourcePositions; ++s)
	{
		const int jack = sourceJackOfPosition (s);
		ok = ok && (s == 0 || isOutputJack (jack)) && patchSourceOf (patchNormalized (jack)) == jack
		        && static_cast<int> (paramDef (kPatchPan1).toInternal (patchNormalized (jack))) == s;
	}
	for (int j = 1; j < kNumJacks; ++j)
		if (isOutputJack (j))
			ok = ok && positionOfSourceJack (j) > 0;
	check (ok, "patch parameters: every source position round-trips, every output has one");

	// A version-1 stream (22 positions): OSC1 OUT1 into FILTER IN still is.
	ok = patchSourceOf (migrateNormalized (1, kPatchFilterIn, kJackOsc1Out1 / 21.0)) == kJackOsc1Out1
	     && patchSourceOf (migrateNormalized (1, kPatchPan2, 21 / 21.0)) == kJackSumOut
	     && migrateNormalized (1, kFilterFreq, 0.3) == 0.3
	     && patchSourceOf (migrateNormalized (2, kPatchPan2, 23 / 25.0)) == kJackEs2EgOut;
	check (ok, "state version 1: patch values are rescaled to the new positions, others untouched");

	// Every cable a version-1 or version-2 stream could hold still comes
	// from the same jack (22 and 26 positions; MOD WHEEL made it 27).
	ok = true;
	for (int s = 0; s <= 21; ++s)
		ok = ok && patchSourceOf (migrateNormalized (1, kPatchPan2, s / 21.0)) == sourceJackOfPosition (s);
	for (int s = 0; s <= 25; ++s)
		ok = ok && patchSourceOf (migrateNormalized (2, kPatchPan2, s / 25.0)) == sourceJackOfPosition (s);
	ok = ok && migrateNormalized (2, kFilterFreq, 0.3) == 0.3
	        && migrateNormalized (3, kPatchPan2, patchNormalized (kJackModWheel)) == patchNormalized (kJackModWheel);
	check (ok, "state versions 1 and 2: every source jack survives the move to version 3");

	ok = true;
	for (int j = 0; j < kNumJacks; ++j)
		if (isInputJack (j))
			ok = ok && jackOfPatchParam (static_cast<ParamID> (patchParamOfJack (j))) == j;
	check (ok, "patch parameters: jack <-> parameter mapping is one to one");

	// The table's patch defaults and kDefaultPatch say the same thing.
	ok = true;
	for (int p = 0; p < kParamCount; ++p)
		if (isPatchParam (static_cast<ParamID> (p)))
			ok = ok && sourceJackOfPosition (static_cast<int> (kParams[p].plainDefault)) == defaultSourceOf (jackOfPatchParam (p));
	check (ok, "default patch: table defaults agree with kDefaultPatch");

	ok = true;
	for (int j = 1; j < kNumJacks; ++j)
		ok = ok && jackName (j)[0] != 0;
	check (ok, "every jack has a name");
}

//------------------------------------------------------------------------
void testDefaultPatchSound ()
{
	MinisonicDsp dsp;
	dsp.setSampleRate (kRate);
	dsp.reset ();

	double peak = 0.0;
	renderProbe (dsp, 4800, [&] (float l, float r) { peak = std::max ({peak, (double) std::fabs (l), (double) std::fabs (r)}); });
	check (peak == 0.0, "default patch, no key: exact silence");

	// A key held for 1 s at A4, then released.
	dsp.noteOn (69);
	double peakL = 0.0, peakR = 0.0, sumSq = 0.0;
	int n = static_cast<int> (kRate);
	renderProbe (dsp, n, [&] (float l, float r) {
		peakL = std::max (peakL, (double) std::fabs (l));
		peakR = std::max (peakR, (double) std::fabs (r));
		sumSq += 0.5 * (l * l + r * r);
	});
	const double peakDb = dbfs (std::max (peakL, peakR));
	std::printf ("      default patch, A4: peak %.2f dBFS (L %.2f, R %.2f), RMS %.2f dBFS\n",
	             peakDb, dbfs (peakL), dbfs (peakR), dbfs (std::sqrt (sumSq / n)));
	check (peakDb > -14.0 && peakDb < -1.0, "default patch: plays, peak between -14 and -1 dBFS");
	check (peakL > 0.01 && peakR > 0.01, "default patch: both channels sound (pan 1 and pan 2)");

	dsp.noteOff (69);
	// ES2's decay is 900 ms to -60 dB; after 3 s both are far below that.
	renderProbe (dsp, static_cast<int> (3.0 * kRate), [] (float, float) {});
	double tail = 0.0;
	renderProbe (dsp, 4800, [&] (float l, float r) { tail = std::max ({tail, (double) std::fabs (l), (double) std::fabs (r)}); });
	check (tail < 1.0e-4, "default patch: key up decays to silence");
}

//------------------------------------------------------------------------
void testPitch ()
{
	MinisonicDsp dsp;
	dsp.setSampleRate (kRate);
	dsp.reset ();

	dsp.noteOn (69);
	const double a4 = measureHz (dsp, kJackOsc1Out1, 0.5);
	std::printf ("      OSC1 at A4: %.3f Hz\n", a4);
	check (std::fabs (a4 - 440.0) < 0.3, "OSC1 plays A4 = 440 Hz from KBD CV1 at the default FREQ");

	dsp.noteOn (81);
	const double a5 = measureHz (dsp, kJackOsc1Out1, 0.5);
	check (std::fabs (a5 - 880.0) < 0.6, "A to A on the keyboard is one octave at OSC1");

	// NEGATIVE CONTROL: the same measurement on a different note must not
	// pass the A4 test. A guard that never failed is a guess.
	dsp.noteOn (70);
	const double bb4 = measureHz (dsp, kJackOsc1Out1, 0.5);
	check (!(std::fabs (bb4 - 440.0) < 0.3), "negative control: Bb4 is NOT reported as A 440");

	const double osc2 = measureHz (dsp, kJackOsc2Out2, 0.5);
	check (std::fabs (osc2 - 220.0 * std::pow (2.0, 1.0 / 12.0)) < 0.3, "OSC2 defaults an octave below OSC1");

	// SPAN 0.5: an octave of keys is half an octave of pitch.
	setPlain (dsp, kKbdSpan, 0.5);
	dsp.noteOn (81);
	renderProbe (dsp, 2000, [] (float, float) {});
	const double half = measureHz (dsp, kJackOsc1Out1, 0.5);
	check (std::fabs (half - 440.0 * std::sqrt (2.0)) < 0.5, "SPAN 0.5 halves the keyboard's octave");
	setPlain (dsp, kKbdSpan, 1.0);

	// TUNE +12 st: an octave up.
	setPlain (dsp, kKbdTune, 12.0);
	dsp.noteOn (69);
	renderProbe (dsp, 2000, [] (float, float) {});
	const double up = measureHz (dsp, kJackOsc1Out1, 0.5);
	check (std::fabs (up - 880.0) < 0.6, "TUNE +12 st moves the keyboard up an octave");
}

//------------------------------------------------------------------------
/** What the CAL button does: FREQ to 440, TUNE centred, SPAN 1.00 - from
    anywhere, the oscillator then plays concert pitch, A to A an octave. */
void testCalibration ()
{
	MinisonicDsp dsp;
	dsp.setSampleRate (kRate);
	setPlain (dsp, kOsc2Freq, 97.0);
	setPlain (dsp, kKbdTune, -7.3);
	setPlain (dsp, kKbdSpan, 1.6);
	dsp.reset ();

	// The calibration values go through the table's normalisation, as the
	// panel sends them.
	auto cal = [&] (ParamID id, double plain) {
		const ParamDef& d = paramDef (id);
		dsp.setParam (id, d.toInternal (d.toNormalized (plain)));
	};
	cal (kOsc2Freq, kCalibrationHz);
	cal (kKbdTune, kCalibrationTune);
	cal (kKbdSpan, kCalibrationSpan);
	check (std::fabs (paramDef (kKbdTune).toNormalized (kCalibrationTune) - 0.5) < 1e-12
	           && std::fabs (paramDef (kKbdSpan).toNormalized (kCalibrationSpan) - 0.5) < 1e-12,
	       "CAL: TUNE and SPAN land at the centre of their dials");

	dsp.noteOn (kCalibrationNote);
	renderProbe (dsp, 4800, [] (float, float) {});
	const double a = measureHz (dsp, kJackOsc2Out1, 0.5);
	dsp.noteOn (kCalibrationNote - 12);
	renderProbe (dsp, 4800, [] (float, float) {});
	const double lowA = measureHz (dsp, kJackOsc2Out1, 0.5);
	std::printf ("      after CAL: A4 %.3f Hz, A3 %.3f Hz\n", a, lowA);
	check (std::fabs (a - 440.0) < 0.3 && std::fabs (lowA - 220.0) < 0.2, "CAL: OSC2 plays A = 440, A3 an octave below");
}

//------------------------------------------------------------------------
void testDrift ()
{
	// DRIFT 0 (the default): not a hair of movement, ever.
	{
		MinisonicDsp dsp;
		dsp.setSampleRate (kRate);
		double worst = 0.0;
		renderProbe (dsp, static_cast<int> (5 * kRate), [&] (float, float) {
			worst = std::max ({worst, std::fabs (dsp.driftCents (0)), std::fabs (dsp.driftCents (1))});
		});
		check (worst == 0.0, "DRIFT 0: the oscillators never move (A = 440 stays exact)");
	}

	// DRIFT 100 %: cold at switch-on, settled after two minutes, wandering
	// all the while, the two oscillators apart.
	MinisonicDsp dsp;
	dsp.setSampleRate (kRate);
	setPlain (dsp, kOscDrift, 100.0);
	dsp.reset ();
	renderProbe (dsp, 4800, [] (float, float) {});
	const double cold0 = dsp.driftCents (0), cold1 = dsp.driftCents (1);
	dsp.noteOn (69);
	const double coldHz = measureHz (dsp, kJackOsc1Out1, 0.5);
	std::printf ("      DRIFT 100 %%, at switch-on: OSC1 %+.1f c, OSC2 %+.1f c; OSC1 plays A4 at %.2f Hz\n", cold0, cold1, coldHz);
	check (std::fabs (cold0) > 10.0 && std::fabs (cold1) > 10.0 && cold0 * cold1 < 0.0,
	       "DRIFT: cold at switch-on, one oscillator sharp and one flat");
	check (std::fabs (1200.0 * std::log2 (coldHz / 440.0) - dsp.driftCents (0)) < 2.0,
	       "DRIFT: the cents offset is what the oscillator really plays");

	double lo = 1e9, hi = -1e9, maxStep = 0.0, prev = dsp.driftCents (0);
	const int twoMinutes = static_cast<int> (120 * kRate);
	const int lastMinute = static_cast<int> (60 * kRate);
	int n = 0;
	renderProbe (dsp, twoMinutes + lastMinute, [&] (float, float) {
		const double c = dsp.driftCents (0);
		maxStep = std::max (maxStep, std::fabs (c - prev));
		prev = c;
		if (++n > twoMinutes) { lo = std::min (lo, c); hi = std::max (hi, c); }
	});
	std::printf ("      DRIFT 100 %%, minute 3: OSC1 wanders %+.2f .. %+.2f c; largest step %.5f c/sample\n", lo, hi, maxStep);
	check (hi - lo > 0.5, "DRIFT: still wandering once warm");
	check (lo > -7.0 && hi < 7.0, "DRIFT: once warm, within the wander's +-6 cents (plus a trace of warm-up)");
	check (maxStep < 0.01, "DRIFT: smooth - no audible steps");

	// reset() - a project load - does not make a warm instrument cold.
	dsp.reset ();
	renderProbe (dsp, 480, [] (float, float) {});
	check (std::fabs (dsp.driftCents (0)) < 7.0, "DRIFT: reset (project load) does not restart the warm-up");
}

//------------------------------------------------------------------------
void testNoInternalRouting ()
{
	MinisonicDsp dsp;
	dsp.setSampleRate (kRate);
	unplugAll (dsp);
	dsp.reset ();
	dsp.noteOn (60);
	setPlain (dsp, kEs1Hold, 1.0);
	double peak = 0.0;
	renderProbe (dsp, 9600, [&] (float l, float r) { peak = std::max ({peak, (double) std::fabs (l), (double) std::fabs (r)}); });
	check (peak == 0.0, "nothing patched: silence with a key held and HOLD on (no internal routing)");

	// One cable from OSC1 straight to PAN 1 is enough to hear it.
	dsp.setPatch (kJackPan1, kJackOsc1Out1);
	peak = 0.0;
	renderProbe (dsp, 9600, [&] (float l, float r) { peak = std::max ({peak, (double) std::fabs (l), (double) std::fabs (r)}); });
	check (peak > 0.1, "one cable OSC1 OUT1 -> PAN1 sounds");
}

//------------------------------------------------------------------------
/** FILTER IN2: the second audio input is summed with IN1, so a signal
    sounds the same through either, and two signals mix. */
void testFilterIn2 ()
{
	auto run = [] (int in1, int in2, std::vector<double>& out) {
		MinisonicDsp dsp;
		dsp.setSampleRate (kRate);
		unplugAll (dsp);
		dsp.setPatch (kJackFilterIn, in1);
		dsp.setPatch (kJackFilterIn2, in2);
		setPlain (dsp, kFilterFreq, 2000.0);
		setPlain (dsp, kFilterLevel, 50.0);
		dsp.reset ();
		out.clear ();
		renderProbe (dsp, 4800, [&] (float, float) { out.push_back (dsp.jackValue (kJackFilterOut)); });
	};
	std::vector<double> a, b, both, osc2;
	run (kJackOsc1Out1, kJackNone, a);
	run (kJackNone, kJackOsc1Out1, b);
	run (kJackOsc1Out1, kJackOsc2Out2, both);
	run (kJackNone, kJackOsc2Out2, osc2);
	double peakA = 0.0, diff = 0.0, mixErr = 0.0;
	for (size_t i = 0; i < a.size (); ++i)
	{
		peakA = std::max (peakA, std::fabs (a[i]));
		diff = std::max (diff, std::fabs (a[i] - b[i]));
		mixErr = std::max (mixErr, std::fabs (both[i] - (a[i] + osc2[i])));
	}
	std::printf ("      FILTER IN2: IN1 vs IN2 max difference %.2g; mix vs sum of parts %.3f (peak %.3f)\n", diff, mixErr, peakA);
	check (peakA > 0.05 && diff == 0.0, "FILTER IN2: a signal into IN2 sounds exactly as into IN1");
	check (mixErr < 0.05 * peakA, "FILTER IN2: IN1 and IN2 are mixed (summed) into the filter");
	check (jackOfPatchParam (kPatchFilterIn2) == kJackFilterIn2 && patchParamOfJack (kJackFilterIn2) == kPatchFilterIn2
	       && isPatchParam (kPatchFilterIn2) && kParams[kPatchFilterIn2].id == kPatchFilterIn2,
	       "FILTER IN2: has its own patch parameter (appended, ids unchanged)");
}

//------------------------------------------------------------------------
/** EXT IN: the plug-in's side-chain input appears on the jack, sample for
    sample, and reaches the output only through a cable. */
void testExtIn ()
{
	MinisonicDsp dsp;
	dsp.setSampleRate (kRate);
	unplugAll (dsp);
	dsp.reset ();

	const int n = 256;
	std::vector<float> ext (n), l (n), r (n);
	for (int i = 0; i < n; ++i)
		ext[i] = static_cast<float> (0.5 * std::sin (2.0 * kPi * 1000.0 * i / kRate));

	// Unpatched: the input is on the jack, and the output is silent.
	bool onJack = true;
	double peak = 0.0;
	for (int i = 0; i < n; ++i)
	{
		dsp.render (&l[i], &r[i], 1, &ext[i]);
		onJack = onJack && dsp.jackValue (kJackExtIn) == static_cast<double> (ext[i]);
		peak = std::max ({peak, (double) std::fabs (l[i]), (double) std::fabs (r[i])});
	}
	check (onJack, "EXT IN: the audio input appears on the jack, sample for sample");
	check (peak == 0.0, "EXT IN: unpatched, it never reaches the output");

	// EXT IN -> PAN1 (centre): heard at the output.
	dsp.setPatch (kJackPan1, kJackExtIn);
	dsp.render (l.data (), r.data (), n, ext.data ());
	peak = 0.0;
	for (int i = 0; i < n; ++i)
		peak = std::max (peak, (double) std::fabs (l[i]));
	check (peak > 0.2, "EXT IN -> PAN1 is heard");

	// No input buffer: the jack reads 0.
	dsp.render (l.data (), r.data (), n);
	check (dsp.jackValue (kJackExtIn) == 0.0, "EXT IN: no input bus reads 0");
}

//------------------------------------------------------------------------
/** SEMI: with the toggle on, OSC FREQ plays the nearest semitone of A = 440. */
void testSemitones ()
{
	check (std::fabs (quantiseOscHz (452.0) - 440.0) < 1e-9 && std::fabs (quantiseOscHz (455.0) - 440.0 * std::exp2 (1.0 / 12.0)) < 1e-9
	       && std::fabs (quantiseOscHz (8.0) - 440.0 * std::exp2 (-69.0 / 12.0)) < 1e-6,
	       "SEMI: quantiseOscHz snaps to equal-tempered semitones of A = 440");
	char n[8];
	noteNameOf (261.63, n, sizeof (n));
	bool names = std::string (n) == "C4";
	noteNameOf (440.0, n, sizeof (n));
	names = names && std::string (n) == "A4";
	check (names, "SEMI: note names (C4 = 261.63 Hz, A4 = 440 Hz)");

	auto play = [] (double dialHz, bool semi) {
		MinisonicDsp dsp;
		dsp.setSampleRate (kRate);
		unplugAll (dsp);
		setPlain (dsp, kOsc1Freq, dialHz);
		setPlain (dsp, kOsc1Quant, semi ? 1.0 : 0.0);
		dsp.reset ();
		renderProbe (dsp, 2400, [] (float, float) {});
		return measureHz (dsp, kJackOsc1Out2, 1.0);
	};
	const double free = play (452.0, false), semi = play (452.0, true);
	std::printf ("      SEMI: dial at 452 Hz plays %.2f Hz free, %.2f Hz with SEMI on\n", free, semi);
	check (std::fabs (free - 452.0) < 0.5 && std::fabs (semi - 440.0) < 0.5, "SEMI: off is continuous, on plays the nearest semitone");
}

//------------------------------------------------------------------------
/** A preset that patches EXT IN has no sound of its own: the preset tests
    play it a 440 Hz sine at -6 dBFS peak on the audio input instead of a
    note, so it is level-matched like the rest (in = out at -6 dBFS). */
bool patchesExtIn (const MinisonicDsp& dsp)
{
	for (int j = 1; j < kNumJacks; ++j)
		if (isInputJack (j) && dsp.patchSource (j) == kJackExtIn)
			return true;
	return false;
}

struct ExtFeed
{
	bool   on = false;
	long   n = 0;
	float next () { return on ? static_cast<float> (0.5 * std::sin (2.0 * kPi * 440.0 * static_cast<double> (n++) / kRate)) : 0.f; }
};

template <typename F>
void renderProbeExt (MinisonicDsp& dsp, int n, ExtFeed& feed, F probe)
{
	float l = 0.f, r = 0.f;
	for (int i = 0; i < n; ++i)
	{
		const float x = feed.next ();
		dsp.render (&l, &r, 1, &x);
		probe (l, r);
	}
}

//------------------------------------------------------------------------
/** REPEATABLE (Andy's TestRig, 13 Dec 2026): its denormal check plays a
    chord on one instance, resets, plays it again and compares bit for bit.
    The keyboard CV used to hold the last pass's final note across reset(),
    so the free-running oscillator met the next chord at another phase; and
    the noise and drift streams and the HIGH filters were not rewound. Done
    here as the rig does it: a warm-up note, then two passes, each after a
    reset. DRIFT's warm-up keeps running across a reset by design, so a
    preset with DRIFT up is only checked fresh instance against fresh. */
void testRepeatable ()
{
	std::printf ("\n-- repeatable: the same input after reset() gives the same output\n");

	auto load = [] (MinisonicDsp& dsp, int p, int q) {
		double values[kNumParams];
		factoryPresetValues (p, values);
		dsp.setSampleRate (kRate);
		for (int i = 0; i < kParamCount; ++i)
			dsp.setParam (static_cast<ParamID> (i), kParams[i].toInternal (values[i]));
		setPlain (dsp, kQuality, q);
		dsp.reset ();
	};
	// One second of nothing, a four-note chord for one second, one second of tail.
	auto pass = [] (MinisonicDsp& dsp) {
		dsp.reset ();
		std::vector<float> out;
		const int n = static_cast<int> (kRate);
		std::vector<float> l (n), r (n);
		for (int s = 0; s < 3; ++s)
		{
			if (s == 1)
				for (int note : { 48, 55, 60, 64 })
					dsp.noteOn (note);
			if (s == 2)
				for (int note : { 48, 55, 60, 64 })
					dsp.noteOff (note);
			dsp.render (l.data (), r.data (), n);
			out.insert (out.end (), l.begin (), l.end ());
			out.insert (out.end (), r.begin (), r.end ());
		}
		return out;
	};
	auto same = [] (const std::vector<float>& a, const std::vector<float>& b) {
		return a.size () == b.size () && std::memcmp (a.data (), b.data (), a.size () * sizeof (float)) == 0;
	};

	bool repeat = true, fresh = true;
	for (int p = 0; p < factoryPresetCount (); ++p)
		for (int q = 0; q < 2; ++q)
		{
			MinisonicDsp a, b;
			load (a, p, q);
			load (b, p, q);
			// Warm-up, as the rig does: one note, played and let go.
			std::vector<float> l (4800), r (4800);
			a.noteOn (60);
			a.render (l.data (), r.data (), 4800);
			a.noteOff (60);
			a.render (l.data (), r.data (), 4800);

			const auto first = pass (a), second = pass (a);
			double values[kNumParams];
			factoryPresetValues (p, values);
			const bool drift = values[kOscDrift] > 0.0;
			const bool ok = same (first, second);
			if (!drift)
				repeat = repeat && ok;
			const bool freshOk = same (pass (b), first);
			if (!drift)
				fresh = fresh && freshOk;
			else if (!freshOk)
				std::printf ("      %-14s %s: a fresh instance differs (DRIFT: its warm-up started at a different time)\n",
				             factoryPresetName (p), q ? "HIGH" : "LOW ");
			if (!drift && !freshOk)
				std::printf ("      %-14s %s: a fresh instance differs\n", factoryPresetName (p), q ? "HIGH" : "LOW ");
			if (!ok)
				std::printf ("      %-14s %s: the repeat differs%s\n", factoryPresetName (p), q ? "HIGH" : "LOW ",
				             drift ? " (DRIFT is up: its warm-up runs on across a reset, as intended)" : "");
		}
	check (repeat, "repeatable: every preset without DRIFT plays a chord bit-identically after reset(), LOW and HIGH");
	check (fresh, "repeatable: without DRIFT, a fresh instance plays the same as one that was used and reset");
}

//------------------------------------------------------------------------
/** THE FACTORY PRESETS: each one, applied as the processor applies it,
    plays A4 for two seconds at a sensible level, finite, and lets go. */
void testPresets ()
{
	const int count = factoryPresetCount ();
	check (count == 12, "presets: twelve factory presets");

	bool decode = true;
	for (int i = 0; i < count; ++i)
		decode = decode && presetIndexFromNormalized (presetNormalizedFromIndex (i)) == i      // VST3
		                && presetIndexFromNormalized (static_cast<double> (i) / count) == i;   // AU wrapper
	check (decode, "presets: program index decodes from both the VST3 and the AU convention");

	bool allOk = true;
	for (int p = 0; p < count; ++p)
	{
		double values[kNumParams];
		if (!factoryPresetValues (p, values))
		{
			allOk = false;
			continue;
		}
		MinisonicDsp dsp;
		dsp.setSampleRate (kRate);
		for (int i = 0; i < kParamCount; ++i)
			dsp.setParam (static_cast<ParamID> (i), kParams[i].toInternal (values[i]));
		dsp.reset ();

		int cables = 0;
		for (int j = 1; j < kNumJacks; ++j)
			if (isInputJack (j) && dsp.patchSource (j) != kJackNone)
				++cables;

		ExtFeed feed;
		feed.on = patchesExtIn (dsp);
		double peak = 0.0, sumSq = 0.0;
		bool fin = true;
		dsp.noteOn (69);
		renderProbeExt (dsp, static_cast<int> (2.0 * kRate), feed, [&] (float l, float r) {
			fin = fin && std::isfinite (l) && std::isfinite (r);
			peak = std::max ({peak, (double) std::fabs (l), (double) std::fabs (r)});
			sumSq += 0.5 * ((double) l * l + (double) r * r);
		});
		dsp.noteOff (69);
		feed.on = false;   // the input goes quiet too: HOLD keeps the VCA open
		double tail = 0.0;
		renderProbe (dsp, static_cast<int> (6.0 * kRate), [] (float, float) {});
		renderProbe (dsp, 4800, [&] (float l, float r) { tail = std::max ({tail, (double) std::fabs (l), (double) std::fabs (r)}); });

		// Two octaves either side: nothing much louder anywhere on the keyboard.
		double wide = 0.0;
		for (int note : { 45, 93 })
		{
			dsp.reset ();
			dsp.noteOn (note);
			feed.on = patchesExtIn (dsp);
			renderProbeExt (dsp, static_cast<int> (2.0 * kRate), feed, [&] (float l, float r) {
				fin = fin && std::isfinite (l) && std::isfinite (r);
				wide = std::max ({wide, (double) std::fabs (l), (double) std::fabs (r)});
			});
			dsp.noteOff (note);
			renderProbe (dsp, static_cast<int> (6.0 * kRate), [] (float, float) {});
		}
		std::printf ("      %-14s A2/A6 peak %6.2f dBFS\n", factoryPresetName (p), dbfs (wide));
		allOk = allOk && dbfs (wide) < 0.0;

		const double rms = std::sqrt (sumSq / (2.0 * kRate));
		std::printf ("      %-14s %2d cables  peak %6.2f dBFS  RMS %6.2f dBFS  after release %7.1f dBFS\n",
		             factoryPresetName (p), cables, dbfs (peak), dbfs (rms), dbfs (tail));
		allOk = allOk && fin && cables > 0 && std::fabs (dbfs (peak) + 6.0) < 1.0 && dbfs (tail) < -60.0;
	}
	check (allOk, "presets: each plays A4 finite, level-matched to -6 dBFS peak (+-1 dB), silent 6 s after release");
}

//------------------------------------------------------------------------
void testMultRingSync ()
{
	MinisonicDsp dsp;
	dsp.setSampleRate (kRate);
	unplugAll (dsp);
	dsp.reset ();

	// MULT: OSC1 OUT2 into MULT IN; OUT1..3 are exact copies.
	dsp.setPatch (kJackMultIn, kJackOsc1Out2);
	bool same = true;
	renderProbe (dsp, 1000, [&] (float, float) {
		const double v = dsp.jackValue (kJackOsc1Out2);
		same = same && dsp.jackValue (kJackMultOut1) == v && dsp.jackValue (kJackMultOut2) == v
		            && dsp.jackValue (kJackMultOut3) == v;
	});
	check (same, "MULT: OUT1, OUT2, OUT3 are exact copies of IN");

	dsp.setPatch (kJackMultOut1, kJackOsc1Out1);
	check (dsp.patchSource (kJackMultOut1) == kJackNone, "MULT: an output jack cannot take a cable in");

	// SUM: unity gain, not averaged: noise + square + KBD CV.
	{
		MinisonicDsp s;
		s.setSampleRate (kRate);
		unplugAll (s);
		s.reset ();
		s.setPatch (kJackSumIn1, kJackOsc1Out2);
		s.setPatch (kJackSumIn2, kJackNoise);
		s.setPatch (kJackSumIn3, kJackOsc2Out1);
		bool exact = true;
		double peak = 0.0;
		renderProbe (s, 4800, [&] (float, float) {
			const double expect = s.jackValue (kJackOsc1Out2) + s.jackValue (kJackNoise) + s.jackValue (kJackOsc2Out1);
			exact = exact && std::fabs (s.jackValue (kJackSumOut) - expect) < 1e-12;
			peak = std::max (peak, std::fabs (s.jackValue (kJackSumOut)));
		});
		std::printf ("      SUM of three full-level signals: peak %.2f\n", peak);
		check (exact && peak > 1.5, "SUM: OUT = IN1 + IN2 + IN3 at unity gain, not averaged or limited");

		// A loop: SUM OUT back into SUM IN1 runs away like hardware would,
		// but stays finite and bounded.
		s.setPatch (kJackSumIn1, kJackSumOut);
		s.setPatch (kJackPan1, kJackSumOut);
		bool fin = true;
		renderProbe (s, 4800, [&] (float l, float r) { fin = fin && std::isfinite (l) && std::isfinite (r); });
		check (fin && std::fabs (s.jackValue (kJackSumOut)) <= 16.0, "SUM: fed back into itself stays finite and bounded");
	}

	// RING: OSC1's saw times itself = saw^2 x ring level, every sample.
	dsp.setPatch (kJackRingA, kJackMultOut2);
	dsp.setPatch (kJackRingB, kJackMultOut3);
	renderProbe (dsp, 1000, [] (float, float) {});
	int near = 0, n = 2000;
	renderProbe (dsp, n, [&] (float, float) {
		const double v = dsp.jackValue (kJackOsc1Out2);
		near += std::fabs (dsp.jackValue (kJackRingOut) - v * v * 0.8) < 1e-6;
	});
	check (near == n, "RING: A x B x level");

	// OUT1 and OUT2: the same saw (the hardware's MOD and SIG outputs).
	{
		bool same = true;
		renderProbe (dsp, 2000, [&] (float, float) {
			same = same && dsp.jackValue (kJackOsc1Out1) == dsp.jackValue (kJackOsc1Out2)
			       && dsp.jackValue (kJackOsc2Out1) == dsp.jackValue (kJackOsc2Out2);
		});
		check (same, "OSC OUT1 and OUT2 carry the same saw");
	}

	// SYNC: OSC2 hard-synced to OSC1 runs at OSC1's frequency.
	dsp.setPatch (kJackOsc2Sync, kJackOsc1Out2);
	setPlain (dsp, kOsc2SyncLev, 100.0);
	setPlain (dsp, kOsc1Freq, 220.0);
	setPlain (dsp, kOsc2Freq, 370.0);
	dsp.reset ();
	renderProbe (dsp, 4800, [] (float, float) {});
	const double synced = measureHz (dsp, kJackOsc2Out1, 0.5);
	std::printf ("      OSC2 (370 Hz) hard-synced to OSC1 (220 Hz): fundamental period at %.2f Hz\n", synced);
	// Rising zero crossings of a synced saw: one at the reset each cycle
	// plus one mid-ramp, so the count is a multiple of 220.
	check (std::fabs (std::fmod (synced + 1.0, 220.0) - 1.0) < 1.0, "SYNC 100 %: OSC2 locks to OSC1's period");

	// THE HARDWARE'S SOFT LOCK: a small spike only resets OSC2 near the end
	// of its ramp, so OSC2 (640 Hz free) pulls up to exactly 3 x 220 Hz,
	// and every cycle is a whole ramp - no jumps mid-cycle.
	double fullRamp = 0.0;
	auto resets = [&] (double seconds, double& smallestRamp) {
		int count = 0;
		fullRamp = 0.0;
		double last = dsp.jackValue (kJackOsc2Out1), top = -10.0;
		bool armed = true;
		smallestRamp = 10.0;
		bool first = true;
		renderProbe (dsp, static_cast<int> (seconds * kRate), [&] (float, float) {
			const double v = dsp.jackValue (kJackOsc2Out1);
			top = std::max (top, v);
			if (v - last >= 0.0)
				armed = true;
			else if (armed && v - last < -0.3)
			{
				armed = false;
				if (!first)
				{
					smallestRamp = std::min (smallestRamp, top);
					fullRamp = std::max (fullRamp, top);
				}
				first = false;
				++count;
				top = -10.0;
			}
			last = v;
		});
		return count;
	};
	setPlain (dsp, kOsc2Freq, 640.0);
	setPlain (dsp, kOsc2SyncLev, 100.0 * 0.2 / 4.75);   // a spike of 0.2 ramp heights
	dsp.reset ();
	renderProbe (dsp, 9600, [] (float, float) {});
	double lowTop = 0.0;
	const int locked = resets (1.0, lowTop);
	std::printf ("      OSC2 640 Hz free, small sync: %d resets in 1 s, shortest ramp peaks at %.2f of a full one\n",
	             locked, lowTop / fullRamp);
	check (std::abs (locked - 660) <= 1, "SYNC low: OSC2 pulls into lock at 3 x OSC1 (660 Hz)");
	// A spike of 0.2 can only reset a ramp past 0.8 of the way: its peak
	// is at least 2 x 0.8 - 1 = 0.6 of a full ramp's.
	check (lowTop / fullRamp > 0.6, "SYNC low: resets only near the threshold, so every ramp is nearly whole");

	setPlain (dsp, kOsc2SyncLev, 0.0);
	dsp.reset ();
	renderProbe (dsp, 9600, [] (float, float) {});
	const int free = resets (1.0, lowTop);
	check (std::abs (free - 640) <= 1, "SYNC 0 %: OSC2 runs free at 640 Hz");

	// The sync source's SIG almost off: on the hardware the pulse came from
	// the comparator, so it still syncs.
	setPlain (dsp, kOsc1Sig, 5.0);
	setPlain (dsp, kOsc2SyncLev, 100.0);
	dsp.reset ();
	renderProbe (dsp, 9600, [] (float, float) {});
	const int quiet = resets (1.0, lowTop);
	check (quiet >= 659 && quiet <= 661, "SYNC: OSC1 at 5 % SIG still hard-syncs OSC2");
}

//------------------------------------------------------------------------
void testEnvelopes ()
{
	MinisonicDsp dsp;
	dsp.setSampleRate (kRate);
	dsp.reset ();
	setPlain (dsp, kEs1Attack, 100.0);
	setPlain (dsp, kEs1Decay, 1000.0);

	// HOLD opens ES1 without a key.
	setPlain (dsp, kEs1Hold, 1.0);
	int reached = -1;
	for (int i = 0; i < kRate && reached < 0; ++i)
	{
		float l, r;
		dsp.render (&l, &r, 1);
		if (dsp.envelope (0) >= 1.0) reached = i;
	}
	std::printf ("      ES1 attack 100 ms: reached full scale after %.1f ms\n", reached * 1000.0 / kRate);
	check (reached > 0 && std::fabs (reached * 1000.0 / kRate - 100.0) < 2.0, "ES1: ATT is the time to full scale (HOLD as gate)");
	check (dsp.envelope (1) == 0.0, "HOLD does not open ES2");

	setPlain (dsp, kEs1Hold, 0.0);
	renderProbe (dsp, static_cast<int> (kRate), [] (float, float) {});
	check (std::fabs (dbfs (dsp.envelope (0)) + 60.0) < 0.5, "ES1: DECAY is the time to fall 60 dB");

	// +E and -E follow ES1, scaled by their levels (50 % = 2.5 V).
	setPlain (dsp, kEs1Trig, 1.0);
	renderProbe (dsp, static_cast<int> (0.2 * kRate), [] (float, float) {});
	check (std::fabs (dsp.jackValue (kJackEnvPlus) - 2.5) < 1e-6 && std::fabs (dsp.jackValue (kJackEnvMinus) + 2.5) < 1e-6,
	       "ENV: +E and -E are ES1 at +-level (TRIG button as gate, default ES1 EG OUT -> ENV IN1)");

	// EG OUT: each envelope on its own jack.
	check (dsp.jackValue (kJackEs1EgOut) == dsp.envelope (0) && dsp.jackValue (kJackEs2EgOut) == dsp.envelope (1)
	       && dsp.envelope (0) > 0.99, "ES EG OUT: the raw envelope, 0..1");

	// NO INTERNAL ROUTING: unplug ENV IN1 and +E/-E are silent, ES1 open or not.
	dsp.setPatch (kJackEnvIn1, kJackNone);
	renderProbe (dsp, 64, [] (float, float) {});
	check (dsp.jackValue (kJackEnvPlus) == 0.0 && dsp.jackValue (kJackEnvMinus) == 0.0,
	       "ENV: nothing patched in, nothing out (no hidden link to ES1)");

	// The two inputs sum; both +E jacks and both -E jacks carry the same.
	dsp.setPatch (kJackEnvIn1, kJackEs1EgOut);
	dsp.setPatch (kJackEnvIn2, kJackEs1EgOut);
	renderProbe (dsp, 64, [] (float, float) {});
	check (std::fabs (dsp.jackValue (kJackEnvPlus) - 5.0) < 1e-6 && dsp.jackValue (kJackEnvPlus2) == dsp.jackValue (kJackEnvPlus)
	       && std::fabs (dsp.jackValue (kJackEnvMinus) + 5.0) < 1e-6 && dsp.jackValue (kJackEnvMinus2) == dsp.jackValue (kJackEnvMinus),
	       "ENV: IN1 + IN2 summed; +E x2 and -E x2 outputs");
	check (lampBrightness (1.0) == 1.0 && lampBrightness (0.0) == 0.0, "lamp brightness: 0 and 1 at the ends");
}

//------------------------------------------------------------------------
void testRobustness ()
{
	MinisonicDsp dsp;
	dsp.setSampleRate (kRate);
	dsp.reset ();

	dsp.render (nullptr, nullptr, 64);
	float l = 0.f, r = 0.f;
	dsp.render (&l, &r, 0);
	check (true, "zero frames and null buffers do not crash");

	// The nastiest feedback: filter into itself at full resonance, swept
	// at audio rate by its own output, with noise in the mult.
	dsp.setPatch (kJackMultIn, kJackFilterOut);
	dsp.setPatch (kJackSumIn1, kJackMultOut1);
	dsp.setPatch (kJackSumIn2, kJackNoise);
	dsp.setPatch (kJackFilterIn, kJackSumOut);
	dsp.setPatch (kJackFilterCv2, kJackMultOut2);
	dsp.setPatch (kJackPan1, kJackFilterOut);
	setPlain (dsp, kFilterResp, 100.0);
	setPlain (dsp, kFilterLevel, 100.0);
	setPlain (dsp, kFilterFreq, 20000.0);
	bool finiteOk = true;
	double peak = 0.0;
	renderProbe (dsp, static_cast<int> (2 * kRate), [&] (float a, float b) {
		finiteOk = finiteOk && std::isfinite (a) && std::isfinite (b);
		peak = std::max ({peak, (double) std::fabs (a), (double) std::fabs (b)});
	});
	std::printf ("      self-modulating resonant filter feedback: peak %.2f dBFS\n", dbfs (peak));
	check (finiteOk && peak < 20.0, "feedback patch at full resonance stays finite and bounded");

	// THE SMOOTHER: a 48 dB jump in output level never moves the gain more
	// than ~1 % of the jump per sample.
	MinisonicDsp g;
	g.setSampleRate (kRate);
	unplugAll (g);
	g.setPatch (kJackPan1, kJackKbdTrig1);   // a constant 1 into pan 1
	setPlain (g, kPan1, -100.0);
	g.noteOn (60);
	setPlain (g, kOutputLevel, -48.0);
	g.reset ();
	setPlain (g, kOutputLevel, 0.0);
	double prev = -1.0, maxStep = 0.0;
	renderProbe (g, 4800, [&] (float a, float) {
		if (prev >= 0.0) maxStep = std::max (maxStep, std::fabs (a - prev));
		prev = a;
	});
	std::printf ("      output level 0 -> 1 jump: largest step %.4f per sample\n", maxStep);
	check (maxStep < 0.01, "knob smoothing: no step larger than 1 % per sample");
}

//------------------------------------------------------------------------
bool allDrawable (const std::string& s)
{
	for (uint32_t c : Lettering::codePoints (s))
		if (c != ' ' && Lettering::glyphFor (c) == nullptr)
			return false;
	return true;
}

/** The header (preset window, wordmark button) and the About box: every
    preset name fits the window, and every About row fits the box at its
    worst. */
void testHeaderAndAbout ()
{
	using namespace Layout;
	using namespace About;
	std::printf ("\n-- the preset window and the About box\n");

	const Rect logo = logoRect ();
	const double half = Lettering::width ("MINISONIC", kTextWordmark) / 2.0;
	check (logo.left <= kWordmarkX - half && logo.right >= kWordmarkX + half
	           && logo.top <= kWordmarkY - kTextWordmark.height () / 2.0
	           && logo.bottom >= kWordmarkY + kTextWordmark.height () / 2.0,
	       "the wordmark's button covers MINISONIC");
	check (logo.right < kPresetDisplay.left - 40 && kPresetDisplay.right <= kEditorWidth - 4
	           && kPresetDisplay.bottom < kPlate.top - 4,
	       "the preset window sits in the header, clear of the wordmark and the plate");
	const double nameRoom = (kPresetDisplay.right - kPresetDisplay.left) / 2.0 - kPresetArrowZone - 8.0;
	bool namesFit = true;
	for (int i = 0; i < factoryPresetCount (); ++i)
	{
		std::string n = std::string (factoryPresetName (i)) + " *";
		for (auto& c : n)
			c = static_cast<char> (std::toupper (static_cast<unsigned char> (c)));
		// centred 8 px right of the middle; the number takes ~20 px on the left
		if (Lettering::width (n, kTextPresetName) / 2.0 > nameRoom - 24.0 || !allDrawable (n))
		{
			namesFit = false;
			std::printf ("      too wide: %s\n", n.c_str ());
		}
	}
	check (namesFit, "every preset name (with its *) fits the preset window");

	const std::string dev = "/Users/andy/DXi-DEv/Minisonic/build/VST3/Release/Minisonic.vst3";
	check (bundlePath (dev + "/Contents/MacOS/Minisonic") == dev, "the VST3 bundle is found from its binary");
	check (bundlePath ("/Library/Audio/Plug-Ins/Components/Minisonic.component/Contents/Resources/"
	                   "plugin.vst3/Contents/MacOS/Minisonic")
	           == "/Library/Audio/Plug-Ins/Components/Minisonic.component",
	       "under the AU wrapper the .component is what is named");

	std::string deep = "/Volumes/Projects";
	for (int i = 0; i < 20; ++i)
		deep += "/a-very-long-folder-name-" + std::to_string (i);
	deep += "/Minisonic.vst3";
	Info info;
	info.version = "22.22.222.2222";
	info.commit = "abcdef0"; info.branch = "feature/a-rather-long-branch"; info.dirty = true;
	info.audio = { true, 192000.0, 8192, 64, 2, 2 };
	info.hostName = "Steinberg Cubase Pro 14.0.30";
	info.processName = "Cubase 14";
	info.binaryPath = deep + "/Contents/MacOS/Minisonic";
	const auto rs = rows (info);
	bool fits = rs.size () == 8;
	const double labelRoom = kAboutValueX - kAboutLabelX - 10.0;
	for (const auto& r : rs)
	{
		fits = fits && Lettering::width (r.label, kTextAboutLabel) <= labelRoom && allDrawable (r.label);
		for (const auto& l : r.lines)
			fits = fits && textWidth (l) <= kAboutValueW && allDrawable (l);
	}
	check (fits, "all eight About rows fit the box, labels and values");
	const double lastY = rowCentreY (rs, rs.size () - 1)
	                     + kAboutLineGap * static_cast<double> (rs.back ().lines.size () - 1);
	check (lastY + 10.0 < kAboutFooterY - 16.0, "the About rows clear the footer");
	const double boxW = (kAboutBox.right - kAboutBox.left) - 48.0;
	std::printf ("      tagline %.0f px of %.0f\n", textWidth (kAboutTagline), boxW);
	check (textWidth (kAboutTagline) <= boxW && allDrawable (kAboutTagline), "the About tagline fits");
	check (Lettering::width (kAboutFooter, kTextAboutNote) <= boxW && allDrawable (kAboutFooter), "the About footer fits");
	check (Lettering::width ("MINISONIC", kTextWordmark) <= boxW
	           && kAboutWordmarkY + kTextWordmark.height () / 2.0 < kAboutBox.top + 62.0,
	       "the wordmark fits the About box's header band");
}

//------------------------------------------------------------------------
/** FILTER MODEL: MODERN (the state-variable filter) and ORIGINAL (the
    diode ladder). The ladder should do what the article says its
    hardware does. */
void testFilterModels ()
{
	std::printf ("\n-- the filter: MODERN and ORIGINAL\n");
	check (paramDef (kFilterModel).defaultNormalized () == 0.0, "FILTER MODEL defaults to MODERN (old projects unchanged)");

	// The gain at hz through EXT IN -> FILTER IN, after it settles.
	auto gainDb = [] (double model, double cutoff, double resp, double hz, double amp = 0.05) {
		MinisonicDsp dsp;
		dsp.setSampleRate (kRate);
		unplugAll (dsp);
		dsp.setPatch (kJackFilterIn, kJackExtIn);
		setPlain (dsp, kFilterModel, model);
		setPlain (dsp, kFilterFreq, cutoff);
		setPlain (dsp, kFilterResp, resp);
		setPlain (dsp, kFilterLevel, 100.0);
		dsp.reset ();
		const int settle = static_cast<int> (kRate * 0.5), n = static_cast<int> (kRate * 0.25);
		double peak = 0.0;
		float l = 0.f, r = 0.f;
		for (int i = 0; i < settle + n; ++i)
		{
			const float x = static_cast<float> (amp * std::sin (2.0 * kPi * hz * i / kRate));
			dsp.render (&l, &r, 1, &x);
			if (i >= settle)
				peak = std::max (peak, std::fabs (dsp.jackValue (kJackFilterOut)));
		}
		return 20.0 * std::log10 (peak / amp + 1e-12);
	};

	// MODERN: 12 dB/oct, whatever RESPONSE.
	const double m1 = gainDb (0, 300, 0, 2400), m2 = gainDb (0, 300, 0, 4800);
	std::printf ("      MODERN, 300 Hz, RESP 0: 2.4k %.1f dB, 4.8k %.1f dB (%.1f dB/oct)\n", m1, m2, m1 - m2);
	check (std::fabs ((m1 - m2) - 12.0) < 1.0, "MODERN: 12 dB/oct");

	// ORIGINAL at RESP 0: unity in the passband, a gentle (about 6 dB/oct)
	// roll-off near it that steepens to 12-15 dB/oct well above.
	const double dc = gainDb (1, 2000, 0, 50);
	const double near1 = gainDb (1, 4000, 0, 800), near2 = gainDb (1, 4000, 0, 1600);
	const double far1 = gainDb (1, 1000, 0, 1000), far2 = gainDb (1, 1000, 0, 2000);
	std::printf ("      ORIGINAL, RESP 0: passband %.1f dB; near the top %.1f dB/oct; an octave above FREQ %.1f dB/oct\n",
	             dc, near1 - near2, far1 - far2);
	check (std::fabs (dc) < 0.5, "ORIGINAL: unity passband at RESP 0");
	check (near1 - near2 > 4.0 && near1 - near2 < 9.0, "ORIGINAL: about 6 dB/oct near the passband (the article's tone control)");
	check (far1 - far2 > 11.0 && far1 - far2 < 17.0, "ORIGINAL: 12-15 dB/oct around FREQ (the article's \"in practice\")");

	// RESPONSE: the peak at FREQ grows, and the passband DROPS (the
	// MODERN one does not).
	const double pass0 = gainDb (1, 3000, 0, 100), pass70 = gainDb (1, 3000, 70, 100);
	const double peak70 = gainDb (1, 3000, 70, 3000), off70 = gainDb (1, 3000, 70, 2000);
	const double mPass0 = gainDb (0, 3000, 0, 100), mPass70 = gainDb (0, 3000, 70, 100);
	std::printf ("      ORIGINAL 3 kHz: passband %.1f -> %.1f dB at RESP 70 %%, peak %.1f dB (vs %.1f at 2 kHz); MODERN passband %.1f -> %.1f\n",
	             pass0, pass70, peak70, off70, mPass0, mPass70);
	check (pass70 < pass0 - 2.0, "ORIGINAL: RESPONSE takes level out of the passband");
	check (std::fabs (mPass70 - mPass0) < 0.5, "MODERN: RESPONSE leaves the passband alone");
	check (peak70 > pass70 + 6.0 && peak70 > off70 + 3.0, "ORIGINAL: RESPONSE makes a peak at FREQ");

	// Self-oscillation: at RESP 100 % from about 2 kHz up, with no input -
	// a steady sine at FREQ - and not low down.
	auto selfOsc = [] (double cutoff, double& hzOut) {
		MinisonicDsp dsp;
		dsp.setSampleRate (kRate);
		unplugAll (dsp);
		dsp.setPatch (kJackFilterIn, kJackExtIn);
		setPlain (dsp, kFilterModel, 1);
		setPlain (dsp, kFilterFreq, cutoff);
		setPlain (dsp, kFilterResp, 100.0);
		setPlain (dsp, kFilterLevel, 100.0);
		dsp.reset ();
		float l = 0.f, r = 0.f, kick = 0.01f, zero = 0.f;
		dsp.render (&l, &r, 1, &kick);
		const int settle = static_cast<int> (kRate * 1.0), n = static_cast<int> (kRate * 0.5);
		double peak = 0.0, last = 0.0;
		int crossings = 0;
		for (int i = 0; i < settle + n; ++i)
		{
			dsp.render (&l, &r, 1, &zero);
			const double v = dsp.jackValue (kJackFilterOut);
			if (i >= settle)
			{
				peak = std::max (peak, std::fabs (v));
				crossings += (last <= 0.0 && v > 0.0);
			}
			last = v;
		}
		hzOut = crossings / 0.5;
		return peak;
	};
	double hz4k = 0.0, hz500 = 0.0, hz12k = 0.0;
	const double osc4k = selfOsc (4000, hz4k), osc12k = selfOsc (12000, hz12k), osc500 = selfOsc (500, hz500);
	std::printf ("      self-oscillation at RESP 100 %%: 4 kHz dial -> %.3f at %.0f Hz; 12 kHz -> %.3f at %.0f Hz; 500 Hz -> %.5f\n",
	             osc4k, hz4k, osc12k, hz12k, osc500);
	check (osc4k > 0.05 && osc4k < 2.0 && std::fabs (hz4k / 4000.0 - 1.0) < 0.06,
	       "ORIGINAL: self-oscillates at FREQ (4 kHz), steady and bounded");
	check (osc12k > 0.05 && osc12k < 2.0 && std::fabs (hz12k / 12000.0 - 1.0) < 0.06, "ORIGINAL: and at 12 kHz");
	check (osc500 < 0.001, "ORIGINAL: no self-oscillation low down (the hardware's starts about 2 kHz)");

	// The input pair saturates: a loud input is compressed, a quiet one not.
	const double quiet = gainDb (1, 8000, 0, 200, 0.05), loud = gainDb (1, 8000, 0, 200, 1.0);
	std::printf ("      ORIGINAL drive: 0.05 in %.2f dB, 1.0 in %.2f dB\n", quiet, loud);
	check (std::fabs (quiet) < 0.3 && loud < -1.0 && loud > -6.0, "ORIGINAL: loud input compressed (diode warmth), quiet input clean");

	// Abuse: full RESPONSE, its own output fed back in, audio-rate FM from
	// both oscillators and the cutoff swept from the bottom to the top.
	{
		MinisonicDsp dsp;
		dsp.setSampleRate (kRate);
		unplugAll (dsp);
		setPlain (dsp, kFilterModel, 1);
		setPlain (dsp, kFilterResp, 100.0);
		dsp.setPatch (kJackSumIn1, kJackOsc1Out1);
		dsp.setPatch (kJackSumIn2, kJackFilterOut);
		dsp.setPatch (kJackFilterIn, kJackSumOut);
		dsp.setPatch (kJackFilterCv1, kJackOsc2Out1);
		dsp.setPatch (kJackPan1, kJackFilterOut);
		dsp.reset ();
		bool ok = true;
		double peak = 0.0;
		for (int step = 0; step <= 20; ++step)
		{
			setPlain (dsp, kFilterFreq, 20.0 * std::pow (1000.0, step / 20.0));
			renderProbe (dsp, 2400, [&] (float l, float r) {
				ok = ok && std::isfinite (l) && std::isfinite (r);
				peak = std::max (peak, std::fabs (dsp.jackValue (kJackFilterOut)));
			});
		}
		std::printf ("      ORIGINAL abused (feedback, FM, full sweep): peak %.2f\n", peak);
		check (ok && peak < 4.5, "ORIGINAL: finite and bounded under feedback, FM and a full sweep");
	}
}

//------------------------------------------------------------------------
/** QUALITY: LOW is the engine as it was; HIGH runs it 4x oversampled
    between half-band filters, with band-limited sync. Same levels, same
    notes; a factory preset leaves it alone. */
void testQuality ()
{
	std::printf ("\n-- QUALITY: LOW and HIGH\n");
	check (paramDef (kQuality).defaultNormalized () == 0.0, "QUALITY defaults to LOW (old projects unchanged)");
	check (isGlobalSetting (kQuality) && !isGlobalSetting (kFilterModel) && !isGlobalSetting (kNoiseColour),
	       "QUALITY is a plug-in setting: a factory preset leaves it as it is");

	// EXT IN straight to the output, in HIGH: up and down again, flat.
	auto throughRms = [] (double hz) {
		MinisonicDsp dsp;
		dsp.setSampleRate (kRate);
		unplugAll (dsp);
		dsp.setPatch (kJackPan1, kJackExtIn);
		setPlain (dsp, kPan1, -100.0);
		setPlain (dsp, kOutputLevel, 0.0);
		setPlain (dsp, kQuality, 1);
		dsp.reset ();
		float l = 0.f, r = 0.f;
		double sumSq = 0.0;
		const int n = static_cast<int> (kRate);
		for (int i = 0; i < 2 * n; ++i)
		{
			const float x = static_cast<float> (0.5 * std::sin (2.0 * kPi * hz * i / kRate));
			dsp.render (&l, &r, 1, &x);
			if (i >= n)
				sumSq += static_cast<double> (l) * l;
		}
		return 20.0 * std::log10 (std::sqrt (sumSq / n) / (0.5 / std::sqrt (2.0)));
	};
	const double at1k = throughRms (1000.0), at15k = throughRms (15000.0), at19k = throughRms (19000.0);
	std::printf ("      HIGH, EXT IN to the output: 1 kHz %+.3f dB, 15 kHz %+.3f dB, 19 kHz %+.3f dB\n", at1k, at15k, at19k);
	check (std::fabs (at1k) < 0.05 && std::fabs (at15k) < 0.05 && std::fabs (at19k) < 0.2,
	       "HIGH: the half-band filters are flat to 19 kHz");

	// Hard sync in HIGH still locks to OSC1.
	{
		MinisonicDsp dsp;
		dsp.setSampleRate (kRate);
		unplugAll (dsp);
		setPlain (dsp, kOsc1Freq, 443.3);
		setPlain (dsp, kOsc2Freq, 1517.7);
		setPlain (dsp, kOsc2SyncLev, 100.0);
		setPlain (dsp, kOsc2Sig, 100.0);
		setPlain (dsp, kQuality, 1);
		dsp.setPatch (kJackOsc2Sync, kJackOsc1Out1);
		dsp.reset ();
		float l, r;
		for (int i = 0; i < 4800; ++i)
			dsp.render (&l, &r, 1);
		// 3.42 of OSC2's ramps per OSC1 cycle: three cross zero rising,
		// the cut-short fourth does not. (LOW also shows a fourth: the
		// reset sample lands mid-way, at 0 - one of the glitches HIGH's
		// band-limited sync removes.)
		const double hz = measureHz (dsp, kJackOsc2Out1, 1.0);
		std::printf ("      HIGH, hard sync 1518 Hz to 443 Hz: %.1f rising zero crossings a second (3 per 443 Hz cycle)\n", hz);
		check (std::fabs (hz - 3.0 * 443.3) < 3.0, "HIGH: hard sync locks OSC2 to OSC1, three ramps and a cut-short one per cycle");
	}

	// Every factory preset in HIGH: the same level as in LOW, finite, and
	// switching back and forth while it plays is safe.
	bool same = true, fin = true;
	double worst = 0.0;
	for (int p = 0; p < factoryPresetCount (); ++p)
	{
		double values[kNumParams];
		factoryPresetValues (p, values);
		double peak[2] = { 0.0, 0.0 }, sumSq[2] = { 0.0, 0.0 };
		for (int q = 0; q < 2; ++q)
		{
			MinisonicDsp dsp;
			dsp.setSampleRate (kRate);
			for (int i = 0; i < kParamCount; ++i)
				dsp.setParam (static_cast<ParamID> (i), kParams[i].toInternal (values[i]));
			setPlain (dsp, kQuality, q);
			dsp.reset ();
			dsp.noteOn (69);
			ExtFeed feed;
			feed.on = patchesExtIn (dsp);
			renderProbeExt (dsp, static_cast<int> (2.0 * kRate), feed, [&] (float l, float r) {
				fin = fin && std::isfinite (l) && std::isfinite (r);
				peak[q] = std::max ({ peak[q], (double) std::fabs (l), (double) std::fabs (r) });
				sumSq[q] += 0.5 * ((double) l * l + (double) r * r);
			});
			if (q == 1)
			{
				// Flip LOW / HIGH every 10 ms for half a second.
				for (int k = 0; k < 50; ++k)
				{
					setPlain (dsp, kQuality, k & 1 ? 1 : 0);
					renderProbe (dsp, 480, [&] (float l, float r) {
						fin = fin && std::isfinite (l) && std::isfinite (r) && std::fabs (l) < 4.0 && std::fabs (r) < 4.0;
					});
				}
			}
		}
		// Loudness is the RMS: band-limited noise has higher sample peaks
		// than LOW's raw uniform noise at the same level.
		const double rms0 = std::sqrt (sumSq[0] / (2.0 * kRate)), rms1 = std::sqrt (sumSq[1] / (2.0 * kRate));
		const double diff = dbfs (rms1) - dbfs (rms0);
		worst = std::max (worst, std::fabs (diff));
		std::printf ("      %-14s RMS LOW %6.2f  HIGH %6.2f dBFS (%+.2f);  peak LOW %6.2f  HIGH %6.2f dBFS\n", factoryPresetName (p),
		             dbfs (rms0), dbfs (rms1), diff, dbfs (peak[0]), dbfs (peak[1]));
		same = same && std::fabs (diff) < 1.0;
	}
	check (same, "HIGH: every preset within 1 dB (RMS) of its LOW level");
	check (fin, "HIGH: finite, and switching QUALITY while playing is safe");
}

//------------------------------------------------------------------------
/** NOISE MODEL and COLOUR: MODERN WHITE is the stream it always was;
    ORIGINAL is Gaussian with the article's low cut; the colours tilt the
    spectrum and keep the level. */
void testNoiseModels ()
{
	std::printf ("\n-- the noise: MODERN / ORIGINAL, WHITE / BLUE / RED\n");
	check (paramDef (kNoiseModel).defaultNormalized () == 0.0 && paramDef (kNoiseColour).defaultNormalized () == 0.0,
	       "NOISE MODEL and COLOUR default to MODERN and WHITE (old projects unchanged)");
	check (std::string (enumName (kNoiseColour, 1)) == "Blue" && std::string (enumName (kNoiseColour, 2)) == "Red",
	       "NOISE COLOUR is named White / Blue / Red");

	// MODERN WHITE: exactly the old xorshift stream.
	{
		MinisonicDsp dsp;
		dsp.setSampleRate (kRate);
		unplugAll (dsp);
		setPlain (dsp, kNoiseLevel, 100.0);
		dsp.reset ();
		uint32_t state = 0x9E3779B9u;
		float l = 0.f, r = 0.f;
		bool same = true;
		for (int i = 0; i < 1000; ++i)
		{
			dsp.render (&l, &r, 1, nullptr);
			state ^= state << 13;
			state ^= state >> 17;
			state ^= state << 5;
			const double want = static_cast<double> (state) * (2.0 / 4294967296.0) - 1.0;
			same = same && std::fabs (dsp.jackValue (kJackNoise) - want) < 1e-12;
		}
		check (same, "MODERN WHITE is sample for sample the noise it was");
	}

	// Measures: overall RMS (through a 20 Hz high-pass), peak, and the
	// power below ~40 Hz (two poles) and in a band low (LP 200 Hz) and high (HP 5 kHz).
	struct Measure { double rms, peak, sub, low, high; };
	auto measure = [] (int model, int colour) {
		MinisonicDsp dsp;
		dsp.setSampleRate (kRate);
		unplugAll (dsp);
		setPlain (dsp, kNoiseLevel, 100.0);
		setPlain (dsp, kNoiseModel, model);
		setPlain (dsp, kNoiseColour, colour);
		dsp.reset ();
		auto a = [] (double hz) { return std::exp (-2.0 * kPi * hz / kRate); };
		const double aHp20 = a (20.0), aSub = a (40.0), aLow = a (200.0), aHigh = a (5000.0);
		double hpY = 0.0, hpX = 0.0, sub1 = 0.0, sub = 0.0, low = 0.0, highLp = 0.0;
		Measure m { 0, 0, 0, 0, 0 };
		float l = 0.f, r = 0.f;
		const int n = static_cast<int> (4.0 * kRate), skip = static_cast<int> (0.5 * kRate);
		for (int i = 0; i < n; ++i)
		{
			dsp.render (&l, &r, 1, nullptr);
			const double x = dsp.jackValue (kJackNoise);
			hpY = aHp20 * (hpY + x - hpX);
			hpX = x;
			sub1 = aSub * sub1 + (1.0 - aSub) * x;
			sub = aSub * sub + (1.0 - aSub) * sub1;
			low = aLow * low + (1.0 - aLow) * x;
			highLp = aHigh * highLp + (1.0 - aHigh) * x;
			if (i < skip)
				continue;
			m.rms += hpY * hpY;
			m.peak = std::max (m.peak, std::fabs (x));
			m.sub += sub * sub;
			m.low += low * low;
			m.high += (x - highLp) * (x - highLp);
		}
		m.rms = std::sqrt (m.rms / (n - skip));
		return m;
	};
	auto dB = [] (double p) { return 10.0 * std::log10 (p); };

	Measure w[2], b[2], rd[2];
	for (int model = 0; model < 2; ++model)
	{
		w[model] = measure (model, 0);
		b[model] = measure (model, 1);
		rd[model] = measure (model, 2);
		const char* name = model ? "ORIGINAL" : "MODERN  ";
		std::printf ("      %s RMS  white %.3f  blue %.3f  red %.3f;  high/low tilt vs white: blue %+.1f dB, red %+.1f dB\n",
		             name, w[model].rms, b[model].rms, rd[model].rms,
		             dB (b[model].high / b[model].low) - dB (w[model].high / w[model].low),
		             dB (rd[model].high / rd[model].low) - dB (w[model].high / w[model].low));
	}
	const double origVsModern = 20.0 * std::log10 (w[1].rms / w[0].rms);
	const double subCut = dB (w[1].sub / w[0].sub);
	std::printf ("      ORIGINAL vs MODERN: RMS %+.2f dB, below 40 Hz %+.1f dB, peak %.2f vs %.2f\n",
	             origVsModern, subCut, w[1].peak, w[0].peak);
	check (std::fabs (origVsModern) < 1.0, "ORIGINAL WHITE is as loud as MODERN (less only the 741's top roll-off)");
	check (subCut < -6.0, "ORIGINAL: the input cap's ~110 Hz high-pass takes the lows down");
	check (w[1].peak > 1.2 && w[1].peak <= 2.0, "ORIGINAL: Gaussian-like peaks past the uniform noise's 1.0, never past 2");
	bool matched = true, tilted = true;
	for (int model = 0; model < 2; ++model)
	{
		matched = matched && std::fabs (20.0 * std::log10 (b[model].rms / w[model].rms)) < 0.5
		                  && std::fabs (20.0 * std::log10 (rd[model].rms / w[model].rms)) < 0.5;
		const double blueTilt = dB (b[model].high / b[model].low) - dB (w[model].high / w[model].low);
		const double redTilt = dB (rd[model].high / rd[model].low) - dB (w[model].high / w[model].low);
		tilted = tilted && blueTilt > 8.0 && blueTilt < 20.0 && redTilt < -18.0;
	}
	check (matched, "BLUE and RED are level-matched to WHITE, in both models");
	check (tilted, "BLUE tilts up (+3 dB/oct), RED down (-6 dB/oct)");
}

//------------------------------------------------------------------------
/** RING MODEL: ORIGINAL is the SG3402 as Fig. 16 drives it - the
    modulator (B) squared off, the carrier (A) soft-clipping. */
void testRingModels ()
{
	std::printf ("\n-- the ring modulator: MODERN and ORIGINAL\n");
	check (paramDef (kRingModel).defaultNormalized () == 0.0, "RING MODEL defaults to MODERN (old projects unchanged)");

	// A and B both from EXT IN, held at a DC level: the output is f (x, x).
	auto ringOf = [] (int model, float x) {
		MinisonicDsp dsp;
		dsp.setSampleRate (kRate);
		unplugAll (dsp);
		dsp.setPatch (kJackRingA, kJackExtIn);
		dsp.setPatch (kJackRingB, kJackExtIn);
		setPlain (dsp, kRingModel, model);
		setPlain (dsp, kRingLevel, 100.0);
		dsp.reset ();
		float l = 0.f, r = 0.f;
		for (int i = 0; i < 64; ++i)
			dsp.render (&l, &r, 1, &x);
		return dsp.jackValue (kJackRingOut);
	};
	const double m05 = ringOf (0, 0.5f), o05 = ringOf (1, 0.5f);
	const double o2 = ringOf (1, 2.0f), m2 = ringOf (0, 2.0f);
	std::printf ("      A = B = 0.5: MODERN %.4f, ORIGINAL %.4f;  A = B = 2: MODERN %.3f, ORIGINAL %.4f\n", m05, o05, m2, o2);
	check (std::fabs (m05 - 0.25) < 1e-9, "MODERN: exactly A x B");
	check (std::fabs (o05 - 0.5 * std::tanh (2.5)) < 1e-6, "ORIGINAL: the modulator is squared off - carrier x tanh (5 B)");
	check (o2 <= 1.0 && o2 > 0.99, "ORIGINAL: the carrier soft-clips, never past 4/3 of the article's level");

	// A = a 1 kHz sine from EXT IN, B = OSC2's saw. ORIGINAL follows A's
	// level and hardly B's; MODERN follows both.
	auto rmsWithSig = [] (int model, double sig) {
		MinisonicDsp dsp;
		dsp.setSampleRate (kRate);
		unplugAll (dsp);
		dsp.setPatch (kJackRingA, kJackExtIn);
		dsp.setPatch (kJackRingB, kJackOsc2Out1);
		setPlain (dsp, kRingModel, model);
		setPlain (dsp, kRingLevel, 100.0);
		setPlain (dsp, kOsc2Freq, 110.0);
		setPlain (dsp, kOsc2Sig, sig);
		dsp.reset ();
		float l = 0.f, r = 0.f;
		double sumSq = 0.0;
		const int n = static_cast<int> (kRate);
		for (int i = 0; i < 2 * n; ++i)
		{
			const float x = static_cast<float> (0.5 * std::sin (2.0 * kPi * 1000.0 * i / kRate));
			dsp.render (&l, &r, 1, &x);
			if (i >= n)
				sumSq += dsp.jackValue (kJackRingOut) * dsp.jackValue (kJackRingOut);
		}
		return std::sqrt (sumSq / n);
	};
	const double oDrop = 20.0 * std::log10 (rmsWithSig (1, 100.0) / rmsWithSig (1, 50.0));
	const double mDrop = 20.0 * std::log10 (rmsWithSig (0, 100.0) / rmsWithSig (0, 50.0));
	std::printf ("      OSC2 SIG 100 %% vs 50 %%: MODERN %+.1f dB, ORIGINAL %+.1f dB\n", mDrop, oDrop);
	check (std::fabs (mDrop - 6.02) < 0.3, "MODERN: the output follows B's level");
	check (oDrop < 1.5, "ORIGINAL: the output hardly follows B's level (the chip's control port is saturated)");
}

//------------------------------------------------------------------------
/** ES/VCA MODEL: ORIGINAL is straight ramps (EG OUT), the VCA's curved
    law, and nothing faster than 15 ms. */
void testEsModels ()
{
	std::printf ("\n-- the ES/VCA: MODERN and ORIGINAL\n");
	check (paramDef (kEs1Model).defaultNormalized () == 0.0 && paramDef (kEs2Model).defaultNormalized () == 0.0,
	       "ES/VCA MODEL defaults to MODERN (old projects unchanged)");

	MinisonicDsp dsp;
	dsp.setSampleRate (kRate);
	unplugAll (dsp);
	dsp.setPatch (kJackEs1In, kJackExtIn);
	setPlain (dsp, kEs1Model, 1);
	setPlain (dsp, kEs1Attack, 100.0);
	setPlain (dsp, kEs1Decay, 200.0);
	setPlain (dsp, kEs1Level, 100.0);
	dsp.reset ();

	const float dc = 0.5f;
	float l = 0.f, r = 0.f;
	auto run = [&] (double seconds) {
		for (int i = 0; i < static_cast<int> (seconds * kRate); ++i)
			dsp.render (&l, &r, 1, &dc);
	};
	setPlain (dsp, kEs1Hold, 1);
	run (0.050);
	const double half = dsp.jackValue (kJackEs1EgOut);
	const double halfGain = dsp.jackValue (kJackEs1Out) / dc;
	run (0.051);
	const double full = dsp.jackValue (kJackEs1EgOut);
	std::printf ("      ORIGINAL attack 100 ms: EG OUT %.3f at 50 ms (VCA gain %.3f), %.3f at 101 ms\n", half, halfGain, full);
	check (std::fabs (half - 0.5) < 0.01 && full == 1.0, "ORIGINAL: the attack is a straight ramp, full at ATT");
	check (std::fabs (halfGain - 0.8176) < 0.01, "ORIGINAL: the VCA's curve - half the ramp is 82 % of the gain");

	setPlain (dsp, kEs1Hold, 0);
	run (0.100);
	const double down = dsp.jackValue (kJackEs1EgOut);
	run (0.101);
	const double gone = dsp.jackValue (kJackEs1EgOut);
	std::printf ("      ORIGINAL decay 200 ms: EG OUT %.3f at 100 ms, %.3f at 201 ms\n", down, gone);
	check (std::fabs (down - 0.5) < 0.01 && gone == 0.0 && dsp.jackValue (kJackEs1Out) == 0.0,
	       "ORIGINAL: the decay is a straight ramp, silent at DECAY");

	// Nothing faster than the hardware: ATT 1 ms takes 15 ms.
	setPlain (dsp, kEs1Attack, 1.0);
	dsp.reset ();
	setPlain (dsp, kEs1Hold, 1);
	int samples = 0;
	while (dsp.jackValue (kJackEs1EgOut) < 1.0 && samples < kRate)
	{
		dsp.render (&l, &r, 1, &dc);
		++samples;
	}
	std::printf ("      ORIGINAL with ATT at 1 ms: full after %.1f ms\n", 1000.0 * samples / kRate);
	check (std::fabs (1000.0 * samples / kRate - 15.0) < 0.5, "ORIGINAL: 15 ms at the fastest");

	// MODERN is what it was: ATT 1 ms is 1 ms.
	setPlain (dsp, kEs1Model, 0);
	dsp.reset ();
	samples = 0;
	while (dsp.jackValue (kJackEs1EgOut) < 1.0 && samples < kRate)
	{
		dsp.render (&l, &r, 1, &dc);
		++samples;
	}
	check (1000.0 * samples / kRate < 1.5, "MODERN: ATT 1 ms still 1 ms");
	setPlain (dsp, kEs1Hold, 0);
}

} // anonymous namespace

//------------------------------------------------------------------------
//------------------------------------------------------------------------
/** EXT IN LEVEL and its VU meter (Andy, 8 Dec 2026): Off to +6 dB, unity
    by default; the meter reads the signal after it with VU ballistics. */
void testExtInLevel ()
{
	std::printf ("\n-- EXT IN LEVEL and the VU meter\n");
	check (std::fabs (paramDef (kExtInLevel).toPlain (paramDef (kExtInLevel).defaultNormalized ())) < 1e-9,
	       "EXT IN LEVEL defaults to 0 dB (old projects unchanged)");
	check (isGlobalSetting (kExtInLevel), "EXT IN LEVEL is a plug-in setting: a factory preset leaves it as it is");

	auto jackPeak = [] (double db) {
		MinisonicDsp dsp;
		dsp.setSampleRate (kRate);
		unplugAll (dsp);
		setPlain (dsp, kExtInLevel, db);
		dsp.reset ();
		double peak = 0.0;
		float l, r;
		for (int i = 0; i < 4800; ++i)
		{
			const float x = static_cast<float> (0.25 * std::sin (2.0 * kPi * 1000.0 * i / kRate));
			dsp.render (&l, &r, 1, &x);
			if (i > 2400)
				peak = std::max (peak, std::fabs (dsp.jackValue (kJackExtIn)));
		}
		return peak;
	};
	const double unity = jackPeak (0.0), boost = jackPeak (6.0), cut = jackPeak (-12.0), off = jackPeak (-48.0);
	std::printf ("      EXT IN peak for a 0.25 sine: 0 dB %.4f, +6 dB %.4f, -12 dB %.4f, Off %.4f\n", unity, boost, cut, off);
	check (std::fabs (unity - 0.25) < 1e-3 && std::fabs (20.0 * std::log10 (boost / unity) - 6.0) < 0.05
	       && std::fabs (20.0 * std::log10 (cut / unity) + 12.0) < 0.05 && off == 0.0,
	       "EXT IN LEVEL: unity at 0 dB, +6 dB at the top, silence at Off");

	// The meter: a -18 dBFS sine reads 0 VU; a step reaches 99 % in about
	// 300 ms and overshoots by about 1.5 %, as IEC 60268-17 asks.
	auto meter = [] (double dbfs, double db, double seconds, double* at300ms, double* peakReading) {
		MinisonicDsp dsp;
		dsp.setSampleRate (kRate);
		unplugAll (dsp);
		setPlain (dsp, kExtInLevel, db);
		dsp.reset ();
		const double a = std::pow (10.0, dbfs / 20.0);
		float l, r;
		double peak = 0.0;
		const int n = static_cast<int> (seconds * kRate);
		for (int i = 0; i < n; ++i)
		{
			const float x = static_cast<float> (a * std::sin (2.0 * kPi * 1000.0 * i / kRate));
			dsp.render (&l, &r, 1, &x);
			peak = std::max (peak, dsp.extMeter ());
			if (at300ms && i == static_cast<int> (0.3 * kRate))
				*at300ms = dsp.extMeter ();
		}
		if (peakReading)
			*peakReading = peak;
		return dsp.extMeter ();
	};
	double at300 = 0.0, over = 0.0;
	const double zero = meter (-18.0, 0.0, 2.0, &at300, &over);
	const double boosted = meter (-18.0, 6.0, 2.0, nullptr, nullptr);
	std::printf ("      -18 dBFS sine: %+.2f VU; with +6 dB %+.2f VU; 300 ms after the step %.1f %%, overshoot %.1f %%\n",
	             20.0 * std::log10 (zero), 20.0 * std::log10 (boosted), 100.0 * at300 / zero, 100.0 * (over / zero - 1.0));
	check (std::fabs (20.0 * std::log10 (zero)) < 0.2, "the VU meter reads 0 VU for a -18 dBFS sine");
	check (std::fabs (20.0 * std::log10 (boosted) - 6.0) < 0.2, "and reads after EXT IN LEVEL");
	check (at300 / zero > 0.97 && at300 / zero < 1.03 && over / zero > 1.005 && over / zero < 1.03,
	       "VU ballistics: 99 % in 300 ms, about 1.5 % overshoot");
	double dummy = 0.0;
	const double silent = meter (-1000.0, 0.0, 0.5, nullptr, &dummy);   // a = 0
	check (silent == 0.0, "with nothing coming in, the needle rests at the stop");

	// The panel: the meter and LEV. sit inside the EXT IN box, clear of each other.
	const Layout::Rect m = Layout::kVuMeter;
	const Layout::Box* box = nullptr;
	for (const auto& b : Layout::kBoxes)
		if (std::string (b.title) == "EXT IN")
			box = &b;
	const Layout::Knob* lev = nullptr;
	for (const auto& k : Layout::kKnobs)
		if (k.tag == kExtInLevel)
			lev = &k;
	check (box && lev && m.left > box->r.left && m.right < box->r.right && m.top > box->r.top && m.bottom < box->r.bottom
	       && lev->x - lev->r - 7.0 > m.right && lev->x + lev->r + 7.0 < box->r.right,
	       "the VU meter and LEV. fit the EXT IN box, under the KEYBOARD");
}

//------------------------------------------------------------------------
/** DENORMALS: the processor flushes them (FTZ/DAZ on x86, FZ on ARM), and
    the DSP keeps its own tails out of them as well, for a host or a test
    that does not: a filter ringing out, the HIGH resamplers after a note,
    the model crossfades settling. */
void testDenormals ()
{
	std::printf ("\n-- denormals\n");
	{
		volatile double tiny = DBL_MIN;
		volatile float tinyF = FLT_MIN;
		ScopedFlushDenormals guard;
		const double d = tiny * 0.5;
		const float f = tinyF * 0.5f;
		check (d == 0.0 && f == 0.0f, "ScopedFlushDenormals flushes double and float results to zero");
	}
	{
		volatile double tiny = DBL_MIN;
		const double d = tiny * 0.5;
		check (d != 0.0, "and puts the FPU back as it found it");
	}

	auto den = [] (double v) { return v != 0.0 && std::fabs (v) < DBL_MIN; };
	bool clean = true;
	for (int q = 0; q < 2; ++q)
		for (int model = 0; model < 2; ++model)
			for (double resp : { 0.0, 100.0 })
			{
				MinisonicDsp dsp;
				dsp.setSampleRate (kRate);
				unplugAll (dsp);
				dsp.setPatch (kJackFilterIn, kJackExtIn);
				dsp.setPatch (kJackPan1, kJackFilterOut);
				setPlain (dsp, kFilterModel, model);
				setPlain (dsp, kFilterResp, resp);
				setPlain (dsp, kQuality, q);
				setPlain (dsp, kEs1Model, 1 - model);   // a crossfade heading for 0
				dsp.reset ();
				setPlain (dsp, kEs1Model, model);
				std::vector<float> l (256), r (256), ext (256);
				uint32_t st = 1;
				for (int b = 0; b < static_cast<int> (30.0 * kRate / 256); ++b)
				{
					for (float& e : ext)
					{
						st ^= st << 13; st ^= st >> 17; st ^= st << 5;
						e = (b < 50) ? static_cast<float> (st * (1.0 / 4294967296.0) - 0.5) : 0.0f;
					}
					dsp.render (l.data (), r.data (), 256, ext.data ());
					for (int i = 0; i < 256; ++i)
						clean = clean && !(l[i] != 0.f && std::fabs (l[i]) < FLT_MIN) && !(r[i] != 0.f && std::fabs (r[i]) < FLT_MIN);
					clean = clean && !den (dsp.jackValue (kJackFilterOut));
				}
			}
	check (clean, "no FTZ: a burst through the filter, then 30 s of silence, never leaves a denormal (LOW and HIGH)");

	bool presets = true;
	for (int p = 0; p < factoryPresetCount (); ++p)
	{
		double values[kNumParams];
		factoryPresetValues (p, values);
		MinisonicDsp dsp;
		dsp.setSampleRate (kRate);
		for (int i = 0; i < kParamCount; ++i)
			dsp.setParam (static_cast<ParamID> (i), kParams[i].toInternal (values[i]));
		setPlain (dsp, kQuality, 1);
		dsp.reset ();
		dsp.noteOn (57);
		ExtFeed feed;
		feed.on = patchesExtIn (dsp);
		std::vector<float> l (256), r (256), x (256);
		for (int b = 0; b < static_cast<int> (32.0 * kRate / 256); ++b)
		{
			if (b == static_cast<int> (1.0 * kRate / 256))
			{
				dsp.noteOff (57);
				feed.on = false;
			}
			for (int i = 0; i < 256; ++i)
				x[i] = feed.next ();
			dsp.render (l.data (), r.data (), 256, x.data ());
			for (int i = 0; i < 256; ++i)
				presets = presets && !(l[i] != 0.f && std::fabs (l[i]) < FLT_MIN) && !(r[i] != 0.f && std::fabs (r[i]) < FLT_MIN);
		}
	}
	check (presets, "no FTZ: every preset in HIGH, released and left 30 s, puts out no denormals");
}

/** Andy's test rig, 11 Dec 2026: its three findings, kept fixed. */
void testTestRigFindings ()
{
	std::printf ("\n-- the test rig's findings (11 Dec 2026)\n");
	constexpr double sr = 44100.0;

	auto defaults = [] (MinisonicDsp& dsp, bool high) {
		for (int p = 0; p < kNumParams; ++p)
			dsp.setParam (static_cast<ParamID> (p), kParams[p].toInternal (kParams[p].defaultNormalized ()));
		dsp.setParam (kQuality, high ? 1.0 : 0.0);
		dsp.reset ();
	};

	// 1. NaN/Inf: +E patched back into ENV's own input with LEVEL above 1
	//    is a loop gain above 1. It must stay bounded and finite.
	{
		MinisonicDsp dsp;
		dsp.setSampleRate (sr);
		defaults (dsp, false);
		setPlain (dsp, kEnvPlus, paramDef (kEnvPlus).plainMax);
		setPlain (dsp, kEnvMinus, paramDef (kEnvMinus).plainMax);
		dsp.setPatch (kJackEnvIn1, kJackKbdTrig1);
		dsp.setPatch (kJackMultIn, kJackEnvPlus);
		dsp.setPatch (kJackEnvIn2, kJackMultOut1);
		dsp.setPatch (kJackSumIn1, kJackEnvMinus2);
		dsp.reset ();
		dsp.noteOn (60);
		bool finiteOut = true;
		double envMax = 0.0;
		renderProbe (dsp, static_cast<int> (sr), [&] (float l, float r) {
			finiteOut = finiteOut && std::isfinite (l) && std::isfinite (r);
			envMax = std::max ({ envMax, std::fabs (dsp.jackValue (kJackEnvPlus)), std::fabs (dsp.jackValue (kJackEnvMinus)) });
		});
		std::printf ("      ENV fed back into itself at full LEVEL: |E| peaks at %.2f\n", envMax);
		check (finiteOut && envMax <= 16.0, "ENV feedback loop with gain above 1 stays finite, +E/-E clamped at 16");
	}

	// The default patch, one note, the level of one frequency relative
	// to the note's own (Hann window, single-bin DFT).
	auto relDb = [&] (bool high, int note, double probeHz) {
		MinisonicDsp dsp;
		dsp.setSampleRate (sr);
		defaults (dsp, high);
		dsp.noteOn (note);
		const int skip = 8192, n = 32768;
		std::vector<float> l (skip + n), r (skip + n);
		dsp.render (l.data (), r.data (), skip + n);
		auto bin = [&] (double hz) {
			double re = 0.0, im = 0.0;
			for (int i = 0; i < n; ++i)
			{
				const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * i / n);
				const double x = (l[skip + i] + r[skip + i]) * w;
				re += x * std::cos (2.0 * kPi * hz * i / sr);
				im -= x * std::sin (2.0 * kPi * hz * i / sr);
			}
			return re * re + im * im;
		};
		const double f0 = 440.0 * std::pow (2.0, (note - 69) / 12.0);
		return 10.0 * std::log10 (bin (probeHz) / bin (f0));
	};

	// 2. LOW: the windowed-sinc BLEP. C8's 6th harmonic folds to 18984 Hz
	//    (-24.7 dBc with polyBLEP, the rig's first report).
	const double c8 = 440.0 * std::pow (2.0, 39.0 / 12.0);
	const double lowAlias = relDb (false, 108, sr - 6.0 * c8);
	std::printf ("      LOW, C8 at 44.1 kHz: alias at %.0f Hz %.1f dBc\n", sr - 6.0 * c8, lowAlias);
	check (lowAlias < -34.0, "LOW: C8's folded 6th harmonic at least 34 dB down (was -24.7)");

	// 3. HIGH: the guard low-pass before the last half-band. C#7's 10th
	//    harmonic, just above Nyquist, folded to 21926 Hz at -32 dBc.
	//    (Also catches the down-sampler's calls running out of order.)
	const double cs7 = 440.0 * std::pow (2.0, 28.0 / 12.0);
	const double highAlias = relDb (true, 97, sr - 10.0 * cs7);
	const double highC8 = relDb (true, 108, sr - 6.0 * c8);
	std::printf ("      HIGH, C#7: alias at %.0f Hz %.1f dBc; C8 at %.0f Hz %.1f dBc\n", sr - 10.0 * cs7, highAlias, sr - 6.0 * c8, highC8);
	check (highAlias < -60.0 && highC8 < -60.0, "HIGH: no alias above -60 dBc next to Nyquist or from C8 (was -32)");

	// The guard itself: flat to 0.44 of the host rate, 80 dB down from its Nyquist.
	auto guardDb = [] (double fracOfHost) {
		HalfBand::GuardLowpass g;
		const double f = fracOfHost / 2.0;   // it runs at 2x
		double sumSq = 0.0;   // RMS, not the sampled peak, which misses the crest
		for (int i = 0; i < 40000; ++i)
		{
			const double y = g.process (std::sin (2.0 * kPi * f * i));
			if (i >= 20000) sumSq += y * y;
		}
		return 10.0 * std::log10 (2.0 * sumSq / 20000.0);
	};
	const double pass = guardDb (0.40), stop = guardDb (0.5);
	std::printf ("      guard low-pass: %.2f dB at 0.40 fs, %.1f dB at Nyquist\n", pass, stop);
	check (std::fabs (pass) < 0.1 && stop < -78.0, "guard low-pass flat in the pass band, 78 dB down at Nyquist");
}

//------------------------------------------------------------------------
// TestRig, 14 Dec 2026: moving a patch cable from the host clicked - the
// input jumped from its old source to its new one in a sample. Through
// setParam a cable now slides over 5 ms; setPatch (the tests' own way)
// is still instant.
void testPatchCrossfade ()
{
	std::printf ("\n-- moving a cable does not click (TestRig, 14 Dec 2026)\n");
	constexpr double sr = 44100.0;
	auto worstStep = [&] (bool viaParam) {
		MinisonicDsp dsp;
		dsp.setSampleRate (sr);
		unplugAll (dsp);
		dsp.setPatch (kJackPan1, kJackKbdCv1);   // a DC level straight out
		dsp.reset ();
		dsp.noteOn (45);                         // two octaves under A4: -2 V
		float l = 0.f, r = 0.f, lastL = 0.f;
		renderProbe (dsp, static_cast<int> (0.2 * sr), [&] (float a, float) { lastL = a; });
		if (viaParam)
			dsp.setParam (static_cast<ParamID> (patchParamOfJack (kJackPan1)), positionOfSourceJack (kJackNone));
		else
			dsp.setPatch (kJackPan1, kJackNone);
		double worst = 0.0;
		for (int i = 0; i < static_cast<int> (0.05 * sr); ++i)
		{
			dsp.render (&l, &r, 1);
			worst = std::max (worst, static_cast<double> (std::fabs (l - lastL)));
			lastL = l;
		}
		return std::make_pair (worst, static_cast<double> (std::fabs (l)));
	};
	const auto hard = worstStep (false);
	const auto soft = worstStep (true);
	std::printf ("      unplugging a DC cable: largest one-sample step %.4f at once, %.5f through setParam\n",
	             hard.first, soft.first);
	check (hard.first > 0.05, "setPatch is still instant (the test is measuring something)");
	check (soft.first < hard.first / 50.0, "a cable moved through setParam slides: no step");
	check (soft.second < 1e-3, "and it arrives: the unplugged input reads 0 after the slide");

	// A cable swept through every source in 20 ms (TestRig's fast sweep)
	// waits for it to stop, so it never passes through the DC ones.
	{
		MinisonicDsp dsp;
		dsp.setSampleRate (sr);
		unplugAll (dsp);
		dsp.reset ();
		dsp.noteOn (45);
		const ParamID pan1 = static_cast<ParamID> (patchParamOfJack (kJackPan1));
		const int perStep = static_cast<int> (0.020 * sr / kNumSourcePositions);
		double peak = 0.0;
		float l = 0.f, r = 0.f;
		for (int p = 0; p < kNumSourcePositions; ++p)
		{
			dsp.setParam (pan1, p);
			for (int i = 0; i < perStep; ++i)
			{
				dsp.render (&l, &r, 1);
				peak = std::max (peak, static_cast<double> (std::fabs (l)));
			}
		}
		std::printf ("      PAN 1 swept through all %d sources in 20 ms: output peaks at %.4f\n", kNumSourcePositions, peak);
		check (peak < 1e-3, "a cable swept fast through the sources does not pass through them");
	}
}

//------------------------------------------------------------------------
/** THE WHEELS (25 Dec 2026): pitch bend moves the keyboard CVs by KBD BEND
    semitones; the mod wheel is a jack, and does nothing unless patched. */
void testWheels ()
{
	std::printf ("\n-- pitch bend and mod wheel\n");

	check (bendOf (8192.0 / 16383.0) == 0.0 && bendOf (0.5) == 0.0 && bendOf (0.0) == -1.0 && bendOf (1.0) == 1.0
	           && bendOf (8200.0 / 16383.0) > 0.0,
	       "bend: MIDI's centre (8192) is exactly 0, the ends are -1 and +1");
	const ParamDef& range = paramDef (kKbdBend);
	check (range.toPlain (range.toNormalized (2.4)) == 2.0 && std::fabs (range.toInternal (range.toNormalized (7.0)) - 7.0 / 12.0) < 1e-12
	           && range.toPlain (range.defaultNormalized ()) == 2.0 && isGlobalSetting (kKbdBend),
	       "KBD BEND: whole semitones, 2 by default, left alone by presets");

	auto hz = [] (double rangeSt, double bend, double span) {
		MinisonicDsp dsp;
		dsp.setSampleRate (kRate);
		setPlain (dsp, kKbdBend, rangeSt);
		setPlain (dsp, kKbdSpan, span);
		dsp.reset ();
		dsp.noteOn (69);
		dsp.setPitchBend (bend);
		renderProbe (dsp, 9600, [] (float, float) {});
		return measureHz (dsp, kJackOsc1Out1, 1.0);
	};
	const double up = hz (2, 1, 1), down = hz (2, -1, 1), oct = hz (12, 1, 1), none = hz (0, 1, 1), narrow = hz (2, 1, 0.5);
	std::printf ("      A4 bent: +2 st %.2f, -2 st %.2f, +12 st %.2f, range 0 %.2f, +2 st at SPAN 0.5 %.2f Hz\n",
	             up, down, oct, none, narrow);
	check (std::fabs (up - 440.0 * std::exp2 (2.0 / 12.0)) < 0.3 && std::fabs (down - 440.0 * std::exp2 (-2.0 / 12.0)) < 0.3
	           && std::fabs (oct - 880.0) < 0.5 && std::fabs (none - 440.0) < 0.3 && std::fabs (narrow - up) < 0.1,
	       "bend: full travel is KBD BEND semitones each way, whatever SPAN says");

	// Both wheels glide, arrive, and stay put across a reset.
	MinisonicDsp dsp;
	dsp.setSampleRate (kRate);
	dsp.setPatch (kJackEnvIn2, kJackModWheel);
	dsp.reset ();
	renderProbe (dsp, 100, [] (float, float) {});
	const double cv0 = dsp.jackValue (kJackKbdCv1);
	dsp.setPitchBend (1.0);
	dsp.setModWheel (1.0);
	double worst = 0.0, last = 0.0;
	renderProbe (dsp, 24000, [&] (float, float) {
		const double v = dsp.jackValue (kJackModWheel);
		worst = std::max (worst, std::fabs (v - last));
		last = v;
	});
	bool ok = worst < 0.01 && last == 1.0 && dsp.jackValue (kJackEnvIn2) == 1.0;
	for (int cv : { kJackKbdCv1, kJackKbdCv2, kJackKbdCv3 })
		ok = ok && std::fabs (dsp.jackValue (cv) - cv0 - 2.0 / 12.0) < 1e-9;
	dsp.reset ();
	renderProbe (dsp, 1, [] (float, float) {});
	ok = ok && dsp.jackValue (kJackModWheel) == 1.0 && std::fabs (dsp.jackValue (kJackKbdCv1) - cv0 - 2.0 / 12.0) < 1e-9;
	check (ok, "the wheels reach their jacks without a step, on all three CVs, and stay put across a reset");

	// No factory preset hears the mod wheel; every one with the keyboard
	// patched hears the bend.
	bool deaf = true, bends = true;
	for (int p = 0; p < factoryPresetCount (); ++p)
	{
		auto play = [p] (double bend, double mod) {
			double values[kNumParams];
			factoryPresetValues (p, values);
			MinisonicDsp d;
			d.setSampleRate (kRate);
			for (int i = 0; i < kParamCount; ++i)
				d.setParam (static_cast<ParamID> (i), kParams[i].toInternal (values[i]));
			d.setPitchBend (bend);
			d.setModWheel (mod);
			d.reset ();
			d.noteOn (57);
			std::vector<float> l (24000), r (24000);
			d.render (l.data (), r.data (), 24000);
			l.insert (l.end (), r.begin (), r.end ());
			return l;
		};
		MinisonicDsp probe;
		double values[kNumParams];
		factoryPresetValues (p, values);
		bool keyed = false;
		for (int j = 1; j < kNumJacks; ++j)
			if (isInputJack (j))
			{
				const int s = patchSourceOf (values[patchParamOfJack (j)]);
				keyed = keyed || s == kJackKbdCv1 || s == kJackKbdCv2 || s == kJackKbdCv3;
				deaf = deaf && s != kJackModWheel;
			}
		const auto rest = play (0, 0);
		deaf = deaf && play (0, 1) == rest;
		bends = bends && (play (1, 0) != rest) == keyed;
	}
	check (deaf, "no factory preset changes with the mod wheel: it is not routed anywhere inside");
	check (bends, "every factory preset with a keyboard CV patched follows the bend, the others do not");

	// The panel: every output jack is on it, once, and no two jacks touch.
	bool panel = true;
	for (int j = 1; j < kNumJacks; ++j)
	{
		int seen = 0;
		for (const auto& g : Layout::kGroups)
			for (int n = 0; n < Layout::groupJackCount (g); ++n)
				seen += (g.jacks[n] == j) ? 1 : 0;
		panel = panel && seen == 1;
	}
	for (const auto& a : Layout::kGroups)
		for (const auto& b : Layout::kGroups)
			panel = panel && (&a == &b || a.r.right <= b.r.left || b.r.right <= a.r.left || a.r.bottom <= b.r.top || b.r.bottom <= a.r.top);
	check (panel, "the patch panel shows every jack exactly once, and no two groups overlap");
}

int main ()
{
	testParamTable ();
	testDefaultPatchSound ();
	testPitch ();
	testCalibration ();
	testDrift ();
	testNoInternalRouting ();
	testMultRingSync ();
	testFilterIn2 ();
	testExtIn ();
	testSemitones ();
	testPresets ();
	testRepeatable ();
	testEnvelopes ();
	testRobustness ();
	testFilterModels ();
	testEsModels ();
	testRingModels ();
	testNoiseModels ();
	testQuality ();
	testDenormals ();
	testExtInLevel ();
	testTestRigFindings ();
	testPatchCrossfade ();
	testWheels ();
	testHeaderAndAbout ();
	std::printf ("\n%s: %d failure(s)\n", gFailures ? "FAILED" : "ALL PASSED", gFailures);
	return gFailures;
}
