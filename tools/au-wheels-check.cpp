// Loads the installed AU (aumu MnSo AECo) and plays its wheels the way an AU
// host does, as MIDI: pitch bend up and down, and CC1 through a cable from
// MOD WHEEL to OSC1 CV2. Then hands it a version-2 state (26 source
// positions, no KBD BEND) and checks every cable comes back from the same
// jack. Proves IMidiMapping reaches the sound through Steinberg's wrapper.
//
//   c++ -std=c++17 -Isource tools/au-wheels-check.cpp source/MinisonicParams.cpp \
//       -framework AudioToolbox -framework CoreFoundation -o /tmp/au-wheels-check && /tmp/au-wheels-check
#include "MinisonicParams.h"

#include <AudioToolbox/AudioToolbox.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace Minisonic;

namespace {
int gFailures = 0;
void check (bool ok, const char* what)
{
	std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok) ++gFailures;
}

AudioUnit gUnit = nullptr;
double gTime = 0.0;

/** Render, and measure the left output's pitch over the second half. */
double play (double seconds)
{
	const UInt32 frames = 512;
	std::vector<float> l (frames), r (frames), all;
	for (int b = 0; b < static_cast<int> (seconds * 48000 / frames); ++b)
	{
		struct { AudioBufferList list; AudioBuffer second; } bufs;
		bufs.list.mNumberBuffers = 2;
		bufs.list.mBuffers[0] = { 1, frames * 4, l.data () };
		bufs.list.mBuffers[1] = { 1, frames * 4, r.data () };
		AudioTimeStamp ts = {};
		ts.mSampleTime = gTime;
		ts.mFlags = kAudioTimeStampSampleTimeValid;
		AudioUnitRenderActionFlags flags = 0;
		if (AudioUnitRender (gUnit, &flags, &ts, 0, frames, &bufs.list) != noErr)
			return 0.0;
		gTime += frames;
		all.insert (all.end (), l.begin (), l.end ());
	}
	double first = -1, last = -1;
	int n = 0;
	for (size_t i = all.size () / 2 + 1; i < all.size (); ++i)
		if (all[i - 1] < 0.f && all[i] >= 0.f)
		{
			const double at = i - all[i] / (all[i] - all[i - 1]);
			if (first < 0) first = at;
			last = at;
			++n;
		}
	return n > 1 ? (n - 1) * 48000.0 / (last - first) : 0.0;
}

void midi (int status, int a, int b) { MusicDeviceMIDIEvent (gUnit, status, a, b, 0); }
void set (UInt32 id, double v) { AudioUnitSetParameter (gUnit, id, kAudioUnitScope_Global, 0, static_cast<float> (v), 0); }
double get (UInt32 id)
{
	AudioUnitParameterValue v = -1.f;
	AudioUnitGetParameter (gUnit, id, kAudioUnitScope_Global, 0, &v);
	return v;
}
/** A list parameter's AU value is its position; anything else is 0..1. */
bool isIndexed (UInt32 id)
{
	AudioUnitParameterInfo info = {};
	UInt32 size = sizeof info;
	AudioUnitGetProperty (gUnit, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, id, &info, &size);
	return info.maxValue > 1.5f;
}
void setNormalized (ParamID id, double n)
{
	set (id, isIndexed (id) ? std::floor (n * paramDef (id).stepCount + 0.5) : n);
}
} // namespace

