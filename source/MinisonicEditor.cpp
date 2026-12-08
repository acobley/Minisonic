//------------------------------------------------------------------------
// Minisonic - the editor implementation
//------------------------------------------------------------------------

#include "MinisonicEditor.h"
#include "MinisonicController.h"
#include "MinisonicPresets.h"
#include "version.h"

// The commit this was built from - generated on every build by
// cmake-git-version.cmake. Absent (a build outside CMake, such as
// tools/render-editor), the About box says "not built from git".
#if __has_include("MinisonicGitVersion.h")
#include "MinisonicGitVersion.h"
#endif
#ifndef MINISONIC_GIT_COMMIT
#define MINISONIC_GIT_COMMIT ""
#define MINISONIC_GIT_BRANCH ""
#define MINISONIC_GIT_DIRTY  0
#endif

#include "pluginterfaces/base/ustring.h"

#include <cctype>
#include <cmath>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#endif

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

#if defined(_WIN32)
std::string narrow (const wchar_t* w, int length)
{
	const int n = WideCharToMultiByte (CP_UTF8, 0, w, length, nullptr, 0, nullptr, nullptr);
	if (n <= 0)
		return {};
	std::string s (static_cast<size_t> (n), '\0');
	WideCharToMultiByte (CP_UTF8, 0, w, length, &s[0], n, nullptr, nullptr);
	return s;
}
#endif

/** The file our own code was loaded from: ask the loader which binary holds
    this very function. (The AU wrapper's .component holds the VST3 inside
    it - AboutInfo.h's bundlePath () sorts out which bundle to name.) */
std::string moduleBinaryPath ()
{
#if defined(_WIN32)
	HMODULE handle = nullptr;
	if (! GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
	                          reinterpret_cast<LPCWSTR> (&moduleBinaryPath), &handle))
		return {};
	static wchar_t buffer[32768];
	const DWORD length = GetModuleFileNameW (handle, buffer, 32768);
	return length > 0 && length < 32768 ? narrow (buffer, static_cast<int> (length)) : std::string ();
#else
	Dl_info info;
	if (dladdr (reinterpret_cast<const void*> (&moduleBinaryPath), &info) && info.dli_fname)
		return info.dli_fname;
	return {};
#endif
}

/** The application we are running in. */
std::string processName ()
{
#if defined(_WIN32)
	static wchar_t buffer[32768];
	const DWORD length = GetModuleFileNameW (nullptr, buffer, 32768);
	if (length == 0 || length >= 32768)
		return {};
	std::string s = narrow (buffer, static_cast<int> (length));
	const auto slash = s.find_last_of ("\\/");
	s = (slash == std::string::npos) ? s : s.substr (slash + 1);
	const auto dot = s.rfind ('.');
	return dot == std::string::npos ? s : s.substr (0, dot);
#else
	const char* name = getprogname ();
	return name ? name : "";
#endif
}

CRect toCRect (const Layout::Rect& r) { return CRect (r.left, r.top, r.right, r.bottom); }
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
		if (isInputJack (j))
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

	// ---- the toggles: SEMI x 2, the MODEL switches, NOISE COLOUR --------
	for (const auto& t : Layout::kToggles)
	{
		auto* toggle = new Panel::Toggle (CRect (t.x - 9, t.y - 15, t.x + 9, t.y + 15), this, static_cast<int32_t> (t.tag),
		                                  t.mid ? 3 : 2);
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
	mVu = new Panel::VuMeter (toCRect (Layout::kVuMeter));
	mVu->setLevel (normalizedOf (kExtInMeter));
	target->addView (mVu);
	mReadout = new Panel::TextLine (CRect (Layout::kPlate.left + 12, Layout::kEditorHeight - 22, 700, Layout::kEditorHeight - 4),
	                                kReadoutStyle, kReadoutInk);
	target->addView (mReadout);

	// ---- the preset window ---------------------------------------------
	mPreset = new Panel::PresetDisplay (toCRect (Layout::kPresetDisplay), this, static_cast<int32_t> (kProgram));
	std::vector<std::string> names;
	for (int i = 0; i < factoryPresetCount (); ++i)
		names.emplace_back (factoryPresetName (i));
	mPreset->setNames (names);
	mPreset->setValueNormalized (static_cast<float> (mController ? mController->getParamNormalized (kProgram) : 0.0));
	target->addView (mPreset);
	mControls[kProgram] = mPreset;
	updateModified ();

	// ---- the wordmark opens the About box, which goes LAST so it is on
	// top of everything, hidden until then ---------------------------------
	mLogo = new Panel::LogoButton (toCRect (Layout::logoRect ()), [this] () { openAbout (); });
	target->addView (mLogo);
	mAbout = new Panel::AboutBox (frameSize, [this] () { closeAbout (); });
	mAbout->setVisible (false);
	target->addView (mAbout);
	mEscapeHook.editor = this;
	target->registerKeyboardHook (&mEscapeHook);
	mHookedFrame = target;
}

