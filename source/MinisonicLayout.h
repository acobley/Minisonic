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

namespace Minisonic {
namespace Layout {

// The patch panel sits UNDER the controls (Andy, 4 Dec 2026: the first
// layout, with it on the right, was 1640 wide - too wide).
constexpr int kEditorWidth  = 1230;
constexpr int kEditorHeight = 710;

struct Rect { double left, top, right, bottom; };

/** The black plate between the two wooden cheeks. */
constexpr Rect kPlate { 30, 52, 1200, 678 };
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
	{ { 50, 140, 200, 360 }, "KEYBOARD", 125 },
	{ { 220, 120, 460, 235 }, "OSC.1", 360 },
	{ { 220, 295, 460, 410 }, "OSC.2", 360 },
	{ { 475, 140, 545, 245 }, "NOISE", 510 },
	{ { 475, 260, 545, 365 }, "RING", 510 },
	{ { 560, 140, 690, 365 }, "FILTER", 625 },
	{ { 705, 140, 775, 365 }, "ENV.", 740 },
	{ { 790, 120, 1010, 235 }, "ES/VCA.1", 900 },
	{ { 790, 295, 1010, 410 }, "ES/VCA.2", 900 },
	{ { 1025, 120, 1090, 235 }, "PAN.1", 1057 },
	{ { 1025, 295, 1090, 410 }, "PAN.2", 1057 },
	{ { 1105, 200, 1180, 310 }, "PHONES", 1142 },
};

constexpr Knob kKnobs[] = {
	{ kKbdPort,     90, 262, 15, Cap::Grey,   "PORT" },
	{ kKbdTune,     160, 200, 15, Cap::Grey,  "TUNE" },
	{ kKbdSpan,     160, 312, 18, Cap::Blue,  "SPAN" },

	{ kOsc1Freq,    270, 184, 28, Cap::Silver, "FREQ", 0, 4 },
	{ kOsc1Mod,     360, 188, 18, Cap::Red,   "MOD" },
	{ kOsc1Sig,     425, 188, 18, Cap::Red,   "SIG" },
	{ kOsc2SyncLev, 320, 265, 13, Cap::Grey,  "SYNC LEV", -62, 27 },
	{ kOscDrift,    422, 265, 13, Cap::Grey,  "DRIFT", -48, 27 },
	{ kOsc2Freq,    270, 359, 28, Cap::Silver, "FREQ", 0, 4 },
	{ kOsc2Mod,     360, 363, 18, Cap::Green, "MOD" },
	{ kOsc2Sig,     425, 363, 18, Cap::Green, "SIG" },

	{ kNoiseLevel,  510, 202, 18, Cap::Yellow, "" },
	{ kRingLevel,   510, 322, 18, Cap::Yellow, "" },

	{ kFilterFreq,  598, 202, 18, Cap::Black, "FREQ" },
	{ kFilterResp,  598, 315, 18, Cap::Black, "RESP" },
	{ kFilterLevel, 655, 258, 18, Cap::Black, "LEV" },

	{ kEnvPlus,     740, 202, 18, Cap::Black, "+E LEV" },
	{ kEnvMinus,    740, 315, 18, Cap::Yellow, "-E LEV" },

	{ kEs1Attack,   830, 188, 18, Cap::Red,   "ATT." },
	{ kEs1Decay,    902, 188, 18, Cap::Red,   "DECAY" },
	{ kEs1Level,    970, 188, 18, Cap::Red,   "LEV." },
	{ kEs2Attack,   830, 363, 18, Cap::Green, "ATT." },
	{ kEs2Decay,    902, 363, 18, Cap::Green, "DECAY" },
	{ kEs2Level,    970, 363, 18, Cap::Green, "LEV." },

	{ kPan1,        1057, 188, 18, Cap::Red,   "" },
	{ kPan2,        1057, 363, 18, Cap::Green, "" },

	{ kOutputLevel, 1142, 262, 18, Cap::Blue,  "" },
};

/** The CAL buttons, one per oscillator, between FREQ and MOD: FREQ to
    A = 440, keyboard TUNE centred, SPAN 1.00 (kCalibrationHz). */
struct CalButton { double x, y; int osc; };
constexpr CalButton kCalButtons[] = { { 318, 147, 0 }, { 318, 322, 1 } };
constexpr double kCalRadius = 6;

/** The ES lamps, between ATT and DECAY. */
struct Lamp { double x, y; int es; };
constexpr Lamp kLamps[] = { { 866, 158, 0 }, { 866, 333, 1 } };

//------------------------------------------------------------------------
// THE PATCH PANEL
//------------------------------------------------------------------------
constexpr Rect kPatchPanel { 50, 432, 1180, 650 };

/** A group of jacks: its box, its title, and its jacks left to right. */
struct JackGroup
{
	Rect r;
	const char* title;
	int jacks[5];           // kJackNone pads the end
};

/** Four columns by three rows, filled left to right, top to bottom in
    kGroups order. */
constexpr int    kGroupCols = 4;
constexpr double kGroupHeight = 54;
constexpr double kRowPitch = 65;
constexpr double kRowTop = kPatchPanel.top + 22;
constexpr double kColGap = 12;
constexpr double kColLeft0 = kPatchPanel.left + 11;
constexpr double kColWidth = (kPatchPanel.right - kPatchPanel.left - 22 - (kGroupCols - 1) * kColGap) / kGroupCols;

constexpr Rect groupRect (int col, int row)
{
	return { kColLeft0 + col * (kColWidth + kColGap), kRowTop + row * kRowPitch,
	         kColLeft0 + col * (kColWidth + kColGap) + kColWidth, kRowTop + row * kRowPitch + kGroupHeight };
}
constexpr Rect groupRectAt (int index) { return groupRect (index % kGroupCols, index / kGroupCols); }

constexpr JackGroup kGroups[] = {
	{ groupRectAt (0),  "KEYBOARD", { kJackKbdCv1, kJackKbdCv2, kJackKbdCv3, kJackKbdTrig1, kJackKbdTrig2 } },
	{ groupRectAt (1),  "OSC.1",    { kJackOsc1Cv1, kJackOsc1Cv2, kJackOsc1Out1, kJackOsc1Out2 } },
	{ groupRectAt (2),  "OSC.2",    { kJackOsc2Cv1, kJackOsc2Cv2, kJackOsc2Sync, kJackOsc2Out1, kJackOsc2Out2 } },
	{ groupRectAt (3),  "NOISE / EXT", { kJackNoise, kJackExtIn } },
	{ groupRectAt (4),  "RING",     { kJackRingA, kJackRingB, kJackRingOut } },
	{ groupRectAt (5),  "ENV.",     { kJackEnvPlus, kJackEnvMinus } },
	{ groupRectAt (6),  "FILTER",   { kJackFilterIn, kJackFilterIn2, kJackFilterCv1, kJackFilterCv2, kJackFilterOut } },
	{ groupRectAt (7),  "ES/VCA.1", { kJackEs1Trig, kJackEs1In, kJackEs1Out } },
	{ groupRectAt (8),  "ES/VCA.2", { kJackEs2Trig, kJackEs2In, kJackEs2Out } },
	{ groupRectAt (9),  "ES.1 MANUAL", { kJackNone } },
	{ groupRectAt (10), "MULT",     { kJackMult1, kJackMult2, kJackMult3, kJackMult4 } },
	{ groupRectAt (11), "OUTPUT",   { kJackPan1, kJackPan2 } },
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
		case kJackRingOut: case kJackFilterOut: case kJackEs1Out: case kJackEs2Out: return "OUT";
		case kJackEnvPlus: return "+E";
		case kJackEnvMinus: return "-E";
		case kJackFilterIn: return "IN1";
		case kJackFilterIn2: return "IN2";
		case kJackEs1In: case kJackEs2In: return "IN";
		case kJackEs1Trig: case kJackEs2Trig: return "TRIG";
		case kJackPan1: return "PAN.1";
		case kJackPan2: return "PAN.2";
		default: return "";
	}
}

/** The jack pitch inside a group, and how many jacks a group holds. */
constexpr double kJackPitch = 36;
constexpr double kJackRadius = 9;

inline int groupJackCount (const JackGroup& g)
{
	int n = 0;
	while (n < 5 && g.jacks[n] != kJackNone)
		++n;
	return n;
}

/** Centre of the n-th jack of a group: spread evenly about the group's
    middle, at the group's jack row. */
inline void jackCentre (const JackGroup& g, int n, double& x, double& y)
{
	const int count = groupJackCount (g);
	const double mid = (g.r.left + g.r.right) / 2.0;
	x = mid + (n - (count - 1) / 2.0) * kJackPitch;
	y = g.r.top + 22.0;
}

/** The two ES.1 MANUAL buttons, in the group with no jacks. */
constexpr double kManualX = (groupRectAt (9).left + groupRectAt (9).right) / 2.0;
constexpr double kHoldX = kManualX - 30, kTrigX = kManualX + 30;
constexpr double kButtonY = groupRectAt (9).top + 22.0;
constexpr double kButtonRadius = 10;

} // namespace Layout
} // namespace Minisonic
