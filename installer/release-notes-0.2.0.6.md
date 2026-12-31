# Minisonic 0.2.0.6

A patchable monophonic synthesiser for macOS, as a **VST3** and an
**Audio Unit**, and for Windows, as a **VST3**. Free software under the GNU GPL, version 3 or later.

## What's new since 0.2.0.5

- **Undo takes back a patch cable in REAPER (VST3).** REAPER made no undo
  step for a cable, so undoing one took back whatever came before it, such
  as adding Minisonic to the track. One undo now takes back a cable you
  added, moved or unplugged.

Sounds, presets and saved projects are unchanged, and projects go back and
forth between the two.

## What came in 0.2.0.5

- **Changes are saved even if nothing has played yet.** A knob, cable or
  preset changed since audio last ran could be saved with its old setting:
  choose a preset in a new project, save without pressing play, and it came
  back as Classic Bass. In 0.2.0.4 and earlier, pressing play for a moment
  before saving avoids it. Both the VST3 and the Audio Unit had this.
- **Loading a state in the Audio Unit is not undone by an earlier change**
  that was still waiting for the audio to start.

Projects go back and forth between this version and 0.2.0.4.

## What came in 0.2.0.4

Fixes only. Sounds, presets and saved projects are unchanged, and projects
go back and forth between the two.

- **Bypass no longer clicks in REAPER (VST3).** Minisonic faded out, but
  marked the fade as silence, so REAPER skipped it.
- **Presets show properly in the Audio Unit.** Choosing one from the host
  could leave the host showing the old knob and cable values (REAPER), or
  another preset's name (SimpleDaw).
- **No click at the start of a render (Audio Unit).** If sound was still
  playing when the last render stopped, the next one began with about 2 ms
  of it.

## What came in 0.2.0.0

- **Pitch bend.** The wheel moves all three keyboard CVs, so anything
  patched from the keyboard follows it. A new **BEND** knob in KEYBOARD sets
  the range, 0 to 12 semitones, starting at 2. It is a setting of the
  plug-in, so choosing a preset leaves it alone.
- **Mod wheel.** MIDI CC1 comes out of a new **MOD WHEEL** jack on the patch
  panel. It does nothing until you patch it: see *Using the mod wheel* below.
- **No more clicks from switches.** Bypass, choosing a preset and QUALITY now
  fade out and back in, 5 ms each way. Moving a patch cable slides to the new
  source, about 8 ms in all, instead of jumping.

With both wheels at rest, the default patch and all twelve presets sound
exactly as they did.

### Before you update

* **Projects saved with 0.2.0.0 or later need 0.2.0.0 or later.** 0.1.0.0
  cannot read the new settings, so do not go back once you have saved.
  Projects saved with 0.1.0.0 open with their cables as they were.
* **Old projects may start bending.** 0.1.0.0 ignored pitch bend. If a MIDI
  track already has some in it, Minisonic will now play it, by 2 semitones. Turn
  BEND to 0 for the old behaviour.
* **Check any automation of patch cables.** The new jack changes how a host's
  automation numbers the sources, so a lane recorded with 0.1.0.0 may pick
  the next source along. Cables that are saved but not automated are fine.

## What it is

Minisonic is based on the **Minisonic 2**, designed by G.D. Shaw and
published in *Practical Electronics* in 1975. It follows my own build of it,
which replaced the switches with a patch panel: **a jack for every module
input and output, and nothing normalled**. Nothing is connected inside: the
cables are the instrument. A default patch plays as soon as you load it.

- **Keyboard**: glide (PORT), pitch bend (BEND), TUNE (±12 semitones) and
  SPAN; three CV and two trigger outputs. Calibrated to A = 440.
- **MOD WHEEL**: the modulation wheel as a source jack.
- **Two oscillators**, sawtooth, 8 Hz to 8 kHz, with two CV inputs each,
  oscillator 2 with the hardware's spike **SYNC** (SYNC LEV: low settings
  pull into lock, higher ones give hard sync). An **A=440** button and a
  **SEMI** toggle (snap to the nearest semitone) on each, and a **DRIFT**
  knob for a slow wander and a warm-up settle (off by default).
