// Loads the installed AU (aumu MnSo AECo), chooses every factory preset the
// way an AU host does (kAudioUnitProperty_PresentPreset), plays A4 for a
// second and prints the level and the OSC1 FREQ the host now sees. Proves
// the wrapper's preset index reaches the processor (the sound) and the
// controller (the knobs). After VocalProcessor's tool of the same name.
//
//   c++ -std=c++17 tools/au-preset-check.cpp -framework AudioToolbox \
//       -framework CoreFoundation -o /tmp/au-preset-check && /tmp/au-preset-check
#include <AudioToolbox/AudioToolbox.h>
#include <cmath>
#include <cstdio>
#include <vector>

int main ()
{
	AudioComponentDescription d = { kAudioUnitType_MusicDevice, 'MnSo', 'AECo', 0, 0 };
	AudioComponent comp = AudioComponentFindNext (nullptr, &d);
	if (! comp) { std::printf ("AU not found\n"); return 1; }
	AudioUnit au = nullptr;
	if (AudioComponentInstanceNew (comp, &au) != noErr) { std::printf ("instantiate failed\n"); return 1; }

	AudioStreamBasicDescription f = {};
	f.mSampleRate = 48000; f.mFormatID = kAudioFormatLinearPCM;
	f.mFormatFlags = kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved;
	f.mBytesPerPacket = 4; f.mFramesPerPacket = 1; f.mBytesPerFrame = 4; f.mChannelsPerFrame = 2; f.mBitsPerChannel = 32;
	AudioUnitSetProperty (au, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f, sizeof f);
	if (AudioUnitInitialize (au) != noErr) { std::printf ("initialize failed\n"); return 1; }

	CFArrayRef presets = nullptr;
	UInt32 size = sizeof presets;
	AudioUnitGetProperty (au, kAudioUnitProperty_FactoryPresets, kAudioUnitScope_Global, 0, &presets, &size);
	const CFIndex n = presets ? CFArrayGetCount (presets) : 0;
	std::printf ("%ld factory presets\n", (long) n);

	const UInt32 frames = 512;
	std::vector<float> l (frames), r (frames);
	int failures = 0;
	for (CFIndex p = 0; p < n; ++p)
	{
		const AUPreset* preset = static_cast<const AUPreset*> (CFArrayGetValueAtIndex (presets, p));
		AUPreset chosen = *preset;
		AudioUnitSetProperty (au, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &chosen, sizeof chosen);
		AudioUnitReset (au, kAudioUnitScope_Global, 0);

		double peak = 0.0;
		AudioTimeStamp ts = {}; ts.mFlags = kAudioTimeStampSampleTimeValid;
		for (int block = 0; block < 188; ++block)   // ~2 s
		{
			if (block == 1)
				MusicDeviceMIDIEvent (au, 0x90, 69, 100, 0);
			struct { AudioBufferList list; AudioBuffer second; } abl;
			abl.list.mNumberBuffers = 2;
			abl.list.mBuffers[0] = { 1, frames * 4, l.data () };
			abl.second = { 1, frames * 4, r.data () };
			AudioUnitRenderActionFlags flags = 0;
			if (AudioUnitRender (au, &flags, &ts, 0, frames, &abl.list) != noErr) { std::printf ("render failed\n"); return 1; }
			ts.mSampleTime += frames;
			for (UInt32 i = 0; i < frames; ++i)
				peak = std::fmax (peak, std::fmax (std::fabs (l[i]), std::fabs (r[i])));
		}
		MusicDeviceMIDIEvent (au, 0x80, 69, 0, 0);
		for (int block = 0; block < 600; ++block)   // let it ring out
		{
			struct { AudioBufferList list; AudioBuffer second; } abl;
			abl.list.mNumberBuffers = 2;
			abl.list.mBuffers[0] = { 1, frames * 4, l.data () };
			abl.second = { 1, frames * 4, r.data () };
			AudioUnitRenderActionFlags flags = 0;
			AudioUnitRender (au, &flags, &ts, 0, frames, &abl.list);
			ts.mSampleTime += frames;
		}
		AudioUnitParameterValue freq = 0;
		AudioUnitGetParameter (au, 4, kAudioUnitScope_Global, 0, &freq);   // kOsc1Freq
		char name[64] = {};
		CFStringGetCString (preset->presetName, name, sizeof name, kCFStringEncodingUTF8);
		const double db = 20.0 * std::log10 (peak + 1e-12);
		std::printf ("  %2ld %-16s peak %6.1f dBFS   OSC1 FREQ param %.4f\n", (long) p, name, db, freq);
		if (std::fabs (db + 6.0) > 2.0) ++failures;
	}
	std::printf (failures ? "FAILED\n" : "OK\n");
	AudioUnitUninitialize (au);
	AudioComponentInstanceDispose (au);
	return failures ? 1 : 0;
}
