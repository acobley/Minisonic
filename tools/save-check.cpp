// Is what the user sees what gets saved, when no audio has run since the
// change? A host passes changes to the processor with its next audio block,
// and REAPER may save before there is one: a preset chosen in a fresh
// instance was saved as the old settings (tracker issue 12, 27 Dec 2026).
// Drives the built VST3 and AU as a host does: change, save WITHOUT a block,
// load the state into a second instance, compare every value. Also that a
// change the processor has since had, or a restored state, is not undone by
// an older one. Built and run by tools/save-check.sh.
#include "MinisonicParams.h"
#include "MinisonicPresets.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/hosting/plugprovider.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include <AudioToolbox/AudioToolbox.h>
#include <cmath>
#include <cstdio>
#include <dlfcn.h>
#include <functional>
#include <string>
#include <thread>
#include <vector>
using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace Minisonic;

static int failures = 0;
static void check (bool ok, const char* what) { std::printf ("  %s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++failures; }
using Values = std::vector<double>;   // the table, then bypass, then the preset
static constexpr ParamID idOf (int i) { return i < kParamCount ? static_cast<ParamID> (i) : i == kParamCount ? kBypass : kProgram; }

struct TestHost
{
	virtual ~TestHost () = default;
	virtual void set (ParamID id, double v) = 0;
	virtual double get (ParamID id) = 0;
	virtual void block () = 0;
	virtual void save () = 0;               // keeps the state
	virtual void load (TestHost& from) = 0;     // takes another's saved state
	Values all () { Values v; for (int i = 0; i < kParamCount + 2; ++i) v.push_back (get (idOf (i))); return v; }
};

struct Vst3Host : TestHost
{
	static VST3::Hosting::Module::Ptr module;
	IPtr<PlugProvider> provider;
	IPtr<IComponent> component;
	IPtr<IEditController> controller;
	FUnknownPtr<IAudioProcessor> processor { nullptr };
	ParameterChanges queue { 100 };
	MemoryStream state;

	Vst3Host ()
	{
		auto factory = module->getFactory ();
		for (auto& info : factory.classInfos ())
			if (info.category () == kVstAudioEffectClass)
				provider = owned (new PlugProvider (factory, info, false));
		provider->initialize ();
		component = owned (provider->getComponent ());
		controller = owned (provider->getController ());
		processor = component;
		ProcessSetup setup { kRealtime, kSample32, 512, 48000.0 };
		processor->setupProcessing (setup);
		component->activateBus (kAudio, kOutput, 0, true);
		component->setActive (true);
		processor->setProcessing (true);
	}
	~Vst3Host () override
	{
		processor->setProcessing (false);
		component->setActive (false);
		processor = nullptr;
		component = nullptr;
		controller = nullptr;
		provider = nullptr;
	}
	void set (ParamID id, double v) override
	{
		int32 q = 0, p = 0;
		controller->setParamNormalized (id, v);
		queue.addParameterData (id, q)->addPoint (0, v, p);
	}
	double get (ParamID id) override { return controller->getParamNormalized (id); }
	void block () override
	{
		float l[512], r[512];
		float* out[2] = { l, r };
		AudioBusBuffers ob; ob.numChannels = 2; ob.channelBuffers32 = out; ob.silenceFlags = 0;
		ProcessData d; d.numSamples = 512; d.symbolicSampleSize = kSample32;
		d.numOutputs = 1; d.outputs = &ob; d.inputParameterChanges = &queue;
		processor->process (d);
		queue.clearQueue ();
	}
	void save () override { state.setSize (0); state.seek (0, IBStream::kIBSeekSet, nullptr); component->getState (&state); }
	void load (TestHost& h) override
	{
		auto& s = static_cast<Vst3Host&> (h).state;
		s.seek (0, IBStream::kIBSeekSet, nullptr); component->setState (&s);
		s.seek (0, IBStream::kIBSeekSet, nullptr); controller->setComponentState (&s);
	}
};
VST3::Hosting::Module::Ptr Vst3Host::module;

struct AuHost : TestHost
{
	static AudioComponent comp;
	AudioUnit au = nullptr;
	CFPropertyListRef state = nullptr;
	AudioTimeStamp ts = {};
	AuHost () { AudioComponentInstanceNew (comp, &au); AudioUnitInitialize (au); ts.mFlags = kAudioTimeStampSampleTimeValid; }
	~AuHost () override { if (state) CFRelease (state); AudioComponentInstanceDispose (au); }
	void set (ParamID id, double v) override { AudioUnitSetParameter (au, id, kAudioUnitScope_Global, 0, static_cast<float> (v), 0); }
	double get (ParamID id) override { AudioUnitParameterValue v = -1; AudioUnitGetParameter (au, id, kAudioUnitScope_Global, 0, &v); return v; }
	void block () override
	{
		float l[512], r[512];
		struct { AudioBufferList list; AudioBuffer second; } abl;
		abl.list.mNumberBuffers = 2; abl.list.mBuffers[0] = { 1, 2048, l }; abl.second = { 1, 2048, r };
		AudioUnitRenderActionFlags flags = 0;
		AudioUnitRender (au, &flags, &ts, 0, 512, &abl.list);
		ts.mSampleTime += 512;
	}
	void save () override { if (state) CFRelease (state); UInt32 n = sizeof state; AudioUnitGetProperty (au, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &state, &n); }
	void load (TestHost& h) override { AudioUnitSetProperty (au, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &static_cast<AuHost&> (h).state, sizeof (CFPropertyListRef)); }
};
AudioComponent AuHost::comp;

template <class H> void run (const char* name, bool au)
{
	std::printf ("%s\n", name);
	const int n = au ? kParamCount : kParamCount + 1;   // an AU's bypass is the host's to save
	auto kept = [&] (TestHost& h) {
		H other;
		const Values want = h.all ();
		h.save ();
		other.load (h);
		const Values got = other.all ();
		int differ = 0;
		for (int i = 0; i < kParamCount + 2; ++i)
			differ += (i < n || i == kParamCount + 1) && std::fabs (got[i] - want[i]) > 1e-5;
		if (differ) std::printf ("        %d values differ\n", differ);
		return differ == 0;
	};
	const double ext = presetNormalizedFromIndex (10), pluck = presetNormalizedFromIndex (5);
	{ H h; h.set (kFilterFreq, .25); check (kept (h) && h.get (kFilterFreq) == .25, "a knob, before any audio"); }
	{ H h; h.set (kProgram, ext); check (kept (h), "a preset, before any audio"); }
	{ H h; h.set (kFilterFreq, .75); h.set (kProgram, ext); h.set (kQuality, 1); h.set (kFilterFreq, .25); check (kept (h) && h.get (kFilterFreq) == .25, "a knob, a preset, QUALITY and the knob again"); }
	{ H h; for (int i = 0; i < 9; ++i) h.block (); h.set (kProgram, pluck); check (kept (h), "a preset, after the audio has stopped"); for (int i = 0; i < 9; ++i) h.block (); check (kept (h), "the same, once audio has run again"); }
	if (!au) { H h; h.set (kBypass, 1); check (kept (h), "Bypass, before any audio"); }
	{
		H from, h; from.set (kProgram, ext); from.set (kFilterFreq, .5); from.save ();
		h.set (kProgram, pluck); h.set (kFilterFreq, .25);
		h.load (from);
		const Values want = from.all ();
		auto same = [&] { const Values v = h.all (); int d = 0; for (int i = 0; i < kParamCount; ++i) d += std::fabs (v[i] - want[i]) > 1e-5; return d == 0; };
		check (same () && kept (h), "a restored state is not undone by an older change");
		if (au) { for (int i = 0; i < 9; ++i) h.block (); check (kept (h), "nor by one still queued when audio starts"); }
	}
	if (au)
	{
		H h;
		std::thread ([&] { h.set (kFilterFreq, .75); h.set (kProgram, ext); h.set (kFilterFreq, .25); }).join ();
		h.save ();
		CFRunLoopRunInMode (kCFRunLoopDefaultMode, .3, false);
		H other; other.load (h);
		const Values a = h.all (), b = other.all (); int d = 0;
		for (int i = 0; i < kParamCount; ++i) d += std::fabs (a[i] - b[i]) > 1e-5;
		check (d == 0 && b[kFilterFreq] == .25, "changes made on another thread, saved at once");
	}
}

int main (int argc, char** argv)
{
	if (argc < 3) { std::printf ("save-check Minisonic.vst3 Minisonic.component\n"); return 2; }
	std::string error;
	Vst3Host::module = VST3::Hosting::Module::create (argv[1], error);
	auto* app = new HostApplication;
	PluginContextFactory::instance ().setPluginContext (app);
	void* lib = dlopen ((std::string (argv[2]) + "/Contents/MacOS/Minisonic").c_str (), RTLD_NOW);
	auto factory = lib ? (AudioComponentFactoryFunction)dlsym (lib, "MinisonicAUFactory") : nullptr;
	if (!Vst3Host::module || !factory) { std::printf ("cannot load: %s\n", error.c_str ()); return 2; }
	AudioComponentDescription d = { kAudioUnitType_MusicDevice, 'MnSx', 'AECo', 0, 0 };
	AuHost::comp = AudioComponentRegister (&d, CFSTR ("AECo: test"), 0x20000, factory);
	run<Vst3Host> ("VST3", false);
	run<AuHost> ("Audio Unit", true);
	Vst3Host::module = nullptr;
	std::printf (failures ? "FAILED\n" : "OK\n");
	return failures ? 1 : 0;
}