- **Noise**, with a **COLOUR** switch: white, blue or red.
- **Ring modulator**.
- **Filter**, low-pass, two audio inputs and two CV inputs.
- **ENV**, with +E and −E outputs.
- **Two envelope shaper/VCAs** (ES/VCA 1 and 2), attack and decay, each with
  trigger, audio and envelope jacks; ES.1 has manual **HOLD** and **TRIG**.
- **MULT** (one in, three out) and **SUM** (three in, one out).
- **Two panners** and a master **LEVEL**.
- **EXT IN**: an audio input from your host's side-chain, with its own level
  and a lit-needle **VU meter**, so you can put any track through the filter,
  ring modulator and VCAs.

### ORIGINAL or MODERN

Five modules have a **MODEL** toggle. **ORIGINAL** is a model of the
article's circuit; **MODERN** is a clean version. Every one starts on
**MODERN**, and switching cross-fades, so it can be done while a note plays.

- **Filter**: ORIGINAL is the article's diode ladder, with its changing
  slope, the level drop as RESPONSE goes up, self-oscillation and input
  saturation. MODERN is a state-variable low-pass.
- **ES/VCA 1** and **ES/VCA 2**: ORIGINAL has the article's straight-ramp
  envelope and its VCA curve. MODERN is an exponential envelope.
- **Ring**: ORIGINAL squares off the modulator and soft-clips the carrier, as
  the SG3402 chip does. MODERN is an ideal A × B.
- **Noise**: ORIGINAL is the article's noise source with its filtering;
  MODERN is plain white noise.

### QUALITY

A **QUALITY** switch: **LOW** (the default) runs at your host's sample rate;
**HIGH** runs the whole instrument at four times the rate, with band-limited
sync, which removes most of the aliasing at about five times the CPU. It is
a setting of the plug-in, so choosing a preset leaves it alone; so does the
EXT IN level.

### Factory presets

Twelve, in your host's preset menu and in the preset window beside the
MINISONIC name:

Classic Bass, Sync Lead, Slow Strings, Ring Bell, Howling Wind, Pluck,
Analog Drum, Red Alert, FM Growl, Fifths Glide, Ext Filter, Test Saw.

Ext Filter puts EXT IN through the filter, with no oscillators; Test Saw is a
single bare sawtooth, for checking tuning and aliasing.

## Installing on a Mac

Download `Minisonic-0.2.0.6.pkg` and open it. The installer offers each
format separately:

    /Library/Audio/Plug-Ins/VST3/Minisonic.vst3
    /Library/Audio/Plug-Ins/Components/Minisonic.component

The factory presets are built into the plug-in, so there is no presets
folder to install.

Quit your DAW first - a running host holds the old copy open. Signed with a
Developer ID and notarised by Apple, so it installs without any
Privacy & Security detour.

Requires macOS 12 or later; runs natively on Apple silicon and Intel Macs.

## Installing on Windows

Download `Minisonic-0.2.0.6-windows-setup.exe` and run it. It installs the
plug-in into

    C:\Program Files\Common Files\VST3\Minisonic.vst3

over any earlier copy, and adds an uninstaller (Settings > Apps). Quit your
DAW first, then rescan plug-ins. The installer is not signed by a certificate
Windows knows, so SmartScreen may say "Windows protected your PC": choose
**More info**, then **Run anyway**.

Or, without the installer: download `Minisonic-0.2.0.6-windows-vst3.zip`,
unzip it, and copy the whole `Minisonic.vst3` **folder** (not just the file
inside it) to `C:\Program Files\Common Files\VST3`. If Windows blocked the
download, right-click the zip > Properties > **Unblock** before unzipping.

Requires **64-bit Windows 10 or 11**. No Visual C++ runtime needed.

## Using the patch panel

Drag from a jack to another to patch. Drag a plugged end to move it; drop it
anywhere else to unplug. Only the jacks a cable can legally go to light up.
One cable per input: to feed two inputs, use the MULT. Cables are saved with
your project, and a host that undoes parameter changes undoes cables too.

## Using the mod wheel

MOD WHEEL's jack puts out 0 to 1, which is up to one octave into an
oscillator's CV input. Two things to try:

