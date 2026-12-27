//------------------------------------------------------------------------
// Minisonic - edit controller
//------------------------------------------------------------------------

#pragma once

#include "AboutInfo.h"
#include "MinisonicParams.h"
#include "MinisonicPresets.h"

#include "public.sdk/source/vst/vsteditcontroller.h"
#include "base/source/fstreamer.h"

#include <string>
#include <vector>

namespace Minisonic {

class MinisonicEditor;

class MinisonicController : public Steinberg::Vst::EditControllerEx1, public Steinberg::Vst::IMidiMapping
{
public:
	static Steinberg::FUnknown* createInstance (void*)
	{
		return (Steinberg::Vst::IEditController*)new MinisonicController;
	}

	Steinberg::tresult PLUGIN_API initialize (Steinberg::FUnknown* context) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API terminate () SMTG_OVERRIDE;

	/** The PROCESSOR's state - what the host saved. Reads the identical
	    layout MinisonicProcessor::getState writes, defaults first. */
	Steinberg::tresult PLUGIN_API setComponentState (Steinberg::IBStream* state) SMTG_OVERRIDE;

	/** No controller-only state; both succeed, so a host saving an empty
	    one logs no error. */
	Steinberg::tresult PLUGIN_API setState (Steinberg::IBStream*) SMTG_OVERRIDE { return Steinberg::kResultOk; }
	Steinberg::tresult PLUGIN_API getState (Steinberg::IBStream*) SMTG_OVERRIDE { return Steinberg::kResultOk; }

	Steinberg::tresult PLUGIN_API setParamNormalized (Steinberg::Vst::ParamID tag,
	                                                  Steinberg::Vst::ParamValue value) SMTG_OVERRIDE;

	Steinberg::IPlugView* PLUGIN_API createView (Steinberg::FIDString name) SMTG_OVERRIDE;

	/** Pitch bend and CC1, on every channel, as the two wheel parameters:
	    how a VST3 host (and the AU wrapper) finds out where to send them. */
	Steinberg::tresult PLUGIN_API getMidiControllerAssignment (Steinberg::int32 busIndex, Steinberg::int16 channel,
	                                                           Steinberg::Vst::CtrlNumber midiControllerNumber,
	                                                           Steinberg::Vst::ParamID& id) SMTG_OVERRIDE;

	OBJ_METHODS (MinisonicController, Steinberg::Vst::EditControllerEx1)
	DEFINE_INTERFACES
		DEF_INTERFACE (Steinberg::Vst::IMidiMapping)
	END_DEFINE_INTERFACES (Steinberg::Vst::EditControllerEx1)
	REFCOUNT_METHODS (Steinberg::Vst::EditControllerEx1)

	/** One complete edit from the panel - begin, perform, end - plus the
	    controller's own copy, so panel and host agree at once. Used for
	    the patch cables, which change in one step rather than a drag. */
	void editFromPanel (Steinberg::Vst::ParamID tag, Steinberg::Vst::ParamValue value);

	/** The processor's audio settings (kAudioSettingsMessage). */
	Steinberg::tresult PLUGIN_API notify (Steinberg::Vst::IMessage* message) SMTG_OVERRIDE;

	/** For the About box: how the processor is being run, and what the
	    host calls itself. */
	const About::AudioSettings& getAudioSettings () const { return mAudio; }
	const std::string& getHostName () const { return mHostName; }

	void editorAttached (Steinberg::Vst::EditorView* editor) SMTG_OVERRIDE;
	void editorRemoved (Steinberg::Vst::EditorView* editor) SMTG_OVERRIDE;

	/** THE dynamic_cast TRAP: this is called from ~EditorView(), by which
	    point the MinisonicEditor part is already destroyed and a
	    dynamic_cast returns null. So the list is searched by comparing
	    UPCAST pointers, never by casting the argument down. */
	void editorDestroyed (Steinberg::Vst::EditorView* editor) SMTG_OVERRIDE;

private:
	/** The values in setComponentState's stream, after its header. */
	Steinberg::tresult readState (Steinberg::IBStreamer& streamer, Steinberg::int32 version, Steinberg::int32 count);

	/** A preset chosen from the host's menu: bring the knobs and cables
	    along (the processor applies the same preset to the sound). */
	void showPreset (int index);

	std::vector<MinisonicEditor*> mEditors;
	/** Tell the processor at once, for a save before the next block
	    (IMinisonicTold.h). */
	void tellProcessor (Steinberg::Vst::ParamID tag, Steinberg::Vst::ParamValue value);

	bool mRestoring = false;       // in setComponentState: the processor has it
	bool mShowingPreset = false;   // the processor works these out from the preset
	About::AudioSettings mAudio;
	std::string mHostName;
};

} // namespace Minisonic
