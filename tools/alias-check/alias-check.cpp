// Aliasing measurement for the Minisonic DSP core.
// Each case is rendered at 48 kHz and at 16 x 48 kHz (the reference, whose
// own folding lands far above the audio band). Both are windowed
// (Blackman-Harris 4-term) with the same bin width. A bin of the 48 kHz
// render between 20 Hz and 20 kHz counts as ALIAS when it is more than
// 10 dB above the reference's same bin: a component the higher rate does
// not have. Reported: the worst such bin (dB below the strongest bin) and
// the total alias power (dB below the total in-band power).
#include "MinisonicDsp.h"
#include "MinisonicParams.h"
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <functional>
#include <vector>

using namespace Minisonic;

namespace {
bool gHQ = false;   // render the 'lo' case with QUALITY HIGH

void fft (std::vector<std::complex<double>>& a)
{
	const size_t n = a.size ();
	for (size_t i = 1, j = 0; i < n; ++i)
	{
		size_t bit = n >> 1;
		for (; j & bit; bit >>= 1)
			j ^= bit;
		j ^= bit;
		if (i < j)
			std::swap (a[i], a[j]);
	}
	for (size_t len = 2; len <= n; len <<= 1)
	{
		const double ang = -2.0 * M_PI / static_cast<double> (len);
		const std::complex<double> wl (std::cos (ang), std::sin (ang));
		for (size_t i = 0; i < n; i += len)
		{
			std::complex<double> w (1.0);
			for (size_t k = 0; k < len / 2; ++k)
			{
				const auto u = a[i + k], v = a[i + k + len / 2] * w;
				a[i + k] = u + v;
				a[i + k + len / 2] = u - v;
				w *= wl;
			}
		}
	}
}

/** Power spectrum, bins 0..n/2, of the LAST n samples of x. */
std::vector<double> spectrum (const std::vector<double>& x, size_t n)
{
	std::vector<std::complex<double>> a (n);
	const size_t off = x.size () - n;
	for (size_t i = 0; i < n; ++i)
	{
		const double t = 2.0 * M_PI * i / (n - 1);
		const double w = 0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t);
		a[i] = x[off + i] * w;
	}
	fft (a);
	std::vector<double> p (n / 2 + 1);
	for (size_t i = 0; i <= n / 2; ++i)
		p[i] = std::norm (a[i]);
	return p;
}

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

struct Case
{
	const char* name;
	std::function<void (MinisonicDsp&)> setup;
	int jack;
	double extHz = 0.0, extAmp = 0.0;   // a sine on EXT IN
	std::function<double (double)> ext;  // or any signal of time (s)
};

std::vector<double> render (const Case& c, double rate, size_t n)
{
	MinisonicDsp dsp;
	dsp.setSampleRate (rate);
	unplugAll (dsp);
	c.setup (dsp);
	if (gHQ && rate < 50000.0)
		setPlain (dsp, kQuality, 1);
	// Measured at the plug-in's output: PAN.1 hard left, LEVEL 0 dB.
	dsp.setPatch (kJackPan1, c.jack);
	setPlain (dsp, kPan1, -100.0);
	setPlain (dsp, kOutputLevel, 0.0);
	dsp.reset ();
	const size_t settle = static_cast<size_t> (0.25 * rate);
	std::vector<double> out (settle + n);
	float l = 0.f, r = 0.f;
	for (size_t i = 0; i < out.size (); ++i)
	{
		const double t = i / rate;
		const float x = static_cast<float> (c.ext ? c.ext (t) : c.extAmp * std::sin (2.0 * M_PI * c.extHz * t));
		dsp.render (&l, &r, 1, &x);
		out[i] = l;
	}
	return out;
}

int gOS = 1;

void measure (const Case& c)
{
	constexpr double rate = 48000.0;
	constexpr int over = 16;
	constexpr size_t n = 1 << 16;
	auto lo = spectrum (render (c, rate * gOS, n * gOS), n * gOS);
	for (auto& v : lo) v /= static_cast<double> (gOS) * gOS;
	const auto hi = spectrum (render (c, rate * over, n * over), n * over);
	// Same bin width; the reference's FFT is over x as long, so scale.
	const double scale = 1.0 / (static_cast<double> (over) * over);
	const double binHz = rate / n;
	double peak = 0.0, total = 0.0, alias = 0.0, worst = 0.0, worstHz = 0.0, worstLow = 0.0, worstLowHz = 0.0, top = 0.0, topHz = 0.0, topRef = 0.0, topRefHz = 0.0;
	for (size_t i = 0; i < lo.size (); ++i)
	{
		const double hz = i * binHz;
		if (hz < 20.0 || hz > 20000.0)
			continue;
		const double ref = hi[i] * scale;
		peak = std::max (peak, lo[i]);
		if (lo[i] > top) { top = lo[i]; topHz = hz; }
		if (ref > topRef) { topRef = ref; topRefHz = hz; }
		total += lo[i];
		if (lo[i] > 10.0 * ref)
		{
			alias += lo[i];
			if (lo[i] > worst)
			{
				worst = lo[i];
				worstHz = hz;
			}
			if (hz < 10000.0 && lo[i] > worstLow)
			{
				worstLow = lo[i];
				worstLowHz = hz;
			}
		}
	}
	const auto dB = [] (double r) { return r > 0.0 ? 10.0 * std::log10 (r) : -999.0; };
	std::printf ("  %-58s worst %7.1f dBc @ %5.0f   <10k %7.1f dBc @ %5.0f   total %7.1f dB", c.name, dB (worst / peak), worstHz, dB (worstLow / peak), worstLowHz, dB (alias / total));
	if (std::fabs (topHz - topRefHz) > 3.0 * binHz)
		std::printf ("   [strongest line %.0f Hz vs %.0f Hz at 16x]", topHz, topRefHz);
	std::printf ("\n");
}

} // namespace

