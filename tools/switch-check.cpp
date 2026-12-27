// Drives MinisonicProcessor directly (no host) and checks three faults
// found in REAPER on 27 Dec 2026:
//   1. BYPASS while a note is held: the block that contains the fade-out must
//      not be flagged silent, or a host that trusts the flag drops the fade.
//   2. IMinisonicReset (the AU's AudioUnitReset): the next block starts
//      silent, nothing left over from the last pass.
//   3. setProcessing (off, on) - what REAPER's own VST3 bypass does - keeps
//      a held note sounding.
// Built by tools/switch-check.sh, which links the SDK libraries in build/.
#include "MinisonicProcessor.h"
#include "MinisonicParams.h"
#include "MinisonicPresets.h"
#include "public.sdk/source/vst/hosting/eventlist.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include <cmath>
#include <cstdio>
using namespace Steinberg;
using namespace Steinberg::Vst;

static int failures = 0;
static void check (bool ok, const char* what) { std::printf ("  %s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++failures; }

int main ()
{
	constexpr int kBlock = 512;
	auto* p = new Minisonic::MinisonicProcessor;
	p->initialize (nullptr);
	ProcessSetup setup { kRealtime, kSample32, kBlock, 48000.0 };
	p->setupProcessing (setup);
	p->setActive (true);
	p->setProcessing (true);

	float l[kBlock], r[kBlock], in[kBlock];
	double phase = 0.0;
	uint64 flags = 0;
	auto run = [&] (ParamID id, double v, int note, bool ext) {
		float* out[2] = { l, r };
		float* inp[2] = { in, in };
		for (float& s : in) { s = ext ? static_cast<float> (0.4 * std::sin (phase)) : 0.f; phase += 2 * M_PI * 220 / 48000; }
		AudioBusBuffers ob, ib;
		ob.numChannels = ib.numChannels = 2; ob.channelBuffers32 = out; ib.channelBuffers32 = inp;
		ob.silenceFlags = ib.silenceFlags = 0;
		ParameterChanges changes (4); EventList events (4); int32 q = 0, pt = 0;
		if (id != kNoParamId) changes.addParameterData (id, q)->addPoint (0, v, pt);
		if (note) { Event e {}; e.type = Event::kNoteOnEvent; e.noteOn.pitch = 69; e.noteOn.velocity = 0.8f; events.addEvent (e); }
		ProcessData d; d.numSamples = kBlock; d.symbolicSampleSize = kSample32;
		d.numInputs = d.numOutputs = 1; d.inputs = &ib; d.outputs = &ob;
		d.inputParameterChanges = &changes; d.inputEvents = &events;
		p->process (d);
		flags = ob.silenceFlags;
		float peak = 0.f;
		for (int i = 0; i < kBlock; ++i) peak = std::fmax (peak, std::fmax (std::fabs (l[i]), std::fabs (r[i])));
		return peak;
	};

	std::printf ("Bypass with a note held\n");
	run (kNoParamId, 0, 1, false);
	for (int i = 0; i < 40; ++i) run (kNoParamId, 0, 0, false);
	float peak = run (Minisonic::kBypass, 1.0, 0, false);
	check (peak > 0.05f && flags == 0, "the block with the fade-out has sound and is not flagged silent");
	peak = run (kNoParamId, 0, 0, false);
	check (peak == 0.f && flags == 3, "the next block is silent and says so");
	peak = run (Minisonic::kBypass, 0.0, 0, false);
	check (flags == 0, "coming back is not flagged silent");

	std::printf ("Processing off and on (the host's own bypass) with the note still held\n");
	for (int i = 0; i < 40; ++i) run (kNoParamId, 0, 0, false);
	p->setProcessing (false);
	p->setProcessing (true);
	for (int i = 0; i < 40; ++i) peak = run (kNoParamId, 0, 0, false);
	check (peak > 0.05f, "the note is still sounding");

	std::printf ("Restarting while EXT IN is sounding (Ext Filter)\n");
	run (Minisonic::kProgram, Minisonic::presetNormalizedFromIndex (10), 0, true);
	for (int i = 0; i < 40; ++i) peak = run (kNoParamId, 0, 0, true);
	check (peak > 0.1f, "the source is heard before the restart");
	FUnknownPtr<Minisonic::IMinisonicReset> reset { static_cast<IAudioProcessor*> (p) };
	check (reset != nullptr, "the processor answers for IMinisonicReset");
	if (reset) reset->resetSound ();
	peak = run (kNoParamId, 0, 0, false);
	check (peak < 1.0e-5f, "nothing left over after it");

	p->setProcessing (false);
	p->setActive (false);
	p->terminate ();
	p->release ();
	std::printf (failures ? "FAILED\n" : "OK\n");
	return failures ? 1 : 0;
}