- **More range**: patch it to ENV IN2, and take +E instead. +E LEV multiplies
  it by up to 5. ENV adds IN1 and IN2, so unplug IN1 if you want the wheel
  alone.
- **Vibrato**: set oscillator 2 to its lowest FREQ, with nothing in its CV
  inputs, and patch it to RING A, MOD WHEEL to RING B, and RING OUT to a
  spare CV input on oscillator 1. The wheel then brings the vibrato in; full
  up is a wide one.

## Using EXT IN in REAPER

EXT IN reads Minisonic's side-chain input, a stereo bus called **Ext In**
(a mono feed works too). To put a track through it in REAPER:

1. Put Minisonic on a track. In that track's **Route** window, set
   **Track channels** to 4.
2. On the track whose audio you want to process, open **Route** and add a
   send to the Minisonic track, with its destination set to **3/4**, not 1/2.
3. In Minisonic's FX window, open the pin connector (the button showing the
   plug-in's in and out counts). REAPER starts with Ext In left and right on
   track channels 1 and 2: move them to 3 and 4, or you will hear nothing.
   (Sending to 1/2 instead works too, but with the Audio Unit the unprocessed
   source is then heard as well.)
4. Load the **Ext Filter** preset. It patches EXT IN through the filter into
   ES/VCA 1 with **HOLD** on, so no MIDI note is needed. Play the source
   track and the VU meter beside EXT IN's **LEV.** knob should move.

If you hear nothing, check that LEV. is not at Off (it starts at 0 dB). If
you hear the source unfiltered as well, turn off the **Master send** in the
source track's Route window.

## Things that will look like bugs and are not

* **It is monophonic.** Last note wins, and playing legato does not
  retrigger the envelopes - single trigger, like the hardware.
* **Velocity is ignored.**
* **A new instance shows `01 CLASSIC BASS *`** in the preset window. It is
  playing the default patch, not Classic Bass; the `*` means the sound
  differs from the preset named.
* **EXT IN is silent until your host sends it something.** It is a
  side-chain input, so route a track to Minisonic's side-chain in your host
  (for REAPER, see *Using EXT IN in REAPER* above). Ext Filter, and the VU
  meter, need it too.
* **The mod wheel does nothing.** It is not patched to anything until you
  patch it.
* **It never stops calling for audio.** A patch can drone with no key held,
  so the plug-in reports an infinite tail and your host keeps it running.
* **With DRIFT up, two renders differ.** The warm-up and the wander are
  meant to be different each time, so a preset with DRIFT up (Slow Strings)
  does not repeat exactly, even after a reset. With DRIFT at 0 every pass is
  identical.
* **The Audio Unit reports its version as 0.2.0.** Audio Units have three
  version numbers, not four.
* **REAPER's own bypass can click.** It cuts the plug-in off at once, in both
  formats. In the VST3, Minisonic's own **Bypass** parameter fades instead.
* **Patches feeding back on themselves can get loud.** Ring, filter and VCA
  outputs saturate smoothly, like hardware at its rails, rather than being
  limited; turn LEVEL down while you experiment.

## Known gaps

* **REAPER may not list the Audio Unit's presets.** Choose them in
  Minisonic's window, or use the VST3, whose list has all twelve.
* **At QUALITY LOW, hard sync at high ratios aliases.** Use HIGH for those.

## Uninstalling

On Windows, from Settings > Apps (or delete the `Minisonic.vst3` folder if you
copied it in by hand). On the Mac a `.pkg` never will, so:

```sh
sudo rm -rf /Library/Audio/Plug-Ins/VST3/Minisonic.vst3
sudo rm -rf /Library/Audio/Plug-Ins/Components/Minisonic.component
```

## Checksum

The Mac package (the Windows files' checksums follow, from the build that
made them):

```
SHA-256: b91a3040b6d61f3c0dbc6cf7f9956fdc78e3230d3aad0026268d683de0a8f610
```

---

Copyright 2026 A. E. Cobley. GNU GPL v3 or later; see `LICENSE` and `NOTICE.md`.
Under section 7 of the GPL, a modified version may not be distributed under
the name "Minisonic"; see `NOTICE.md`.
VST is a registered trademark of Steinberg Media Technologies GmbH.
