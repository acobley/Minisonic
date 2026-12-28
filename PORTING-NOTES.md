# Minisonic — project notes

A patchable monophonic VST3 + AUv2 synthesiser based on the Minisonic 2
(G.D. Shaw, *Practical Electronics*, 1975), written from scratch on the
`../vst3-port-template` scaffold. Not an emulation of the circuit: the same
modules, wired the way Andy's own unit was — a right-hand patch panel with a
jack for every module input and output and **no internal routing**.

![The editor, default patch](docs/editor.png)

| Date | What |
|---|---|
| 4 Dec 2026 | 0.1.0.0: scaffold, DSP, patch panel editor, Windows CMake + Actions workflow. Built and validated on the Mac (VST3 validator 47/47, `auval` passes). Local git only, no remote yet |
| 4 Dec 2026 | **Calibrated to A = 440** (Andy): the keyboard's 0 V moved from middle C to A4, OSC FREQ defaults 440 / 220 Hz, and a CAL (A=440) button on each oscillator |
| 4 Dec 2026 | **Oscillator DRIFT** (Andy): one knob (`kOscDrift`, id 48, default 0) between the oscillators adds a slow per-oscillator wander and a warm-up settle |
| 4 Dec 2026 | **FILTER IN2** (Andy): a second filter audio input, summed with IN1 (now labelled IN1). Jack 38 (`kJackFilterIn2`) and patch parameter id 49 (`kPatchFilterIn2`), both appended; late inputs are handled by `isLateInputJack` / `kFirstLatePatchParam` |
| 4 Dec 2026 | **Patch panel moved under the controls** (Andy: too wide). Editor 1640 × 500 → 1230 × 710; jack groups in a 4 × 3 grid; cables never hang below the panel; group titles drawn over cables |
| 4 Dec 2026 | **Patch panel follows the controls** (Andy): two rows, each jack group under its own module (keyboard + mult, OSC.1/2, noise/ring/filter/ENV, ES/VCA.1/2, output). Editor now 1230 × 660. **ES.1 MANUAL** (HOLD, TRIG) moved out of the patch panel to a small box between ES/VCA.1 and ES/VCA.2 |
| 4 Dec 2026 | **EXT IN works** (Andy): an "Ext In" aux/side-chain audio input (stereo or mono, summed to mono) feeds the EXT IN jack. auval reports [2, 2] [1, 2] and passes; VST3 validator 47/47 |
| 4 Dec 2026 | **SEMI toggles** (Andy): a bat-handle toggle under each oscillator's A=440 button; up = FREQ snaps to the nearest equal-tempered semitone of A = 440 (`quantiseOscHz`), down = FREE (continuous). Params `kOsc1Quant`/`kOsc2Quant` (50, 51), default off. Readout shows the note played (e.g. `440.00 HZ  A4  (SEMI)`) |
| 6 Dec 2026 | **MULT split into MULT and SUM** (Andy): MULT is 1 in → 3 exact copies; SUM is 3 in → 1 out, unity gain. Jacks 18–21 (the old mult's) became MULT OUT1–3 and SUM OUT, so the 22 patch positions are unchanged; MULT IN and SUM IN1–3 are appended inputs 39–42 that reuse the old mult's patch parameters (44–47). Old test projects that used the mult will lose those cables |
| 6 Dec 2026 | **ES/VCA and ENV: no internal routing** (Andy): each ES/VCA has TRIG IN, AUDIO IN, AUDIO OUT, EG OUT (only EG → its own VCA stays inside); ENV has IN1 + IN2 (summed) and two +E and two −E outputs. Default patch adds ES1 EG OUT → ENV IN1, so it sounds the same. Patch panel now three rows; editor 1230 × 730. State version 2 |
| 6 Dec 2026 | **10 factory presets** (Andy): Classic Bass, Sync Lead, Slow Strings, Ring Bell, Howling Wind, Pluck, Analog Drum, Red Alert, FM Growl, Fifths Glide. `MinisonicPresets.{h,cpp}`: knobs + cables, applied from an empty patch. VST3 program list behind `kProgram` (1003) → AU factory presets (auval lists all ten). Level-matched to −6 dBFS peak at A4 (`testPresets`); `tools/au-preset-check.cpp` proves the AU's preset choice reaches sound and knobs. The preset index is appended to the state (name only; the project's own values win) |
| 7 Dec 2026 | **VCO made to match the schematic** (Andy, after comparing with Fig. 4 of the PE article in Dropbox/Eurorack/minisonic2.pdf): OUT2 is now a second copy of the saw (no square: the hardware has none), both outputs AC-coupled at 0.72 Hz; SYNC is the hardware's threshold-and-spike sync instead of a phase multiply (see the SYNC LEV row). Presets that used the square were re-trimmed to −6 dBFS: Bass −1.5, Bell −0.7, Wind +5.4, Pluck −1.8, Drum −3.0 |
| 7 Dec 2026 | **Filter MODEL switch** (Andy): a bat-handle toggle in FILTER, up = ORIGINAL (a model of the article's diode ladder: changing slope, level drop with RESPONSE, self-oscillation, input saturation), down = MODERN (the state-variable filter, unchanged). New parameter `kFilterModel` (id 54, appended, default MODERN, so projects and presets are unchanged). `testFilterModels` checks the slopes, the passband drop, self-oscillation at 4 and 12 kHz but not 500 Hz, the drive, and abuse |
| 7 Dec 2026 | **ES/VCA MODEL switches** (Andy): a toggle right of LEV on each ES/VCA (knobs moved left to make room), up = ORIGINAL (the article's straight-ramp integrator, its VCA curve, 15 ms minimum), down = MODERN (unchanged). Parameters `kEs1Model`, `kEs2Model` (ids 55, 56, appended, default MODERN). The 54 dB bleed was left out (Andy agreed). `testEsModels` |
| 7 Dec 2026 | **RING MODEL switch** (Andy, option (c) after comparing Fig. 16 with the SG3402 datasheet): a toggle under the RING knob (box extended down to OSC.2's bottom). ORIGINAL = carrier (A) soft-clipping above the article's level (knee 0.75, ceiling 1.0) × tanh (5 × B): the chip's control port saturates by ±120 mV and the article drives it at 200–500 mV, so the modulator is squared off and the output follows A's level, hardly B's. The input caps' ≈9 Hz high-pass is left out on purpose so slow tremolo patches still work. MODERN (default) unchanged |
| 7 Dec 2026 | **NOISE MODEL and COLOUR switches** (Andy, option (b) after comparing Fig. 17, plus a colour selector): two toggles under the NOISE knob, labelled beside the lever. MODEL: ORIGINAL = near-Gaussian noise (sum of four uniforms, its own stream; peaks to 2) through C35's ≈110 Hz high-pass and the 741's ≈21 kHz roll-off; the output cap's 1.6 kHz cut is left out on purpose. COLOUR (three-way: up BLUE, centre WHITE, down RED): BLUE +3 dB/oct (six pole-zero pairs, 10 Hz–20 kHz), RED −6 dB/oct (pole at 40 Hz), applied after the source and RMS-matched (above 20 Hz) to that model's WHITE. In ORIGINAL, RED keeps the 110 Hz cut, so it is flat below ≈110 Hz. MODERN + WHITE (defaults) are sample-for-sample the old noise. NOISE and RING boxes re-laid out (NOISE 120–284, RING 296–410; the RING toggle also moved to side labels) |
| 7 Dec 2026 | **QUALITY switch, LOW / HIGH** (Andy, after an aliasing survey, option (a)): a toggle in its own QUALITY box under LEVEL, LOW by default. LOW is the engine exactly as it was (0.5 % of a core). HIGH runs the whole engine at 4× the host rate (`tick ()` per internal sample; `render ()` resamples): outputs come down through polyphase IIR half-bands (HalfBand.h: 12 + 6 coefficients, ≥90 dB); EXT IN goes up through LINEAR-phase FIR half-bands (79 + 23 taps, Kaiser, 100 dB; ≈0.45 ms late) because the IIR's phase shift changed what the ring and filter drive made of it; the noise is still made at the host rate and brought up (so its level and colours match LOW). HIGH also has band-limited sync: OSC1's wrap time is used exactly when SYNC is cabled straight from OSC1 (else the reset lands on the detecting sample), the jump is polyBLEP-smoothed, a spike that does not reset is shared between two samples. All frequency limits follow the host rate. CPU ≈2.5 % of a core. QUALITY is a plug-in setting: factory presets leave it alone (`isGlobalSetting`). Measured (tools/alias-check, worst alias below 10 kHz, LOW → HIGH): saws −49…−64 → −79…−103 dBc; sync −28 → −90; filter MODERN −50 → clean; ORIGINAL drive −32…−40 → −116…−125 (−51 with a VCO saw at RESP 60: intermod at 192 kHz); ring MODERN −50 → −80; ring ORIGINAL −29 → −58. Also, in both: the ORIGINAL ladder now prewarps the PEAK, not the RC corner, so FREQ 12 kHz self-oscillates at ≈12.1 kHz instead of 11.68 |
| 13 Dec 2026 | **11th factory preset, Ext Filter** (Andy): no oscillators; EXT IN → FILTER IN → ES/VCA1 IN (HOLD on, so it passes with no key) → PAN1 → out. Filter 1.5 kHz, RESP 40 %. `testPresets` and the HIGH/denormal preset loops now play an EXT IN preset a 440 Hz −6 dBFS sine on the input; level-matched in = out (−5.9 dBFS peak) |
| 13 Dec 2026 | **12th factory preset, Test Saw** (Andy, for TestRig aliasing runs): OSC1's saw only, KBD CV1 → OSC1, OSC1 OUT1 → ES/VCA1 → PAN1, no filter, OSC2/noise/ring/drift off, ES1 1 ms / 30 ms. Concert pitch: C4 = 261.63 Hz, A4 = 440.00 Hz (LOW and HIGH). Slow Strings and Classic Bass read their second oscillator's real harmonics as spurs |
| 13 Dec 2026 | **Repeatable after reset()** (TestRig's denormal check: two identical runs differed, even on Test Saw). Cause: the keyboard CV held the last pass's final note across reset(), so OSC1 free-ran at another pitch for the second before the chord and met it at another phase. Also the noise and drift streams and the HIGH filters were not rewound. reset() now returns the keyboard to C4 (unless a key is down), reseeds every random stream and clears the oversampling filters. A fresh instance sounds exactly as before. DRIFT's warm-up clock still runs across a reset by design, so a preset with DRIFT up (Slow Strings) still differs pass to pass. `testRepeatable` plays the rig's chord twice |
| 25 Dec 2026 | **Pitch bend and mod wheel** (Andy). Pitch bend moves all three KBD CVs by the new BEND knob (`kKbdBend`, id 62, 0–12 whole semitones, default 2). CC1 is a new source jack, MOD WHEEL (49, source position 26), routed nowhere until patched. State version 3. See the section at the end |
| 26 Dec 2026 | **Version 0.2.0.0** (Andy asked for a bump). Not released. Set in three places that must agree: `PLUGIN_VERSION` in `CMakeLists.txt`, `source/version.h`, and `resource/au-info.plist` (two version strings, the integer and the hex string) |
| 27 Dec 2026 | **Two clicks found in REAPER.** BYPASS: the block holding the 5 ms fade-out was flagged silent, so REAPER dropped the fade; now only a wholly silent block is. AU: Steinberg's wrapper ignored AudioUnitReset, so a render began with ~2 ms of the last one; `source/MinisonicAU.mm` subclasses it (built in place of auwrapper.mm) and the processor clears itself in `setProcessing`. `tools/switch-check.sh` covers both |
| 27 Dec 2026 | **Version 0.2.0.1**, a local test build of the bypass and AU reset fixes. Not released. Only `PLUGIN_VERSION` and `source/version.h` change: the AU's own version has three parts, so `resource/au-info.plist` stays at 0.2.0 |
| 27 Dec 2026 | **Version 0.2.0.2**, a local test build. 0.2.0.1 hung the AU's reset on `setProcessing`, but REAPER's own VST3 bypass switches that off and on, so a held note was cut and stayed silent. `setProcessing` is the SDK's again, and the AU wrapper asks through `source/IMinisonicReset.h`. `tools/switch-check.sh` now covers it |
| 27 Dec 2026 | **Version 0.2.0.3**, a local test build. **AU preset changes the host can see** (REAPER and SimpleDaw kept old values). Steinberg's wrapper skips the program parameter when it updates the controller, sends index / count where ours is index / (count - 1), and never tells the host's listeners. All three are put right in `source/MinisonicAU.mm`; `tools/au-values-check.cpp` covers them |
| 27 Dec 2026 | **Version 0.2.0.4**, a local test build. 0.2.0.3 failed `auval`: now that Preset really moves the other parameters, it must carry the global meta flag (`GetParameterInfo` in `source/MinisonicAU.mm`). Run `auval` BEFORE handing out a build: put a copy with another subtype and bundle name in `~/Library/Audio/Plug-Ins/Components`, validate that, remove it. Tested the same day: `auval`, REAPER 7.86 (VST3 and AU) and SimpleDaw (all but S11). Release notes drafted in `installer/release-notes-0.2.0.4.md`; the checksum waits for the signed package |
| 27 Dec 2026 | **Version 0.2.0.5**, a local test build. **Settings saved before any audio has run** (tracker issue 12, REAPER on Windows; reproduced here in both formats). Parameter changes reach the processor only with a block, and `getState` is the processor's, so a save with no block since the change kept the old values. The controller now also sends each change as `kParamToldMessage`, and the AU wrapper through `source/IMinisonicTold.h`; the processor keeps them for `getState` alone, until the next block or `setState`. Also, the AU applied a change still queued from before a restore on top of it; `RestoreState` now queues the restored values after it. `tools/save-check.sh` covers both |
| 28 Dec 2026 | **Version 0.2.0.6**, a local test build. **Undo skipped patch cables in REAPER's VST3** (tracker issue 13): REAPER makes no undo step for an edit to a parameter without `kCanAutomate`, and the cables have none on purpose. `editFromPanel` now calls `setDirty (true)` after a cable's edit, which gives it a step of its own (measured in REAPER 7.86 with a diagnostic copy, then confirmed by hand on this build, where one undo also takes back a moved cable). Making the cables automatable also works, but would fill the automation lists |

## The decisions

| Decision | Chosen | Why |
|---|---|---|
| Effect or instrument | **Instrument** — `PlugType::kInstrumentSynth`, AU `aumu`, event input (16 ch, all listened to) | It is a synthesiser |
| Bus layout | **Ext In (aux, stereo or mono) / 2 out** | Said identically in `initialize`, `setBusArrangements` and the two `SupportedNumChannels` entries (2/2, 1/2) in `resource/au-info.plist`. The input is an **aux (side-chain) bus, not default-active**, mixed to mono onto the EXT IN jack; unconnected it reads 0. Added 4 Dec 2026 (Andy) |
| Name and codes | `Minisonic` / `MnSo` / `AECo` | `MnSo` checked against FTrn, MLud, FDrm, SmDr, SDub, Prj6, WVnl, VoPr, SiSy, SpyB, VcFl, MyPl — no clash |
| Editor | **Now**, with the plug-in | The patch panel *is* the instrument; nothing can be played without cables |
| Folder | `~/DXi-DEv/Minisonic` (not `-VSTi`) | The folder already existed with `docs/` in it |
| SDK | In-tree `external/` (copied from VocalProcessor's checkout, same pins: VST3 SDK v3.8.1_build_84, AudioUnitSDK-1.1.0) | Self-contained; a copy saved the 250 MB clone |

## Permanent identity — never change once a build ships

| What | Value |
|---|---|
| Processor UID | `0x553BA440, 0x716D5B76, 0xE965D528, 0xC9EE8D9C` |
| Controller UID | `0x4E19ED63, 0xF7C94151, 0x17798A5D, 0xBF8357E0` |
| AU type / subtype / manufacturer | `aumu` / `MnSo` / `AECo` |
| VST3 bundle id | `audio.minisonic.vst3` |
| AU bundle id | `audio.minisonic.audiounit` |
| Vendor | `AE Cobley`; AU name `AE Cobley: Minisonic` |

**Parameter ids and jack numbers are permanent too** — append, never insert.
Jack numbers are stored in projects (as patch-parameter positions).

## Modules and conventions

CVs are in **octaves** ("volts" at 1 V/oct). Audio is nominally ±1. Gates
are 0/1 and are read through a Schmitt trigger (high above 0.5, low below
0.25), so any signal can trigger an ES.

| Module | Controls | Jacks | Notes |
|---|---|---|---|
| Keyboard | PORT (glide, 1 ms = off … 5 s), TUNE (±12 st), SPAN (0–2×) | CV1–3 out (same CV), TRIG1–2 out (same gate) | Mono, last-note priority, **single trigger** (legato does not retrigger), CV holds on release. **0 V = A4** (note 69) |
| OSC 1, OSC 2 | FREQ (8 Hz–8 kHz, log), MOD (CV2 depth), SIG (level) | CV1 (unattenuated), CV2 (× MOD), OUT1 and OUT2 = the **same sawtooth** (the hardware's MOD and SIG outputs), AC-coupled at 0.72 Hz like its 22 µF caps; OSC2 also SYNC in | polyBLEP. Default FREQ = 440 Hz (OSC1) and 220 Hz (OSC2), so keyboard CV1 plays concert pitch |
| SYNC LEV | 0–100 % | — | The hardware's spike sync (Fig. 4/5): a reset step at SYNC (a saw's fall, drop > 0.05/sample) puts a spike of level × 4.75 ramp heights on OSC2's ramp, which resets only if ramp + spike reaches the threshold. Low = pull-in lock at whole-number ratios, clean saw; ≥ 21 % = hard sync. Spikes that don't reset show on the output (one sample, 2 µs-equivalent area - an estimate) |
| DRIFT | 0–100 % (default 0) | — | Slow per-oscillator wander (±6 c) plus warm-up settle (≤30 c, τ 30 s); see below |
| Noise | level, MODEL switch, COLOUR (3-way) | NOISE out | **MODERN** (default): uniform white (xorshift). **ORIGINAL** (Fig. 17): near-Gaussian, ≈110 Hz high-pass, ≈21 kHz roll-off. **COLOUR**: WHITE (default), BLUE +3 dB/oct, RED −6 dB/oct, after the source, level-matched. Both models run; MODEL and COLOUR crossfade |
| Ring | level, MODEL switch | A, B in, OUT | **MODERN** (default): A × B × level. **ORIGINAL** (Fig. 16, SG3402): A is the carrier, soft-clipping above 0.75 toward 1.0; B the modulator, through tanh (5 B) (the chip's control pair saturates, so a saw or sine on B comes out nearly square, ≈ +4 dB). Both run; MODEL crossfades |
| Filter | FREQ (20 Hz–20 kHz), RESP, LEV, MODEL switch | IN1, IN2 (summed), CV1, CV2 (both unattenuated 1 V/oct), OUT | **MODERN** (default): TPT state-variable low-pass (stable under audio-rate FM), damping 2 → 0.04, band state soft-limited. **ORIGINAL**: the article's unbuffered 4-stage diode ladder (Figs. 11–12) as an RC ladder solved by the trapezoidal rule with zero-delay feedback; ≈6 dB/oct near the passband, 12–15 around FREQ; RESP feeds back (k up to 1.2 × 18.39) so the passband drops and it self-oscillates from ≈2 kHz up (feedback fades below, knee 300 Hz); tanh input drive 1.2; make-up 1 + 0.5k so full RESP costs ≈6 dB, not 25. FREQ = the peak in both. Both run all the time and MODEL crossfades (10 ms) |
| ENV | +E LEV, −E LEV (0–5 V) | IN1, IN2 (summed); +E ×2, −E ×2 out | No internal routing: (IN1 + IN2) × +E LEV, and its inverse × −E LEV. The default patch feeds it ES1 EG OUT |
| ES/VCA 1, 2 | ATT, DECAY (1 ms–10 s), LEV, MODEL switch | TRIG IN, AUDIO IN, AUDIO OUT, EG OUT | The envelope drives its own VCA (the only internal link); EG OUT is the envelope 0..1. **MODERN** (default): RC charge toward 1.3 cut at 1 (ATT = time to full), DECAY = time to −60 dB, VCA gain = envelope. **ORIGINAL** (Fig. 8): straight ramps (ATT / DECAY = the whole ramp, at least 15 ms — estimated from the parts list), VCA gain = (1 − e^(−3r)) / (1 − e^(−3)) (the article's "negative exponential", curve by ear). Both run; MODEL crossfades. Red lamp shows EG OUT |
| ES.1 MANUAL | HOLD (latching), TRIG (momentary) | — | OR'd with ES1's TRIG input |
| MULT | — | IN → OUT1, OUT2, OUT3 | Exact copies of IN (a passive mult) |
| SUM | — | IN1, IN2, IN3 → OUT | Unity-gain sum, not averaged, not limited (±16 guard only, for a loop into itself). Both have no state: worked out when read, so as fast as a direct cable; a loop into themselves is a one-sample delay |
| Pan 1, 2 / Level | PAN (equal power), LEVEL (−48…+6 dB, the master level after both pans; was labelled PHONES) | PAN.1, PAN.2 in | The only way to the plug-in's output |

**Evaluation order**: each sample the modules run keyboard → noise → ES
envelopes → ENV → oscillators → ring → filter → VCAs → pans. A cable that
runs backwards in that order is a one-sample delay; that is what makes
feedback patches defined.

**Rails**: ring, filter and VCA outputs pass untouched up to ±2 and then
saturate smoothly toward ±4, so runaway feedback (filter into itself at full
resonance, ring out into ring A) stops like hardware at its rails. Measured
worst case in the tests: +9.7 dBFS out of a deliberately vicious patch.

### The default patch (sound out of the box)

```
KBD CV1 → OSC1 CV1      KBD CV2 → OSC2 CV1      KBD CV3 → FILTER CV1
OSC1 OUT1 (saw) → FILTER IN → FILTER OUT → ES1 IN → ES1 OUT → PAN.1
OSC2 OUT2 (saw, octave down) → ES2 IN → ES2 OUT → PAN.2
ES1 EG OUT → ENV IN1     ENV +E → FILTER CV2
KBD TRIG1 → ES1 TRIG      KBD TRIG2 → ES2 TRIG
```

**Measured level**: A4 held, peak **−4.7 dBFS** (L −4.7, R −6.5), RMS
−11.5 dBFS (`tests/run-tests.sh`).

### Calibration: A = 440

`kCalibrationNote` (69), `kCalibrationHz` (440), `kCalibrationTune` (0 st)
and `kCalibrationSpan` (1.00) in `MinisonicParams.h` are the one statement
of it, read by the DSP, the panel and the tests. The keyboard puts out 0 V at
A4, so with TUNE centred and SPAN at 1.00 (A to A on the keyboard = one
octave) an oscillator whose FREQ reads 440 Hz plays concert pitch.

The **A=440 button** on each oscillator (between FREQ and MOD) sets that
oscillator's FREQ to 440 Hz, TUNE to the centre and SPAN to 1.00 - three
ordinary parameter edits, so the host records and can undo them. It is not a
parameter itself (`Panel::ActionButton`). Measured after CAL from a detuned
start: A4 439.998 Hz, A3 219.998 Hz.

### Drift and warm-up

One DRIFT knob (0–100 %, **default 0**, so A = 440 stays exact unless asked
for) sits between OSC.1 and OSC.2 beside SYNC LEV. Each oscillator gets its
own random stream, so the two never move together:

- **Wander**: a new random target every 0.4–2.4 s, smoothed by two 1.2 s
  one-poles, scaled to ±6 cents at 100 %.
- **Warm-up**: a start offset of up to 30 cents (OSC1 sharp, OSC2 flat),
  decaying with a 30 s time constant: under a cent by about two minutes.

The warm-up clock starts when the plug-in is created and is **not** restarted
by `reset()`, so loading a project does not make a warm instrument cold. The
cents are added to the oscillator's FREQ in octaves, so they track pitch
exactly. Measured at 100 %: at switch-on OSC1 +26.3 c, OSC2 −20.4 c (A4 at
446.66 Hz); in minute 3 OSC1 wanders −3.67 … +4.58 c; largest step
0.00007 c/sample.

## How the patch is stored

Every **input** jack (21 of them) is one Enum
parameter (`kPatch…`, ids 28–47, 49, 52, 53) whose position is a **source position** (`kSourcePositionJacks`: 0..21 are jacks 0..21, then ES1/ES2 EG OUT, ENV +E2, −E2; append only). State version 2 (6 Dec 2026) grew the positions from 22 to 26; a version-1 stream's patch values are rescaled by `migrateNormalized` on both sides (0 =
nothing). So the patch is saved with the project, reaches the processor
through the normal parameter queue (no messages, which a host may never
deliver), and hosts that undo parameter edits undo cables. They are
`kIsList`, **not automatable**. One plug per jack is enforced by the panel
(as on the hardware: use the mult to feed two inputs); the DSP itself would
accept fan-out set from a host's generic editor.

The ES lamps are hidden read-only output parameters (`kEs1Live`,
`kEs2Live`, 1001/1002), published ≤ 30 times a second — a message from
`process()` is silently dropped by the host's proxy.

## The editor

1230 × 730 (was 1640 × 500 with the patch panel on the right; moved under the controls at Andy's request, 4 Dec 2026), paths and fills only, all lettering Andy's 70s sci-fi face
(`SciFiLettering.h`, lifted from R2Synth). Layout in `MinisonicLayout.h`
(SDK-free), views in `MinisonicPanel.{h,cpp}`.

- Knobs: drag up/right, **Shift = 10× finer** (drag and wheel), double-click = default, scroll wheel. Full travel is 220 px, except OSC FREQ at 660 px (≈18 cents/px, ≈1.8 with Shift) because it spans ten octaves (Andy, 4 Dec 2026).
- Cables: drag from an empty jack to another to patch; drag a plugged end to
  move it, drop it anywhere else to unplug. Only legal free jacks light up.
- The line at the bottom left reads out the last control touched or cable
  made. Hovering over a knob, or clicking any knob or button, shows its
  current value straight away, without moving it (Andy, 4 Dec 2026).
- **Preset window** (header, right of the wordmark; VocalProcessor's, 6 Dec
  2026): `< 01 CLASSIC BASS * >` in amber on a dark screen. Arrows step
  (wrapping), a click on the name pops up the list. It is bound to
  `kProgram`, so it makes exactly the program change the host's own menu
  does (the processor applies the preset, the controller's `showPreset`
  moves the knobs and cables). The `*` appears when any table parameter
  but TRIG differs from the named preset - so a fresh instance, which
  plays the DEFAULT patch, reads `01 CLASSIC BASS *`.
- **About box** (WornVinyl's, by way of VocalProcessor): a click on the
  MINISONIC wordmark (`LogoButton`) opens it; any click or Escape (a
  keyboard hook on the frame) closes it. What it says is `AboutInfo.h`
  (SDK-free, tested in `testHeaderAndAbout`): version, git commit (stamped
  on every build by `cmake-git-version.cmake` into
  `build/generated/MinisonicGitVersion.h`), format, host, audio settings,
  where it was loaded from, authors. The audio settings come from the
  processor's one message, `kAudioSettingsMessage`, sent from `setActive`
  (see `MinisonicIDs.h`).
- `tools/render-editor/build.sh [out-dir]` draws the real editor (same
  `buildViews()`) into PNGs offscreen on the Mac (also `editor-about.png`, the About box open,
  and `editor-preset.png`, a preset chosen then edited) — `docs/editor.png` came from
  it. Needs a Release build first.

## Deliberate omissions, and the trap each one guards

- **No `getProcessContextRequirements`**: nothing reads tempo. Opt-in since
  3.7; without it tempo is silently 120. Comment in `MinisonicProcessor.h`.
- **No processor ↔ controller messages**: everything is a parameter. See
  `MinisonicIDs.h`.
- **Tail is infinite** (`kInfiniteTail`): a patch can drone with no key, so a
  host must not stop calling `process()`. Silence flags are set only when
  bypassed.
- **`editorDestroyed` compares upcast pointers** — `dynamic_cast` returns null
  inside `~EditorView()`.
- **`setState` resets to defaults first** (both sides) so a short stream
  never inherits the previous project's cables. The momentary TRIG button is
  never restored held.
- `kBypass` is 1000; every id is range-checked before indexing (`paramDef`).
- 64-bit hosts handled through a float scratch sized in `setupProcessing`.

## Not done yet

- Hard sync has no band-limiting at the reset (polyBLEP only on the waveform's
  own edges), so high sync ratios alias.
- No velocity.

## Verification run (4 Dec 2026, on the Mac)

```sh
tests/run-tests.sh                                   # 61 checks, all pass
./setup-xcode.sh --no-open
cmake --build build --config Release --target Minisonic      # validator: 47 passed, 0 failed
cmake --build build --config Release --target Minisonic-au
auval -v aumu MnSo AECo                              # AU VALIDATION SUCCEEDED
ctest --test-dir build -C Release                    # 1/1 passed
c++ -std=c++17 tools/au-preset-check.cpp -framework AudioToolbox -framework CoreFoundation -o /tmp/au-preset-check && /tmp/au-preset-check   # 10 presets, OK
tools/render-editor/build.sh docs                    # editor.png
```

The binary is universal (`lipo -archs` → x86_64 arm64).

## Windows

The CMake is VocalProcessor's cross-platform version with the identity and
test sources changed; `.github/workflows/build.yml` builds Windows only (like
R2Synth), runs `ctest`, and uploads `Minisonic-windows-vst3` and the Inno
Setup installer `Minisonic-windows-installer` (`installer/windows/
Minisonic.iss`, R2Synth's with its own AppId - never change it now). The Mac
build is done locally, never in Actions.

- **Releases carry Windows too** (13 Dec 2026, Worn Vinyl's arrangement):
  `installer/publish-release.sh` pushes, waits for this workflow's run of the
  pushed commit, downloads both artifacts, and only then tags and creates the
  release with the .pkg, `Minisonic-<v>-windows-vst3.zip` and
  `Minisonic-<v>-windows-setup.exe`. A failed Windows build leaves no tag.
  `--add-windows` attaches them to a release already published with only the
  .pkg (0.1.0.0 was).
- **Signing**: `installer/windows/sign.ps1` with the self-signed "AE Cobley"
  certificate, from the repository secrets `WIN_CERT_PFX_BASE64` and
  `WIN_CERT_PASSWORD`. Without them the files are built unsigned.
- Use `kPi`, not `M_PI`, in anything MSVC compiles: MSVC's `<cmath>` has no
  `M_PI` without `_USE_MATH_DEFINES` (the tests failed on it, 13 Dec 2026).

- Static CRT (`SMTG_USE_STATIC_CRT`, `CMAKE_MSVC_RUNTIME_LIBRARY`) — no VC++
  redistributable needed on the test PC.
- `PORT_PLUGIN_LINK` off on Windows (the SDK's symlink needs admin).
- No `/arch:AVX*` anywhere.
- `/fp:precise` on our targets (and `-fno-finite-math-only` on the Mac) so the
  DSP's NaN guards survive the SDK's fast-math.
- `setup-vs.bat` configures an x64 Visual Studio build in `build\`.

**Not yet run**: there is no GitHub remote. The first push will be the first
Windows build; check the artifact path (`build/VST3/Release/*.vst3`) in its
log. Install by copying the whole `Minisonic.vst3` folder to
`C:\Program Files\Common Files\VST3` (Unblock the zip first).

## Denormals (7 Dec 2026)

Checked the whole path, LOW and HIGH, x86_64 (Rosetta) and arm64, with a
harness that scans every state variable through 60 s of silence after
each preset's note and after an EXT IN burst into the filters, ring and
ES (scratch: denorm.cpp).

- The processor's ScopedFlushDenormals (DenormalGuard.h, top of
  process()) sets FTZ+DAZ on x86 and FZ on arm64 and restores it. With it
  on, nothing goes denormal anywhere. This is what protects the plug-in.
- Without it (a host that calls the DSP some other way, or the tests),
  these rang down into denormals: the HIGH output half-band chains, the
  model/colour crossfade smoothers heading for 0, the MODERN SVF ic1/ic2,
  the ladder v[]/u, and float output samples below FLT_MIN. Now:
  Smoothed::step lands on its target within 1e-12; render() zeroes filter
  and resampler state below 1e-30 once a block; output samples below
  1e-30 go out as 0. No audible change (all tests unchanged), cost nil.
- No CPU penalty measured on arm64 (it has none); silence costs the same
  as sound. testDenormals covers the guard and the no-FTZ tails.

## EXT IN LEVEL and VU meter (8 Dec 2026)

Andy: a section below the keyboard with an EXT IN level (up to +6 dB) and
an old lit-needle VU meter. KEYBOARD box shortened to 120..280 (knobs
moved up); new EXT IN box 50..200 x 295..410 with the meter (kVuMeter)
and a LEV. knob.

- kExtInLevel (id 61): -48 dB (shown "Off", silence) to +6 dB, default 0 dB
  (exactly unity, so old projects are bit-identical). Applied to EXT IN at
  the host rate before anything else, smoothed 10 ms. A global setting
  like QUALITY: factory presets leave it alone.
- The meter reads EXT IN after the level. MinisonicDsp::extMeter(): full-
  wave rectifier scaled to RMS into a second-order needle (13.2 rad/s,
  damping 0.8: 99 % in 300 ms, 1.5 % overshoot, IEC 60268-17), end stops
  at 0 and 2. 0 VU = a -18 dBFS sine (peak).
- kExtInMeter = 1004 (NOT 1003: that is kProgram; a static_assert in
  MinisonicPresets.h now guards it), hidden read-only output parameter,
  0..1 = 0..2 VU units, published with the lamps at 30 Hz.
- Panel::VuMeter: deflection linear in voltage (+3 VU full scale), as a
  real movement; a 60 Hz CVSTGUITimer glides between the 30 Hz updates.

## Pitch bend and mod wheel (25 Dec 2026)

- VST3 has no controller events: the controller implements IMidiMapping
  and the host turns pitch bend and CC1 (any channel) into the parameters
  kPitchBendWheel (1005) and kModWheel (1006). The AU wrapper reads the same
  mapping. They are not in the table, not in the state, and not touched by
  a preset or reset(): they are where the player's hands are.
- process() plays every point of those two queues at its sample offset, in
  the same sorted list as the notes, so a bend is smooth at any block size.
  Both then glide over 10 ms in the DSP.
- BEND is added to the keyboard CV after SPAN, so it is in true semitones,
  and it is on all three CVs, as TUNE is: a filter patched from KBD CV3
  follows it. A bend within one MIDI step of the centre is exactly 0. BEND is a
  plug-in setting (isGlobalSetting), so presets leave it alone.
- MOD WHEEL puts out 0..1 (one octave into a CV at 1 V/oct). For more, go
  through ENV IN2 and +E LEV (up to x5); for vibrato, an oscillator at a
  low FREQ into RING A, MOD WHEEL into RING B, RING OUT into OSC1 CV2.
- A 27th source position changes what a stored patch value means
  (position / (count - 1)), hence state version 3 and migrateNormalized
  for versions 1 and 2. An older build refuses a version-3 state.
- With both wheels at rest the output is bit-identical to c71cd6a: the
  default patch and all 12 presets, LOW and HIGH (checked by hash).
- testWheels covers the DSP; tools/au-wheels-check.cpp plays real MIDI into
  the installed AU and loads a version-2 state into it.
