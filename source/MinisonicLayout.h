//------------------------------------------------------------------------
// Minisonic - where everything on the panel goes
//
// SDK-FREE: plain numbers in editor pixels, so a layout test could check
// that nothing overlaps without building VSTGUI. The arrangement follows
// docs/minisonic2-panel-patch.png - Andy's unit, with the right-hand patch
// panel that replaced the original's toggle switches.
//------------------------------------------------------------------------

#pragma once

#include "MinisonicParams.h"
#include "SciFiLettering.h"

namespace Minisonic {
namespace Layout {

// The patch panel sits UNDER the controls (Andy, 4 Dec 2026: the first
// layout, with it on the right, was 1640 wide - too wide).
constexpr int kEditorWidth  = 1230;
constexpr int kEditorHeight = 730;

struct Rect { double left, top, right, bottom; };

/** The black plate between the two wooden cheeks. */
constexpr Rect kPlate { 30, 52, 1200, 698 };
constexpr double kCheekWidth = 30;

enum class Cap { Red, Green, Yellow, Blue, Black, Grey, Silver };

/** A knob: the parameter, its centre and radius, its cap, and the
    label printed above it. */
struct Knob
{
	ParamID tag;
	double x, y, r;
	Cap cap;
	const char* label;
	double labelDx = 0;     // label offset, for the two that sit beside
	double labelDy = 0;
};

/** A module's box, with its title cut into the top edge. */
struct Box
{
	Rect r;
	const char* title;
	double titleX;          // the title's centre
};

constexpr Box kBoxes[] = {
	{ { 50, 120, 200, 280 }, "KEYBOARD", 125 },
	{ { 50, 295, 200, 410 }, "EXT IN", 125 },
	{ { 220, 120, 460, 235 }, "OSC.1", 360 },
	{ { 220, 295, 460, 410 }, "OSC.2", 360 },
	{ { 475, 120, 545, 284 }, "NOISE", 510 },
	{ { 475, 296, 545, 410 }, "RING", 510 },
	{ { 560, 140, 690, 365 }, "FILTER", 625 },
	{ { 705, 140, 775, 365 }, "ENV.", 740 },
	{ { 790, 120, 1010, 235 }, "ES/VCA.1", 900 },
	{ { 790, 295, 1010, 410 }, "ES/VCA.2", 900 },
	{ { 1025, 120, 1090, 235 }, "PAN.1", 1057 },
	{ { 1025, 295, 1090, 410 }, "PAN.2", 1057 },
	{ { 1105, 200, 1180, 310 }, "LEVEL", 1142 },
	{ { 1105, 330, 1180, 410 }, "QUALITY", 1142 },
	{ { 810, 249, 990, 283 }, "ES.1 MANUAL", 900 },
};

constexpr Knob kKnobs[] = {
	{ kKbdBend,     90, 172, 15, Cap::Grey,   "BEND" },
	{ kKbdPort,     90, 248, 15, Cap::Grey,   "PORT" },
	{ kKbdTune,     160, 172, 15, Cap::Grey,  "TUNE" },
	{ kKbdSpan,     160, 248, 18, Cap::Blue,  "SPAN" },

	{ kExtInLevel,  174, 370, 13, Cap::Grey,  "LEV." },

	{ kOsc1Freq,    270, 184, 28, Cap::Silver, "FREQ", 0, 4 },
	{ kOsc1Mod,     360, 188, 18, Cap::Red,   "MOD" },
	{ kOsc1Sig,     425, 188, 18, Cap::Red,   "SIG" },
	{ kOsc2SyncLev, 320, 265, 13, Cap::Grey,  "SYNC LEV", -62, 27 },
	{ kOscDrift,    422, 265, 13, Cap::Grey,  "DRIFT", -48, 27 },
	{ kOsc2Freq,    270, 359, 28, Cap::Silver, "FREQ", 0, 4 },
	{ kOsc2Mod,     360, 363, 18, Cap::Green, "MOD" },
	{ kOsc2Sig,     425, 363, 18, Cap::Green, "SIG" },

	{ kNoiseLevel,  510, 160, 18, Cap::Yellow, "" },
	{ kRingLevel,   510, 336, 18, Cap::Yellow, "" },

	{ kFilterFreq,  598, 202, 18, Cap::Black, "FREQ" },
	{ kFilterResp,  598, 315, 18, Cap::Black, "RESP" },
	{ kFilterLevel, 655, 258, 18, Cap::Black, "LEV" },

	{ kEnvPlus,     740, 202, 18, Cap::Black, "+E LEV" },
	{ kEnvMinus,    740, 315, 18, Cap::Yellow, "-E LEV" },

	{ kEs1Attack,   822, 188, 18, Cap::Red,   "ATT." },
	{ kEs1Decay,    882, 188, 18, Cap::Red,   "DECAY" },
	{ kEs1Level,    942, 188, 18, Cap::Red,   "LEV." },
	{ kEs2Attack,   822, 363, 18, Cap::Green, "ATT." },
	{ kEs2Decay,    882, 363, 18, Cap::Green, "DECAY" },
	{ kEs2Level,    942, 363, 18, Cap::Green, "LEV." },

	{ kPan1,        1057, 188, 18, Cap::Red,   "" },
	{ kPan2,        1057, 363, 18, Cap::Green, "" },

	{ kOutputLevel, 1142, 262, 18, Cap::Blue,  "" },
};

/** The CAL buttons, one per oscillator, between FREQ and MOD: FREQ to
    A = 440, keyboard TUNE centred, SPAN 1.00 (kCalibrationHz). */
struct CalButton { double x, y; int osc; };
constexpr CalButton kCalButtons[] = { { 318, 147, 0 }, { 318, 322, 1 } };
constexpr double kCalRadius = 6;

/** The bat-handle toggles: lever up = on (1), with a label above and
    below. The SEMI toggles, one per oscillator under the A=440 button
    (FREQ snaps to semitones), and the FILTER's MODEL switch, beside RESP
    (up = ORIGINAL, the article's diode ladder; down = MODERN), and each
    ES/VCA's MODEL switch to the right of LEV (up = ORIGINAL, Fig. 8), and
    the RING's under its knob (up = ORIGINAL, Fig. 16). NOISE has two
    under its knob: MODEL (up = ORIGINAL, Fig. 17) and a three-way COLOUR
    (up BLUE, centre WHITE, down RED). The NOISE and RING boxes run from
    OSC.1's top to OSC.2's bottom; these three are labelled beside the
    lever, as the column is only 70 wide. QUALITY has its own box under
    LEVEL (up = HIGH: 4x oversampled; down = LOW). */
struct Toggle
{
	ParamID tag;
	double x, y;
	const char* up;
	const char* down;
	const char* mid = nullptr;   // a three-way toggle's centre position
	bool side = false;           // labels beside the lever, not above and below
};
constexpr Toggle kToggles[] = {
	{ kOsc1Quant, 318, 200, "SEMI", "FREE" },
	{ kOsc2Quant, 318, 375, "SEMI", "FREE" },
	{ kFilterModel, 658, 322, "ORIGINAL", "MODERN" },
	{ kEs1Model, 984, 190, "ORIG", "MODERN" },
	{ kEs2Model, 984, 365, "ORIG", "MODERN" },
	{ kNoiseModel, 487, 212, "ORIG", "MODERN", nullptr, true },
	{ kNoiseColour, 487, 258, "BLUE", "RED", "WHITE", true },
	{ kRingModel, 487, 384, "ORIG", "MODERN", nullptr, true },
	{ kQuality, 1142, 374, "HIGH", "LOW" },
};

/** EXT IN's VU meter (Andy, 8 Dec 2026): an old lit-needle meter, under
    the KEYBOARD in its own box with the LEV. knob (Off to +6 dB) beside
    it. It reads EXT IN after LEV., what the modules get. */
constexpr Rect kVuMeter { 58, 312, 146, 396 };

/** The ES lamps, between ATT and DECAY. */
struct Lamp { double x, y; int es; };
constexpr Lamp kLamps[] = { { 852, 158, 0 }, { 852, 333, 1 } };

//------------------------------------------------------------------------
// THE PATCH PANEL
//------------------------------------------------------------------------
constexpr Rect kPatchPanel { 50, 432, 1180, 670 };

/** A group of jacks: its box, its title, and its jacks left to right. */
struct JackGroup
{
	Rect r;
	const char* title;
	int jacks[6];           // kJackNone pads the end
};

/** Three rows, each group under its own module's controls, so the panel
    reads left to right like the knobs above it (Andy, 4 and 6 Dec 2026):
    keyboard, mult, sum | OSC.1, OSC.2, mod wheel | noise + ring, filter, ENV |
    ES/VCA.1, ES/VCA.2, OUTPUT (under PAN and LEVEL). */
constexpr double kGroupHeight = 54;
constexpr double kRowPitch = 70;
constexpr double kRowTop = kPatchPanel.top + 22;

constexpr Rect groupRect (double left, double right, int row)
{
	return { left, kRowTop + row * kRowPitch, right, kRowTop + row * kRowPitch + kGroupHeight };
}

constexpr JackGroup kGroups[] = {
	{ groupRect (61, 250, 0),  "KEYBOARD", { kJackKbdCv1, kJackKbdCv2, kJackKbdCv3, kJackKbdTrig1, kJackKbdTrig2 } },
	{ groupRect (262, 460, 0),  "OSC.1",    { kJackOsc1Cv1, kJackOsc1Cv2, kJackOsc1Out1, kJackOsc1Out2 } },
	{ groupRect (262, 460, 1),  "OSC.2",    { kJackOsc2Cv1, kJackOsc2Cv2, kJackOsc2Sync, kJackOsc2Out1, kJackOsc2Out2 } },
	{ groupRect (472, 582, 0),  "NOISE / EXT", { kJackNoise, kJackExtIn } },
	{ groupRect (594, 775, 0),  "RING",     { kJackRingA, kJackRingB, kJackRingOut } },
	{ groupRect (472, 775, 2),  "ENV.",     { kJackEnvIn1, kJackEnvIn2, kJackEnvPlus, kJackEnvPlus2, kJackEnvMinus, kJackEnvMinus2 } },
	{ groupRect (472, 775, 1),  "FILTER",   { kJackFilterIn, kJackFilterIn2, kJackFilterCv1, kJackFilterCv2, kJackFilterOut } },
	{ groupRect (787, 1169, 0), "ES/VCA.1", { kJackEs1Trig, kJackEs1In, kJackEs1Out, kJackEs1EgOut } },
	{ groupRect (787, 1169, 1), "ES/VCA.2", { kJackEs2Trig, kJackEs2In, kJackEs2Out, kJackEs2EgOut } },
	{ groupRect (61, 250, 1),   "MULT",     { kJackMultIn, kJackMultOut1, kJackMultOut2, kJackMultOut3 } },
	{ groupRect (984, 1169, 2), "OUTPUT",   { kJackPan1, kJackPan2 } },
	{ groupRect (61, 250, 2),   "SUM",      { kJackSumIn1, kJackSumIn2, kJackSumIn3, kJackSumOut } },
	{ groupRect (262, 360, 2),  "MOD WHEEL", { kJackModWheel } },
};
constexpr int kNumGroups = static_cast<int> (sizeof (kGroups) / sizeof (kGroups[0]));

/** The short label printed under a jack (its group says which module). */
inline const char* jackLabel (int jack)
{
	switch (jack)
	{
		case kJackKbdCv1: case kJackOsc1Cv1: case kJackOsc2Cv1: case kJackFilterCv1: return "CV1";
		case kJackKbdCv2: case kJackOsc1Cv2: case kJackOsc2Cv2: case kJackFilterCv2: return "CV2";
		case kJackKbdCv3: return "CV3";
		case kJackKbdTrig1: return "TRIG1";
		case kJackKbdTrig2: return "TRIG2";
		case kJackOsc1Out1: case kJackOsc2Out1: return "OUT1";
		case kJackOsc1Out2: case kJackOsc2Out2: return "OUT2";
		case kJackOsc2Sync: return "SYNC";
		case kJackNoise: return "NOISE";
		case kJackExtIn: return "EXT IN";
		case kJackRingA: return "A";
		case kJackRingB: return "B";
		case kJackRingOut: case kJackFilterOut: return "OUT";
		case kJackEs1Out: case kJackEs2Out: return "AUDIO OUT";
		case kJackEs1EgOut: case kJackEs2EgOut: return "EG OUT";
		case kJackEnvPlus: case kJackEnvPlus2: return "+E";
		case kJackEnvMinus: case kJackEnvMinus2: return "-E";
		case kJackEnvIn1: return "IN1";
		case kJackEnvIn2: return "IN2";
		case kJackFilterIn: return "IN1";
		case kJackFilterIn2: return "IN2";
		case kJackEs1In: case kJackEs2In: return "AUDIO IN";
		case kJackEs1Trig: case kJackEs2Trig: return "TRIG IN";
		case kJackPan1: return "PAN.1";
		case kJackPan2: return "PAN.2";
		case kJackMultIn: return "IN";
		case kJackMultOut1: return "OUT1";
		case kJackMultOut2: return "OUT2";
		case kJackMultOut3: return "OUT3";
		case kJackSumIn1: return "IN1";
		case kJackSumIn2: return "IN2";
		case kJackSumIn3: return "IN3";
		case kJackSumOut: case kJackModWheel: return "OUT";
		default: return "";
	}
}

/** The jack pitch inside a group, and how many jacks a group holds. */
constexpr double kJackPitch = 36;
constexpr double kJackRadius = 9;

inline int groupJackCount (const JackGroup& g)
{
	int n = 0;
	while (n < 6 && g.jacks[n] != kJackNone)
		++n;
	return n;
}

/** Centre of the n-th jack of a group: spread evenly about the group's
    middle, at the group's jack row. */
inline void jackCentre (const JackGroup& g, int n, double& x, double& y)
{
	const int count = groupJackCount (g);
	const double mid = (g.r.left + g.r.right) / 2.0;
	// Wider groups spread their jacks out, so long labels (AUDIO OUT) fit.
	double pitch = (count > 0) ? (g.r.right - g.r.left - 24.0) / count : kJackPitch;
	pitch = pitch < kJackPitch ? kJackPitch : (pitch > 86.0 ? 86.0 : pitch);
	x = mid + (n - (count - 1) / 2.0) * pitch;
	y = g.r.top + 22.0;
}

/** The two ES.1 MANUAL buttons: on the control panel, in the small box
    between ES/VCA.1 and ES/VCA.2 (Andy, 4 Dec 2026), each with its label
    to its left. */
constexpr double kHoldX = 885, kTrigX = 968;
constexpr double kButtonY = 268;
constexpr double kButtonRadius = 8;
constexpr double kButtonLabelDx = -30;

//------------------------------------------------------------------------
// The header strip above the plate: the wordmark (a click opens the About
// box) and the preset window to its right (Andy, 6 Dec 2026: "a preset
// window similar to VocalProcessor, and an About box similar to WornVinyl").
//------------------------------------------------------------------------
constexpr Lettering::Style kTextWordmark { 24.0, 1.7, 1.2 };
constexpr double kWordmarkX = (kPlate.left + kPlate.right) / 2.0;   // its centre
constexpr double kWordmarkY = 27.0;

/** The wordmark's clickable area. */
inline Rect logoRect ()
{
	const double half = Lettering::width ("MINISONIC", kTextWordmark) / 2.0;
	return { kWordmarkX - half - 8, 6, kWordmarkX + half + 8, 46 };
}

/** The preset window: < 01 CLASSIC BASS * >, arrows step, the name pops
    up the whole list. Right of the wordmark, over the right-hand screws. */
constexpr Rect kPresetDisplay { 900, 12, 1196, 40 };
constexpr double kPresetArrowZone = 28;
constexpr Lettering::Style kTextPresetNumber { 6.1, Lettering::kRegular };
constexpr Lettering::Style kTextPresetName   { 8.0, Lettering::kBold };
constexpr Lettering::Style kTextPresetLabel  { 6.0, Lettering::kRegular };

//------------------------------------------------------------------------
// The About box - clicking the wordmark opens it over the whole panel; a
// click anywhere, or Escape, closes it. See AboutInfo.h for what is in it.
// WornVinyl's (by way of VocalProcessor), centred on this panel.
//------------------------------------------------------------------------
constexpr Rect   kAboutBox       { (kEditorWidth - 620) / 2, (kEditorHeight - 400) / 2,
                                   (kEditorWidth + 620) / 2, (kEditorHeight + 400) / 2 };   // 620 x 400
constexpr double kAboutLabelX    = kAboutBox.left + 32;
constexpr double kAboutValueX    = kAboutBox.left + 182;
constexpr double kAboutValueW    = kAboutBox.right - 32 - kAboutValueX;
constexpr double kAboutWordmarkY = kAboutBox.top + 32;    // the wordmark's centre, in the box's header band
constexpr double kAboutTaglineY  = kAboutBox.top + 78;
constexpr double kAboutFirstRowY = kAboutBox.top + 118;   // the first row's centre
constexpr double kAboutRowGap    = 26;                    // row to row
constexpr double kAboutLineGap   = 17;                    // a wrapped value's lines
constexpr double kAboutFooterY   = kAboutBox.bottom - 24;
constexpr int    kAboutPathLines = 3;                     // most lines a path may take
constexpr Lettering::Style kTextAboutLabel { 6.1, Lettering::kBold };
constexpr Lettering::Style kTextAboutValue { 6.7, Lettering::kRegular };
constexpr Lettering::Style kTextAboutNote  { 5.4, Lettering::kRegular };
static_assert (kAboutBox.left >= 0 && kAboutBox.right <= kEditorWidth && kAboutBox.bottom <= kEditorHeight,
               "the About box is on the panel");

constexpr const char* kAboutTagline = "PATCHABLE MONOSYNTH \xC2\xB7 AFTER G.D. SHAW, PRACTICAL ELECTRONICS 1975";
constexpr const char* kAboutFooter  = "CLICK ANYWHERE OR PRESS ESC TO CLOSE";

} // namespace Layout
} // namespace Minisonic