/** A band-limited saw (harmonics below 20 kHz only), peak about 1. */
std::function<double (double)> blSaw (double hz, double amp)
{
	return [hz, amp] (double t) {
		double y = 0.0;
		for (int k = 1; k * hz < 20000.0; ++k)
			y += ((k & 1) ? 1.0 : -1.0) * std::sin (2.0 * M_PI * k * hz * t) / k;
		return amp * (2.0 / M_PI) * y;
	};
}

int main (int argc, char** argv)
{
	if (argc > 1 && std::string (argv[1]) == "hq") gHQ = true;
	else if (argc > 1) gOS = std::atoi (argv[1]);
	std::printf ("engine at 48 kHz x %d%s\n", gOS, gHQ ? ", QUALITY HIGH" : "");
	const double f1 = 443.3, f2 = 1517.7, f3 = 4011.3;
	auto osc1 = [] (double hz) {
		return [hz] (MinisonicDsp& d) { setPlain (d, kOsc1Freq, hz); setPlain (d, kOsc1Sig, 100); };
	};
	std::vector<Case> cases;

	std::printf ("VCO\n");
	for (double hz : { f1, f2, f3, 7013.9 })
	{
		static char name[8][64];
		static int k = 0;
		std::snprintf (name[k], 64, "OSC1 saw %.0f Hz", hz);
		cases.push_back ({ name[k++], osc1 (hz), kJackOsc1Out1 });
	}
	cases.push_back ({ "OSC2 hard sync (SYNC LEV 100 %) 1518 Hz to OSC1 443 Hz", [=] (MinisonicDsp& d) {
		osc1 (f1) (d);
		setPlain (d, kOsc2Freq, f2); setPlain (d, kOsc2Sig, 100); setPlain (d, kOsc2SyncLev, 100);
		d.setPatch (kJackOsc2Sync, kJackOsc1Out1);
	}, kJackOsc2Out1 });
	cases.push_back ({ "OSC2 soft sync (SYNC LEV 10 %) 1518 Hz to OSC1 443 Hz", [=] (MinisonicDsp& d) {
		osc1 (f1) (d);
		setPlain (d, kOsc2Freq, f2); setPlain (d, kOsc2Sig, 100); setPlain (d, kOsc2SyncLev, 10);
		d.setPatch (kJackOsc2Sync, kJackOsc1Out1);
	}, kJackOsc2Out1 });
	for (auto& c : cases) measure (c);
	cases.clear ();

	std::printf ("FILTER\n");
	for (int model = 0; model < 2; ++model)
	{
		const char* m = model ? "ORIGINAL" : "MODERN  ";
		auto filt = [=] (double freq, double resp) {
			return [=] (MinisonicDsp& d) {
				setPlain (d, kFilterModel, model); setPlain (d, kFilterFreq, freq);
				setPlain (d, kFilterResp, resp); setPlain (d, kFilterLevel, 100);
				d.setPatch (kJackFilterIn, kJackExtIn);
			};
		};
		static char nm[2][16][96];
		int k = 0;
		auto add = [&] (const char* what, std::function<void (MinisonicDsp&)> s, double hz, double amp) {
			std::snprintf (nm[model][k], 96, "%s %s", m, what);
			Case c { nm[model][k++], s, kJackFilterOut, hz, amp };
			measure (c);
		};
		add ("sine 3012 Hz x1.0, FREQ 8k, RESP 0", filt (8000, 0), 3011.7, 1.0);
		add ("sine 3012 Hz x2.0, FREQ 8k, RESP 0", filt (8000, 0), 3011.7, 2.0);
		add ("sine 3012 Hz x1.0, FREQ 8k, RESP 80 %", filt (8000, 80), 3011.7, 1.0);
		add ("sine 3012 Hz x1.0, FREQ 3k, RESP 100 %", filt (3000, 100), 3011.7, 1.0);
		add ("sine 1518 Hz x1.0, FREQ 12k, RESP 100 %", filt (12000, 100), 1517.7, 1.0);
		add ("self-oscillation, 1 mV kick, FREQ 4k, RESP 100 %", filt (4000, 100), 97.3, 1e-3);
		add ("self-oscillation, 1 mV kick, FREQ 12k, RESP 100 %", filt (12000, 100), 97.3, 1e-3);
		{
			Case bl { "", filt (5000, 60), kJackFilterOut };
			bl.ext = blSaw (1517.7, 1.0);
			std::snprintf (nm[model][k], 96, "%s ideal saw 1518 Hz, FREQ 5k, RESP 60 %%", m);
			bl.name = nm[model][k++];
			measure (bl);
			Case bl2 { "", filt (12000, 90), kJackFilterOut };
			bl2.ext = blSaw (1517.7, 1.0);
			std::snprintf (nm[model][k], 96, "%s ideal saw 1518 Hz, FREQ 12k, RESP 90 %%", m);
			bl2.name = nm[model][k++];
			measure (bl2);
		}
		Case saw { "", [=] (MinisonicDsp& d) { filt (5000, 60) (d); osc1 (f2) (d); d.setPatch (kJackFilterIn, kJackOsc1Out1); }, kJackFilterOut };
		std::snprintf (nm[model][k], 96, "%s OSC1 saw 1518 Hz, FREQ 5k, RESP 60 %%", m);
		saw.name = nm[model][k++];
		measure (saw);
	}

	std::printf ("RING\n");
	for (int model = 0; model < 2; ++model)
	{
		static char nm[2][4][96];
		auto ring = [=] (MinisonicDsp& d) {
			setPlain (d, kRingModel, model); setPlain (d, kRingLevel, 100);
			setPlain (d, kOsc2Freq, f1); setPlain (d, kOsc2Sig, 100);
		};
		std::snprintf (nm[model][0], 96, "%s A = OSC1 saw 1518 Hz, B = OSC2 saw 443 Hz", model ? "ORIGINAL" : "MODERN  ");
		measure ({ nm[model][0], [=] (MinisonicDsp& d) { ring (d); osc1 (f2) (d);
			d.setPatch (kJackRingA, kJackOsc1Out1); d.setPatch (kJackRingB, kJackOsc2Out1); }, kJackRingOut });
		std::snprintf (nm[model][1], 96, "%s A = sine 3012 Hz, B = OSC2 saw 443 Hz", model ? "ORIGINAL" : "MODERN  ");
		measure ({ nm[model][1], [=] (MinisonicDsp& d) { ring (d);
			d.setPatch (kJackRingA, kJackExtIn); d.setPatch (kJackRingB, kJackOsc2Out1); }, kJackRingOut, 3011.7, 0.75 });
		std::snprintf (nm[model][2], 96, "%s A = OSC2 saw 443 Hz, B = sine 3012 Hz", model ? "ORIGINAL" : "MODERN  ");
		measure ({ nm[model][2], [=] (MinisonicDsp& d) { ring (d);
			d.setPatch (kJackRingB, kJackExtIn); d.setPatch (kJackRingA, kJackOsc2Out1); }, kJackRingOut, 3011.7, 1.0 });
	}

	std::printf ("RING, isolated (A = B = an ideal saw on EXT IN)\n");
	for (int model = 0; model < 2; ++model)
	{
		static char nm[2][96];
		std::snprintf (nm[model], 96, "%s A = B = ideal saw 1518 Hz", model ? "ORIGINAL" : "MODERN  ");
		Case c { nm[model], [=] (MinisonicDsp& d) { setPlain (d, kRingModel, model); setPlain (d, kRingLevel, 100);
			d.setPatch (kJackRingA, kJackExtIn); d.setPatch (kJackRingB, kJackExtIn); }, kJackRingOut };
		c.ext = blSaw (1517.7, 1.0);
		measure (c);
	}

	// CPU: the default patch, per second of audio at 48 kHz.
	{
		MinisonicDsp dsp;
		dsp.setSampleRate (48000.0);
		dsp.reset ();
		dsp.setParam (kEs1Hold, 1.0);
		if (gHQ) setPlain (dsp, kQuality, 1);
		std::vector<float> l (512), r (512);
		const auto t0 = std::chrono::steady_clock::now ();
		for (int b = 0; b < 48000 * 20 / 512; ++b)
			dsp.render (l.data (), r.data (), 512);
		const double s = std::chrono::duration<double> (std::chrono::steady_clock::now () - t0).count ();
		std::printf ("CPU: default patch, 20 s of audio in %.3f s (%.2f %% of one core)\n", s, 100.0 * s / 20.0);
	}
	return 0;
}
