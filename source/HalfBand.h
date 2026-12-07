//------------------------------------------------------------------------
// HALF-BAND IIR RESAMPLERS for the HIGH QUALITY engine (Andy, 7 Dec 2026).
//
// Polyphase IIR half-band filters: two chains of first-order all-pass
// sections, one per polyphase branch. The coefficients come from the
// elliptic half-band design (Valenzuela and Constantinides, as in Laurent
// de Soras' public-domain HIIR library), worked out here at start-up. Near
// zero latency (a few samples of group delay in the audio band) and very
// cheap. Nonlinear phase at the very top, which no one hears.
//
// Upsampler2x: one sample in, two out (the signal at twice the rate, its
// image above the old Nyquist removed). Downsampler2x: two in, one out
// (everything above the new Nyquist removed first). Two of each make 4x.
//------------------------------------------------------------------------
#pragma once

#include <cmath>
#include <algorithm>
#include <vector>

namespace Minisonic {
namespace HalfBand {

/** The design: nbrCoefs all-pass coefficients for a half-band filter
    whose transition band is `transition` wide (as a fraction of the
    OVERSAMPLED rate; the pass band ends at 0.25 - transition). */
inline void design (double* coef, int nbrCoefs, double transition)
{
	constexpr double pi = 3.14159265358979323846;
	double k = std::tan ((1.0 - transition * 2.0) * pi / 4.0);
	k *= k;
	const double kksqrt = std::pow (1.0 - k * k, 0.25);
	const double e = 0.5 * (1.0 - kksqrt) / (1.0 + kksqrt);
	const double e2 = e * e;
	const double e4 = e2 * e2;
	const double q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
	const int order = nbrCoefs * 2 + 1;
	for (int index = 0; index < nbrCoefs; ++index)
	{
		const int c = index + 1;
		double num = 0.0;
		{
			int i = 0, j = 1;
			double term;
			do
			{
				term = std::pow (q, static_cast<double> (i * (i + 1))) * std::sin ((i * 2 + 1) * c * pi / order) * j;
				num += term;
				j = -j;
				++i;
			} while (std::fabs (term) > 1e-100 && i < 1000);
		}
		double den = 0.0;
		{
			int i = 1, j = -1;
			double term;
			do
			{
				term = std::pow (q, static_cast<double> (i * i)) * std::cos (i * 2 * c * pi / order) * j;
				den += term;
				j = -j;
				++i;
			} while (std::fabs (term) > 1e-100 && i < 1000);
		}
		num *= std::pow (q, 0.25);
		den += 0.5;
		const double ww = num / den;
		const double wwsq = ww * ww;
		const double x = std::sqrt ((1.0 - wwsq * k) * (1.0 - wwsq / k)) / (1.0 + wwsq);
		coef[index] = (1.0 - x) / (1.0 + x);
	}
}

/** The two all-pass chains. N (even) coefficients: the even ones make
    branch 0, the odd ones branch 1. */
template <int N>
struct Chains
{
	static_assert (N % 2 == 0, "an even number of coefficients");
	double coef[N] = {};
	double x[N] = {};
	double y[N] = {};

	void clear ()
	{
		for (int i = 0; i < N; ++i)
			x[i] = y[i] = 0.0;
	}

	/** Zero any state that has decayed below 1e-30 (once a block): after
	    the sound stops the all-pass state rings down geometrically and
	    would otherwise reach denormals where the FPU does not flush them. */
	void flushTiny ()
	{
		for (int i = 0; i < N; ++i)
		{
			if (std::fabs (x[i]) < 1e-30) x[i] = 0.0;
			if (std::fabs (y[i]) < 1e-30) y[i] = 0.0;
		}
	}

	/** Branch 0 through the even sections, branch 1 through the odd. */
	void run (double& b0, double& b1)
	{
		for (int i = 0; i < N; i += 2)
		{
			const double t0 = x[i];
			x[i] = b0;
			b0 = (b0 - y[i]) * coef[i] + t0;
			y[i] = b0;

			const double t1 = x[i + 1];
			x[i + 1] = b1;
			b1 = (b1 - y[i + 1]) * coef[i + 1] + t1;
			y[i + 1] = b1;
		}
	}
};

template <int N>
struct Upsampler2x
{
	Chains<N> ch;
	void design (double transition) { HalfBand::design (ch.coef, N, transition); }
	void clear () { ch.clear (); }
	void flushTiny () { ch.flushTiny (); }
	/** One sample in; out0 then out1 in time order. */
	void process (double in, double& out0, double& out1)
	{
		double b0 = in, b1 = in;
		ch.run (b0, b1);
		out0 = b0;
		out1 = b1;
	}
};

template <int N>
struct Downsampler2x
{
	Chains<N> ch;
	void design (double transition) { HalfBand::design (ch.coef, N, transition); }
	void clear () { ch.clear (); }
	void flushTiny () { ch.flushTiny (); }
	/** Two samples in time order; one out. */
	double process (double in0, double in1)
	{
		double b0 = in1, b1 = in0;
		ch.run (b0, b1);
		return 0.5 * (b0 + b1);
	}
};


/** A LINEAR-PHASE half-band upsampler (windowed-sinc FIR, Kaiser): for
    EXT IN, whose waveform the nonlinear modules (ring, filter drive) must
    see unchanged - the IIR's phase shift near the top alters what they
    make of it. Taps = 4k + 3; delay (taps - 1) / 2 samples at the output
    rate. */
struct FirUpsampler2x
{
	std::vector<double> h;     // the full filter, gain 2 folded in
	std::vector<double> hist;  // input history, newest first
	int pos = 0;

	void design (int taps, double attenuationDb)
	{
		constexpr double pi = 3.14159265358979323846;
		h.assign (taps, 0.0);
		const double beta = (attenuationDb > 50.0) ? 0.1102 * (attenuationDb - 8.7)
		                                           : 0.5842 * std::pow (attenuationDb - 21.0, 0.4) + 0.07886 * (attenuationDb - 21.0);
		auto bessel0 = [] (double x) {
			double sum = 1.0, term = 1.0;
			for (int k = 1; k < 50; ++k)
			{
				term *= (x / (2.0 * k)) * (x / (2.0 * k));
				sum += term;
			}
			return sum;
		};
		const int mid = (taps - 1) / 2;
		for (int n = 0; n < taps; ++n)
		{
			const int k = n - mid;
			const double sinc = (k == 0) ? 0.5 : std::sin (pi * k / 2.0) / (pi * k);
			const double r = static_cast<double> (k) / mid;
			const double w = bessel0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / bessel0 (beta);
			h[n] = 2.0 * sinc * w;
		}
		hist.assign ((taps + 1) / 2 + 1, 0.0);
		pos = 0;
	}
	void clear ()
	{
		for (double& v : hist)
			v = 0.0;
	}
	/** One sample in; out0 then out1 in time order. */
	void process (double in, double& out0, double& out1)
	{
		const int n = static_cast<int> (hist.size ());
		pos = (pos == 0) ? n - 1 : pos - 1;
		hist[pos] = in;
		double a = 0.0, b = 0.0;
		const int taps = static_cast<int> (h.size ());
		// out0: the even taps on x[m - t/2]; out1: the odd taps on x[m - (t-1)/2].
		for (int t = 0, j = pos; t < taps; t += 2, j = (j + 1 == n) ? 0 : j + 1)
		{
			a += h[t] * hist[j];
			if (t + 1 < taps)
				b += h[t + 1] * hist[j];
		}
		out0 = a;
		out1 = b;
	}
};

} // namespace HalfBand
} // namespace Minisonic