//------------------------------------------------------------------------
void PLUGIN_API MinisonicEditor::close ()
{
	if (mHookedFrame)
		mHookedFrame->unregisterKeyboardHook (&mEscapeHook);
	mHookedFrame = nullptr;
	mPreset = nullptr;
	mLogo = nullptr;
	mAbout = nullptr;
	mControls.clear ();
	mPatchBay = nullptr;
	mLamps[0] = mLamps[1] = nullptr;
	mVu = nullptr;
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
	if (!mReadout || !mController)
		return;
	if (tag == kProgram)
	{
		const int i = presetIndexFromNormalized (mController->getParamNormalized (kProgram));
		char line[80];
		std::snprintf (line, sizeof (line), "PRESET %02d  %s", i + 1, factoryPresetName (i));
		std::string text = line;
		for (auto& ch : text)
			ch = static_cast<char> (std::toupper (static_cast<unsigned char> (ch)));
		mReadout->setText (text);
		return;
	}
	if (!isTableParam (tag))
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
	// An ES/VCA on ORIGINAL goes no faster than the hardware did.
	const bool esTime = (tag == kEs1Attack || tag == kEs1Decay || tag == kEs2Attack || tag == kEs2Decay);
	const ParamID esModel = (tag == kEs1Attack || tag == kEs1Decay) ? kEs1Model : kEs2Model;
	if (esTime && normalizedOf (esModel) >= 0.5 && paramDef (tag).toPlain (normalizedOf (tag)) < 15.0)
		text += "  (ORIGINAL 15 MS)";
	mReadout->setText (text);
}

//------------------------------------------------------------------------
void MinisonicEditor::updateControl (ParamID tag, ParamValue normalized)
{
	// Every pointer below is null when no views exist (close() clears
	// them), so no frame check is needed.
	if (tag == kExtInMeter)
	{
		if (mVu)
			mVu->setLevel (normalized);
		return;
	}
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
	}
	else
	{
		auto it = mControls.find (tag);
		if (it != mControls.end () && it->second)
		{
			mUpdating = true;
			it->second->setValueNormalized (static_cast<float> (normalized));
			it->second->invalid ();
			mUpdating = false;
		}
	}
	if (tag == kProgram || isTableParam (tag))
		updateModified ();
}

//------------------------------------------------------------------------
void MinisonicEditor::updateModified ()
{
	if (!mPreset || !mController)
		return;
	double preset[kNumParams];
	bool edited = false;
	if (factoryPresetValues (mPreset->currentIndex (), preset))
		for (int i = 0; i < kParamCount && !edited; ++i)
		{
			const ParamID id = kParams[i].id;
			if (id == kEs1Trig)   // momentary: pressing it is playing, not editing
				continue;
			edited = std::fabs (preset[id] - mController->getParamNormalized (id)) > 1e-4;
		}
	mPreset->setModified (edited);
}

//------------------------------------------------------------------------
// The About box
//------------------------------------------------------------------------
About::Info MinisonicEditor::aboutInfo () const
{
	About::Info info;
	info.version     = FULL_VERSION_STR;
	info.commit      = MINISONIC_GIT_COMMIT;
	info.branch      = MINISONIC_GIT_BRANCH;
	info.dirty       = MINISONIC_GIT_DIRTY != 0;
	info.binaryPath  = moduleBinaryPath ();
	info.processName = processName ();
	if (mController)
	{
		info.audio    = mController->getAudioSettings ();
		info.hostName = mController->getHostName ();
	}
	return info;
}

bool MinisonicEditor::isAboutOpen () const
{
	return mAbout != nullptr && mAbout->isVisible ();
}

void MinisonicEditor::refreshAbout ()
{
	if (mAbout)
		mAbout->setRows (About::rows (aboutInfo ()));
}

void MinisonicEditor::openAbout ()
{
	if (mAbout == nullptr || isAboutOpen ())
		return;
	refreshAbout ();
	mAbout->setVisible (true);
	mAbout->invalid ();
}

void MinisonicEditor::closeAbout ()
{
	// Called from the box's own mouse handler: hide it, never remove it.
	if (!isAboutOpen ())
		return;
	mAbout->setVisible (false);
	if (frame)
		frame->invalid ();
}

void MinisonicEditor::audioSettingsChanged ()
{
	if (isAboutOpen ())
		refreshAbout ();
}

void MinisonicEditor::EscapeHook::onKeyboardEvent (KeyboardEvent& event, CFrame*)
{
	if (editor != nullptr && editor->isAboutOpen () && event.type == EventType::KeyDown
	    && event.virt == VirtualKey::Escape)
	{
		editor->closeAbout ();
		event.consumed = true;
	}
}

} // namespace Minisonic
