//------------------------------------------------------------------------
// Minisonic - the editor implementation
//------------------------------------------------------------------------

#include "MinisonicEditor.h"
#include "MinisonicController.h"

#include "pluginterfaces/base/ustring.h"

#include <cctype>
#include <string>

using namespace VSTGUI;
using namespace Steinberg;
using namespace Steinberg::Vst;

namespace Minisonic {

namespace {
const Lettering::Style kReadoutStyle { 7.0, Lettering::kRegular };
const CColor kReadoutInk (240, 196, 80, 255);

std::string toAscii (const String128 s)
{
	std::string out;
	for (int i = 0; i < 128 && s[i] != 0; ++i)
		out += (s[i] < 128) ? static_cast<char> (std::toupper (static_cast<int> (s[i]))) : '?';
	return out;
}
} // anonymous namespace

//------------------------------------------------------------------------
MinisonicEditor::MinisonicEditor (MinisonicController* controller)
: VSTGUIEditor (controller)
, mController (controller)
{
	ViewRect rect (0, 0, Layout::kEditorWidth, Layout::kEditorHeight);
	setRect (rect);
}

double MinisonicEditor::normalizedOf (ParamID tag) const
{
	if (mController)
		return mController->getParamNormalized (tag);
	return isTableParam (tag) ? paramDef (tag).defaultNormalized () : 0.0;
}

//------------------------------------------------------------------------
bool PLUGIN_API MinisonicEditor::open (void* parent, const PlatformType& platformType)
{
	if (frame)
		return false;

	const CRect frameSize (0, 0, Layout::kEditorWidth, Layout::kEditorHeight);
	frame = new CFrame (frameSize, this);
	frame->open (parent, platformType);
	buildViews (frame);
	return true;
}

//------------------------------------------------------------------------
void MinisonicEditor::buildViews (CFrame* target)
{
	const CRect frameSize (0, 0, Layout::kEditorWidth, Layout::kEditorHeight);
	target->addView (new Panel::Backdrop (frameSize));

	// ---- the patch panel, under the buttons that sit in it -----------
	const auto& p = Layout::kPatchPanel;
	mPatchBay = new Panel::PatchBay (CRect (p.left - 6, p.top - 10, p.right + 6, p.bottom + 6),
	                                 [this] (int to, int from) { patchChanged (to, from); });
	// Its rect is the panel plus room for the titles; it draws and hit-tests
	// in the FRAME's coordinates (a direct child of the frame), which are
	// the Layout's.
	target->addView (mPatchBay);
	for (int j = 1; j < kNumJacks; ++j)
		if (isInputJack (j) || isMultJack (j))
			mPatchBay->setSource (j, patchSourceOf (normalizedOf (static_cast<ParamID> (patchParamOfJack (j)))));

	// ---- knobs ----------------------------------------------------------
	for (const auto& k : Layout::kKnobs)
	{
		auto* knob = new Panel::Knob (k, this);
		knob->setDefaultValue (static_cast<float> (paramDef (k.tag).defaultNormalized ()));
		knob->setValueNormalized (static_cast<float> (normalizedOf (k.tag)));
		knob->setOnHover ([this] (int32_t tag) { showReadout (static_cast<ParamID> (tag)); });
		target->addView (knob);
		mControls[k.tag] = knob;
	}

	// ---- SEMI toggles -----------------------------------------------------
	for (const auto& t : Layout::kSemiToggles)
	{
		auto* toggle = new Panel::Toggle (CRect (t.x - 9, t.y - 15, t.x + 9, t.y + 15), this, static_cast<int32_t> (t.tag));
		toggle->setValueNormalized (static_cast<float> (normalizedOf (t.tag)));
		target->addView (toggle);
		mControls[t.tag] = toggle;
	}

	// ---- ES.1 MANUAL ----------------------------------------------------
	const double r = Layout::kButtonRadius + 2;
	auto* hold = new Panel::Button (CRect (Layout::kHoldX - r, Layout::kButtonY - r, Layout::kHoldX + r, Layout::kButtonY + r),
	                                this, kEs1Hold, CColor (240, 200, 30, 255), true);
	auto* trig = new Panel::Button (CRect (Layout::kTrigX - r, Layout::kButtonY - r, Layout::kTrigX + r, Layout::kButtonY + r),
	                                this, kEs1Trig, CColor (220, 40, 40, 255), false);
	for (auto* b : { hold, trig })
	{
		b->setValueNormalized (static_cast<float> (normalizedOf (static_cast<ParamID> (b->getTag ()))));
		target->addView (b);
		mControls[static_cast<ParamID> (b->getTag ())] = b;
	}

	// ---- the CAL buttons -------------------------------------------------
	for (const auto& cb : Layout::kCalButtons)
	{
		const double w = 20;
		const int osc = cb.osc;
		target->addView (new Panel::ActionButton (CRect (cb.x - w, cb.y - Layout::kCalRadius - 2, cb.x + w, cb.y + Layout::kCalRadius + 14),
		                                          "A=440", [this, osc] { calibrate (osc); }));
	}

	// ---- lamps and readout ----------------------------------------------
	for (const auto& l : Layout::kLamps)
	{
		mLamps[l.es] = new Panel::Lamp (CRect (l.x - 8, l.y - 8, l.x + 8, l.y + 8));
		mLamps[l.es]->setLevel (normalizedOf (l.es == 0 ? kEs1Live : kEs2Live));
		target->addView (mLamps[l.es]);
	}
	mReadout = new Panel::TextLine (CRect (Layout::kPlate.left + 12, Layout::kEditorHeight - 22, 700, Layout::kEditorHeight - 4),
	                                kReadoutStyle, kReadoutInk);
	target->addView (mReadout);
}

//------------------------------------------------------------------------
void PLUGIN_API MinisonicEditor::close ()
{
	mControls.clear ();
	mPatchBay = nullptr;
	mLamps[0] = mLamps[1] = nullptr;
	mReadout = nullptr;
	if (frame)
	{
		frame->forget ();
		frame = nullptr;
	}
}

//------------------------------------------------------------------------
void MinisonicEditor::controlBeginEdit (CControl* control)
{
	if (control)
		showReadout (static_cast<ParamID> (control->getTag ()));
}

//------------------------------------------------------------------------
void MinisonicEditor::valueChanged (CControl* control)
{
	if (!control || !mController || mUpdating)
		return;
	const ParamID tag = static_cast<ParamID> (control->getTag ());
	const ParamValue value = control->getValueNormalized ();
	// setParamNormalized first so the panel and host agree at once;
	// performEdit is what tells the HOST (automation, undo).
	mController->setParamNormalized (tag, value);
	mController->performEdit (tag, value);
	// A SEMI toggle: show the FREQ it now plays.
	showReadout (tag == kOsc1Quant ? kOsc1Freq : (tag == kOsc2Quant ? kOsc2Freq : tag));
}

void MinisonicEditor::calibrate (int osc)
{
	if (!mController)
		return;
	const ParamID freq = (osc == 0) ? kOsc1Freq : kOsc2Freq;
	mController->editFromPanel (freq, paramDef (freq).toNormalized (kCalibrationHz));
	mController->editFromPanel (kKbdTune, paramDef (kKbdTune).toNormalized (kCalibrationTune));
	mController->editFromPanel (kKbdSpan, paramDef (kKbdSpan).toNormalized (kCalibrationSpan));
	if (mReadout)
		mReadout->setText (osc == 0 ? "OSC1 CALIBRATED  A = 440 HZ" : "OSC2 CALIBRATED  A = 440 HZ");
}

void MinisonicEditor::patchChanged (int receivingJack, int sourceJack)
{
	const int param = patchParamOfJack (receivingJack);
	if (param < 0 || !mController)
		return;
	mController->editFromPanel (static_cast<ParamID> (param), patchNormalized (sourceJack));
	if (mReadout)
	{
		mReadout->setText (sourceJack == kJackNone
		                       ? std::string ("UNPLUGGED ") + jackName (receivingJack)
		                       : std::string (jackName (sourceJack)) + " > " + jackName (receivingJack));
	}
}

void MinisonicEditor::showReadout (ParamID tag)
{
	if (!mReadout || !mController || !isTableParam (tag))
		return;
	String128 value = {};
	mController->getParamStringByValue (tag, normalizedOf (tag), value);
	std::string text = paramDef (tag).title;
	for (auto& ch : text)
		ch = static_cast<char> (std::toupper (static_cast<unsigned char> (ch)));
	text += "  " + toAscii (value);
	const char* units = paramDef (tag).units;
	if (*units && paramDef (tag).type != ParamType::Enum && !(tag == kKbdPort && toAscii (value) == "OFF"))
	{
		std::string u = units;
		for (auto& ch : u)
			ch = static_cast<char> (std::toupper (static_cast<unsigned char> (ch)));
		text += " " + u;
	}
	// SEMI on: the dial is snapped, so say what is really played.
	const bool freq = (tag == kOsc1Freq || tag == kOsc2Freq);
	const ParamID quant = (tag == kOsc1Freq) ? kOsc1Quant : kOsc2Quant;
	if (freq && normalizedOf (quant) >= 0.5)
	{
		const double hz = quantiseOscHz (paramDef (tag).toPlain (normalizedOf (tag)));
		char line[64], note[8];
		noteNameOf (hz, note, sizeof (note));
		std::snprintf (line, sizeof (line), "%s FREQ  %.2f HZ  %s  (SEMI)", tag == kOsc1Freq ? "OSC1" : "OSC2", hz, note);
		text = line;
	}
	mReadout->setText (text);
}

//------------------------------------------------------------------------
void MinisonicEditor::updateControl (ParamID tag, ParamValue normalized)
{
	// Every pointer below is null when no views exist (close() clears
	// them), so no frame check is needed.
	if (tag == kEs1Live || tag == kEs2Live)
	{
		if (auto* lamp = mLamps[tag == kEs1Live ? 0 : 1])
			lamp->setLevel (normalized);
		return;
	}
	if (isPatchParam (tag))
	{
		if (mPatchBay)
			mPatchBay->setSource (jackOfPatchParam (tag), patchSourceOf (normalized));
		return;
	}
	auto it = mControls.find (tag);
	if (it != mControls.end () && it->second)
	{
		mUpdating = true;
		it->second->setValueNormalized (static_cast<float> (normalized));
		it->second->invalid ();
		mUpdating = false;
	}
}

} // namespace Minisonic
