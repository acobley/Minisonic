// Does an AU host see a preset change? Chooses every factory preset both ways
// a host can - the Preset parameter, and the PresentPreset property - and
// checks that Preset names it, that both ways leave the same 69 values, that
// they survive a save and restore, that the host's listener is told, and that
// a knob set on the audio thread straight after a preset wins.
// (REAPER and SimpleDaw kept the old values, 27 Dec 2026.)
//
// The installed AU, or a built one that is not installed:
//   clang++ -std=c++17 -fblocks tools/au-values-check.cpp -framework AudioToolbox \
//       -framework CoreFoundation -o /tmp/au-values-check
//   /tmp/au-values-check [build/VST3/Release/Minisonic.component]
#include <AudioToolbox/AudioToolbox.h>
#include <cmath>
#include <cstdio>
#include <dlfcn.h>
#include <set>
#include <string>
#include <thread>
#include <vector>

static constexpr UInt32 kPreset = 1003, kMeter = 1004, kFilterFreq = 4, kEs1Hold = 26;
static AudioUnit au;
static std::set<UInt32> told;
static int failures = 0;

static void check (bool ok, const char* what) { std::printf ("  %s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++failures; }
static void spin (double s) { CFRunLoopRunInMode (kCFRunLoopDefaultMode, s, false); }
static float get (UInt32 id) { AudioUnitParameterValue v = -1; AudioUnitGetParameter (au, id, kAudioUnitScope_Global, 0, &v); return v; }
static void set (UInt32 id, float v) { AudioUnitSetParameter (au, id, kAudioUnitScope_Global, 0, v, 0); }
static void render (int blocks)
{
	constexpr UInt32 n = 512;
	static float l[n], r[n];
	static AudioTimeStamp ts = {};
	ts.mFlags = kAudioTimeStampSampleTimeValid;
	while (blocks--)
	{
		struct { AudioBufferList list; AudioBuffer second; } abl;
		abl.list.mNumberBuffers = 2;
		abl.list.mBuffers[0] = { 1, n * 4, l };
		abl.second = { 1, n * 4, r };
		AudioUnitRenderActionFlags flags = 0;
		AudioUnitRender (au, &flags, &ts, 0, n, &abl.list);
		ts.mSampleTime += n;
	}
}

int main (int argc, char** argv)
{
	AudioComponentDescription d = { kAudioUnitType_MusicDevice, 'MnSo', 'AECo', 0, 0 };
	if (argc > 1)
	{
		void* lib = dlopen ((std::string (argv[1]) + "/Contents/MacOS/Minisonic").c_str (), RTLD_NOW);
		auto factory = lib ? (AudioComponentFactoryFunction)dlsym (lib, "MinisonicAUFactory") : nullptr;
		if (!factory) { std::printf ("cannot load %s\n", argv[1]); return 1; }
		d.componentSubType = 'MnSx';
		AudioComponentRegister (&d, CFSTR ("AECo: test"), 0x20000, factory);
	}
	AudioComponent comp = AudioComponentFindNext (nullptr, &d);
	if (!comp || AudioComponentInstanceNew (comp, &au) != noErr || AudioUnitInitialize (au) != noErr) { std::printf ("no AU\n"); return 1; }

	UInt32 size = 0;
	AudioUnitGetPropertyInfo (au, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, &size, nullptr);
	std::vector<UInt32> ids (size / sizeof (UInt32));
	AudioUnitGetProperty (au, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, ids.data (), &size);

	AUEventListenerRef listener;
	AUEventListenerCreateWithDispatchQueue (&listener, .01f, .01f, dispatch_get_main_queue (),
	    ^(void*, const AudioUnitEvent* e, UInt64, AudioUnitParameterValue) { told.insert (e->mArgument.mParameter.mParameterID); });
	for (UInt32 id : ids)
	{
		AudioUnitEvent e = {};
		e.mEventType = kAudioUnitEvent_ParameterValueChange;
		e.mArgument.mParameter = { au, id, kAudioUnitScope_Global, 0 };
		AUEventListenerAddEventType (listener, nullptr, &e);
	}

	auto byProperty = [] (int n) { AUPreset p = { n, CFSTR ("") }; AudioUnitSetProperty (au, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &p, sizeof p); };
	auto byParameter = [] (int n) { set (kPreset, n / 11.f); };
	auto current = [] { AUPreset p = {}; UInt32 s = sizeof p; AudioUnitGetProperty (au, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &p, &s); return (int)p.presetNumber; };
	auto all = [&] { std::vector<float> v; for (UInt32 id : ids) if (id != kMeter) v.push_back (get (id)); return v; };
	auto differ = [] (const std::vector<float>& a, const std::vector<float>& b) { int n = 0; for (size_t i = 0; i < a.size (); ++i) n += std::fabs (a[i] - b[i]) > 1e-5f; return n; };
	auto named = [&] (int n) { return std::lround (get (kPreset) * 11) == n && current () == n; };

	AudioUnitParameterInfo info = {};
	size = sizeof info;
	AudioUnitGetProperty (au, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, kPreset, &info, &size);
	check ((info.flags & kAudioUnitParameterFlag_IsGlobalMeta) != 0, "Preset is flagged as moving other parameters (auval insists)");

	spin (.3);
	bool names = true, same = true, saved = true, heard = true;
	for (int n = 0; n < 12; ++n)
	{
		byParameter ((n + 5) % 12); render (4); spin (.05);
		told.clear ();
		byParameter (n); render (4); spin (.05);
		heard &= told.size () == ids.size ();
		names &= named (n);
		const auto a = all ();
		byProperty ((n + 5) % 12); render (4); spin (.05);
		told.clear ();
		byProperty (n); render (4); spin (.05);
		heard &= told.size () == ids.size ();
		names &= named (n);
		const auto b = all ();
		CFPropertyListRef state = nullptr;
		UInt32 s = sizeof state;
		AudioUnitGetProperty (au, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &state, &s);
		AudioUnitSetProperty (au, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &state, sizeof state);
		if (state) CFRelease (state);
		spin (.05);
		same &= differ (a, b) == 0;
		saved &= differ (b, all ()) == 0;
	}
	check (names, "the Preset value and the current preset name the one chosen");
	check (same, "the parameter and the property leave the same values");
	check (saved, "saving and restoring leaves them as they were");
	check (heard, "the host is told that every value may have moved");

	std::thread ([&] { byParameter (10); set (kEs1Hold, 0.f); set (kFilterFreq, .25f); render (4); }).join ();
	spin (.3);
	check (named (10) && get (kEs1Hold) == 0.f && get (kFilterFreq) == .25f, "knobs set on the audio thread after a preset win");

	AUListenerDispose (listener);
	AudioComponentInstanceDispose (au);
	std::printf (failures ? "FAILED\n" : "OK\n");
	return failures ? 1 : 0;
}