int main ()
{
	AudioComponentDescription d = { kAudioUnitType_MusicDevice, 'MnSo', 'AECo', 0, 0 };
	AudioComponent comp = AudioComponentFindNext (nullptr, &d);
	if (!comp || AudioComponentInstanceNew (comp, &gUnit) != noErr) { std::printf ("AU not found\n"); return 1; }
	AudioStreamBasicDescription f = {};
	f.mSampleRate = 48000; f.mFormatID = kAudioFormatLinearPCM;
	f.mFormatFlags = kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved;
	f.mBytesPerPacket = 4; f.mFramesPerPacket = 1; f.mBytesPerFrame = 4; f.mChannelsPerFrame = 2; f.mBitsPerChannel = 32;
	AudioUnitSetProperty (gUnit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f, sizeof f);
	if (AudioUnitInitialize (gUnit) != noErr) { std::printf ("initialize failed\n"); return 1; }

	// OSC1 straight to PAN 1, and MOD WHEEL into its CV2 at MOD 100 %: an octave.
	for (int j = 1; j < kNumJacks; ++j)
		if (isInputJack (j))
			setNormalized (static_cast<ParamID> (patchParamOfJack (j)), 0.0);
	setNormalized (kPatchOsc1Cv1, patchNormalized (kJackKbdCv1));
	setNormalized (kPatchPan1, patchNormalized (kJackOsc1Out1));
	setNormalized (kPatchOsc1Cv2, patchNormalized (kJackModWheel));
	setNormalized (kOsc1Mod, 1.0);

	midi (0x90, 69, 100);
	const double rest = play (1.0);
	midi (0xE0, 127, 127);  const double up = play (1.0);
	midi (0xE0, 0, 0);      const double down = play (1.0);
	midi (0xE5, 0, 64);     const double centre = play (1.0);   // another channel
	midi (0xB0, 1, 127);    const double wheel = play (1.0);
	midi (0xB0, 1, 0);      const double off = play (1.0);
	midi (0x80, 69, 0);
	std::printf ("      A4: rest %.2f, bend up %.2f, down %.2f, centre %.2f, CC1 127 %.2f, CC1 0 %.2f Hz\n",
	             rest, up, down, centre, wheel, off);
	check (std::fabs (rest - 440.0) < 0.2 && std::fabs (centre - 440.0) < 0.2, "AU: at rest, and with the wheel centred, A4 is 440 Hz");
	check (std::fabs (up - 493.88) < 0.3 && std::fabs (down - 392.0) < 0.3, "AU: MIDI pitch bend is +-2 semitones");
	check (std::fabs (wheel - 880.0) < 0.5 && std::fabs (off - 440.0) < 0.2, "AU: CC1 reaches the MOD WHEEL jack");

	// Every source position a version-2 stream could hold, a few cables at a time.
	bool allOk = true, found = false;
	std::vector<ParamID> patches;
	for (int i = 0; i < kParamCount; ++i)
		if (isPatchParam (static_cast<ParamID> (i)))
			patches.push_back (static_cast<ParamID> (i));
	for (int base = 0; base <= 25; base += static_cast<int> (patches.size ()))
	{
		CFPropertyListRef state = nullptr;
		UInt32 size = sizeof state;
		AudioUnitGetProperty (gUnit, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &state, &size);
		if (!state) break;
		CFMutableDictionaryRef dict = CFDictionaryCreateMutableCopy (nullptr, 0, static_cast<CFDictionaryRef> (state));
		const CFIndex n = CFDictionaryGetCount (dict);
		std::vector<const void*> keys (n), values (n);
		CFDictionaryGetKeysAndValues (dict, keys.data (), values.data ());
		for (CFIndex k = 0; k < n; ++k)
		{
			if (CFGetTypeID (values[k]) != CFDataGetTypeID ()) continue;
			CFMutableDataRef data = CFDataCreateMutableCopy (nullptr, 0, static_cast<CFDataRef> (values[k]));
			UInt8* bytes = CFDataGetMutableBytePtr (data);
			const int32_t head[2] = { 3, kNumParams };
			for (CFIndex at = 0; at + 8 + 8 * kNumParams <= CFDataGetLength (data); ++at)
			{
				if (std::memcmp (bytes + at, head, 8) != 0) continue;
				// As a version-2 build wrote it. The count stays, so that no
				// container length changes; KBD BEND's slot holds its default.
				const int32_t two = 2;
				std::memcpy (bytes + at, &two, 4);
				for (size_t p = 0; p < patches.size (); ++p)
				{
					const double v = ((base + p) % 26) / 25.0;
					std::memcpy (bytes + at + 8 + 8 * patches[p], &v, 8);
				}
				found = true;
				break;
			}
			CFDictionarySetValue (dict, keys[k], data);
			CFRelease (data);
		}
		CFPropertyListRef old = dict;
		allOk = allOk && AudioUnitSetProperty (gUnit, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &old, sizeof old) == noErr;
		play (0.1);
		for (size_t p = 0; p < patches.size (); ++p)
		{
			const double v = get (patches[p]);
			const int pos = isIndexed (patches[p]) ? static_cast<int> (v + 0.5) : static_cast<int> (v * paramDef (patches[p]).stepCount + 0.5);
			allOk = allOk && pos == static_cast<int> ((base + p) % 26);
		}
		CFRelease (dict);
		CFRelease (state);
	}
	check (found && allOk, "AU: a version-2 state loads with every cable on the jack it was saved on");
	AudioUnitUninitialize (gUnit);
	AudioComponentInstanceDispose (gUnit);
	std::printf ("%d failure(s)\n", gFailures);
	return gFailures;
}
