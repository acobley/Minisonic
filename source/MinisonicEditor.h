//------------------------------------------------------------------------
// Minisonic - the editor
//------------------------------------------------------------------------

#pragma once

#include "MinisonicLayout.h"
#include "MinisonicPanel.h"
#include "MinisonicParams.h"

#include "public.sdk/source/vst/vstguieditor.h"

#include <map>

namespace Minisonic {

class MinisonicController;

class MinisonicEditor : public Steinberg::Vst::VSTGUIEditor, public VSTGUI::IControlListener
{
public:
	explicit MinisonicEditor (MinisonicController* controller);

	bool PLUGIN_API open (void* parent, const VSTGUI::PlatformType& platformType) SMTG_OVERRIDE;
	void PLUGIN_API close () SMTG_OVERRIDE;

	void valueChanged (VSTGUI::CControl* control) SMTG_OVERRIDE;
	/** A click on a knob or button shows its current value in the readout
	    at once, before (or without) any movement. */
	void controlBeginEdit (VSTGUI::CControl* control) SMTG_OVERRIDE;

	/** Every view, into a frame. open() calls it with the real window's
	    frame; tools/render-editor calls it with one that is never opened,
	    to draw the panel into a PNG. */
	void buildViews (VSTGUI::CFrame* target);

	/** From the controller, whenever a parameter changes anywhere -
	    automation, a project load, the host's own editor. */
	void updateControl (Steinberg::Vst::ParamID tag, Steinberg::Vst::ParamValue normalized);

	/** From the controller, when the processor has reported new audio
	    settings: an open About box shows them at once. */
	void audioSettingsChanged ();

	// The About box: the wordmark opens it, any click or Escape closes it.
	void openAbout ();
	void closeAbout ();
	bool isAboutOpen () const;

private:
	/** The CAL button on oscillator `osc`: its FREQ to A = 440, the
	    keyboard's TUNE centred and SPAN 1.00 - each a complete edit, so
	    the host records and can undo it. */
	void calibrate (int osc);

	/** A cable plugged or pulled on the patch panel. */
	void patchChanged (int receivingJack, int sourceJack);

	/** "OSC1 FREQ  440.0 HZ" along the foot of the panel. */
	void showReadout (Steinberg::Vst::ParamID tag);

	double normalizedOf (Steinberg::Vst::ParamID tag) const;

	/** The preset window's "*": does any knob, switch or cable differ from
	    the preset it names? */
	void updateModified ();

	About::Info aboutInfo () const;
	void refreshAbout ();

	MinisonicController* mController = nullptr;

	// Raw pointers to views the FRAME owns; close() forgets them all.
	std::map<Steinberg::Vst::ParamID, VSTGUI::CControl*> mControls;
	Panel::PatchBay* mPatchBay = nullptr;
	Panel::Lamp*     mLamps[2] = { nullptr, nullptr };
	Panel::VuMeter*  mVu = nullptr;
	Panel::TextLine* mReadout = nullptr;
	Panel::PresetDisplay* mPreset = nullptr;
	Panel::LogoButton* mLogo = nullptr;
	Panel::AboutBox* mAbout = nullptr;

	/** Escape closes the About box: a hook on the frame, because the box
	    never has keyboard focus. */
	struct EscapeHook : VSTGUI::IKeyboardHook
	{
		MinisonicEditor* editor = nullptr;
		void onKeyboardEvent (VSTGUI::KeyboardEvent& event, VSTGUI::CFrame* frame) override;
	};
	EscapeHook mEscapeHook;
	VSTGUI::CFrame* mHookedFrame = nullptr;

	/** Set while the controller pushes a value INTO a control, so
	    valueChanged does not send it straight back out as an edit. */
	bool mUpdating = false;
};

} // namespace Minisonic
