//------------------------------------------------------------------------
// Minisonic - edit controller implementation
//------------------------------------------------------------------------

#include "MinisonicController.h"
#include "MinisonicDsp.h"
#include "MinisonicEditor.h"
#include "MinisonicIDs.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ustring.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {
/** The factory presets' program list (its id is arbitrary, but fixed). */
constexpr ProgramListID kPresetListId = 1;
}

namespace Minisonic {

namespace {

//------------------------------------------------------------------------
/** A RangeParameter that formats its own text, so the host's automation
    lane and the panel's readout say the same thing. */
class MinisonicParameter : public RangeParameter
{
public:
	MinisonicParameter (const ParamDef& def, int32 flags)
	: RangeParameter (USTRING (def.title), def.id, USTRING (def.units), def.plainMin, def.plainMax,
	                  def.plainDefault, def.stepCount, flags, kRootUnitId, USTRING (def.title))
	, mDef (def)
	{
		info.defaultNormalizedValue = def.defaultNormalized ();
		setNormalized (info.defaultNormalizedValue);
	}

	ParamValue toPlain (ParamValue normalized) const SMTG_OVERRIDE { return mDef.toPlain (normalized); }
	ParamValue toNormalized (ParamValue plain) const SMTG_OVERRIDE { return mDef.toNormalized (plain); }

	void toString (ParamValue normalized, String128 string) const SMTG_OVERRIDE
	{
		char text[64] = {};
		const double plain = mDef.toPlain (normalized);

		if (mDef.type == ParamType::Enum || mDef.type == ParamType::Bool)
			std::snprintf (text, sizeof (text), "%s", enumName (mDef.id, static_cast<int> (mDef.toInternal (normalized))));
		else if (mDef.id == kKbdPort && !portamentoOn (mDef.toInternal (normalized)))
			std::snprintf (text, sizeof (text), "Off");
		else if (mDef.id == kExtInLevel && plain <= kExtInOffDb)
			std::snprintf (text, sizeof (text), "Off");
		else if (mDef.id == kKbdBend)
			std::snprintf (text, sizeof (text), "%.0f", plain);   // a range, not an offset: no sign
		else if (std::strcmp (mDef.units, "Hz") == 0)
			std::snprintf (text, sizeof (text), plain >= 1000.0 ? "%.2f k" : (plain < 100.0 ? "%.2f" : "%.1f"),
			               plain >= 1000.0 ? plain / 1000.0 : plain);
		else if (std::strcmp (mDef.units, "ms") == 0)
			std::snprintf (text, sizeof (text), plain < 10.0 ? "%.2f" : (plain < 100.0 ? "%.1f" : "%.0f"), plain);
		else if (std::strcmp (mDef.units, "x") == 0)
			std::snprintf (text, sizeof (text), "%.2f", plain);
		else if (std::strcmp (mDef.units, "dB") == 0 || std::strcmp (mDef.units, "st") == 0)
			std::snprintf (text, sizeof (text), "%+.1f", plain);
		else if (mDef.plainMin < 0.0)
			std::snprintf (text, sizeof (text), "%+.0f", plain);
		else
			std::snprintf (text, sizeof (text), "%.0f", plain);

		UString (string, str16BufferSize (String128)).assign (USTRING (text));
	}

	bool fromString (const TChar* string, ParamValue& normalized) const SMTG_OVERRIDE
	{
		if (string == nullptr)
			return false;
		char text[64] = {};
		for (int i = 0; i < 63 && string[i] != 0; ++i)
			text[i] = (string[i] < 128) ? static_cast<char> (string[i]) : '?';

		if (mDef.type == ParamType::Enum || mDef.type == ParamType::Bool)
		{
			for (int i = 0; i <= mDef.stepCount; ++i)
				if (std::strcmp (text, enumName (mDef.id, i)) == 0)
				{
					normalized = (mDef.stepCount > 0) ? static_cast<double> (i) / mDef.stepCount : 0.0;
					return true;
				}
			return false;
		}
		if ((mDef.id == kKbdPort || mDef.id == kExtInLevel) && (std::strcmp (text, "Off") == 0 || std::strcmp (text, "off") == 0))
		{
			normalized = 0.0;
			return true;
		}
		double plain = 0.0;
		if (std::sscanf (text, "%lf", &plain) != 1)
			return false;
		if (std::strcmp (mDef.units, "Hz") == 0 && std::strchr (text, 'k') != nullptr)
			plain *= 1000.0;
		normalized = std::clamp (mDef.toNormalized (plain), 0.0, 1.0);
		return true;
	}

private:
	ParamDef mDef;
};

} // anonymous namespace

//------------------------------------------------------------------------
tresult PLUGIN_API MinisonicController::initialize (FUnknown* context)
{
	const tresult result = EditControllerEx1::initialize (context);
	if (result != kResultOk)
		return result;

	// What the host calls itself, for the About box. Under the Audio Unit
	// wrapper this is the wrapper's own name - see AboutInfo.h.
	if (FUnknownPtr<IHostApplication> host (context); host)
	{
		String128 name = {};
		if (host->getName (name) == kResultOk)
		{
			char ascii[128];
			UString (name, 128).toAscii (ascii, sizeof ascii);
			mHostName = ascii;
		}
	}

	for (int i = 0; i < kParamCount; ++i)
	{
		// THE PATCH IS NOT AUTOMATABLE: a cable that moved on its own at a
		// bar line would be a surprise, and a host's automation list of 20
		// "Patch" lanes would bury the knobs. It is still saved, and still
		// travels to the processor through the parameter queue.
		int32 flags = ParameterInfo::kCanAutomate;
		if (isPatchParam (kParams[i].id))
			flags = ParameterInfo::kIsList;
		else if (kParams[i].type == ParamType::Bool)
			flags |= ParameterInfo::kIsList;
		parameters.addParameter (new MinisonicParameter (kParams[i], flags));
	}

	auto* bypass = new StringListParameter (STR16 ("Bypass"), kBypass, nullptr,
	                                        ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass |
	                                            ParameterInfo::kIsList);
	bypass->appendString (STR16 ("Off"));
	bypass->appendString (STR16 ("On"));
	parameters.addParameter (bypass);

	// The ES lamps: hidden and read-only, so a host neither shows nor
	// automates them. The title and units are empty strings, never null.
	parameters.addParameter (STR16 ("ES1 Lamp"), STR16 (""), 0, 0.0,
	                         ParameterInfo::kIsReadOnly | ParameterInfo::kIsHidden, kEs1Live);
	parameters.addParameter (STR16 ("ES2 Lamp"), STR16 (""), 0, 0.0,
	                         ParameterInfo::kIsReadOnly | ParameterInfo::kIsHidden, kEs2Live);
	parameters.addParameter (STR16 ("Ext In Meter"), STR16 (""), 0, 0.0,
	                         ParameterInfo::kIsReadOnly | ParameterInfo::kIsHidden, kExtInMeter);

	// THE WHEELS (getMidiControllerAssignment). Automatable and visible, so
	// a host without MIDI controllers can still draw them as automation.
	parameters.addParameter (new RangeParameter (STR16 ("Pitch Bend"), kPitchBendWheel, STR16 ("%"), -100.0, 100.0, 0.0,
	                                             0, ParameterInfo::kCanAutomate));
	parameters.addParameter (new RangeParameter (STR16 ("Mod Wheel"), kModWheel, STR16 ("%"), 0.0, 100.0, 0.0,
	                                             0, ParameterInfo::kCanAutomate));

	// THE FACTORY PRESETS. The root unit names the program list and the
	// program-change parameter lives in the root unit: the pairing
	// Steinberg's AU wrapper looks for to build AU factory presets.
	// ProgramList::getParameter() is NOT used - it builds its parameter
	// with null units, a host crash (found in VocalProcessor).
	UString128 rootName ("Root");
	addUnit (new Unit (rootName, kRootUnitId, kNoParentUnitId, kPresetListId));
	UString128 listName ("Factory Presets");
	auto* list = new ProgramList (listName, kPresetListId, kRootUnitId);
	auto* selector = new StringListParameter (STR16 ("Preset"), kProgram, STR16 (""),
	                                          ParameterInfo::kCanAutomate | ParameterInfo::kIsList
	                                              | ParameterInfo::kIsProgramChange,
	                                          kRootUnitId);
	for (int i = 0; i < factoryPresetCount (); ++i)
	{
		UString128 name (factoryPresetName (i));
		list->addProgram (name);
		selector->appendString (name);
	}
	addProgramList (list);
	selector->setNormalized (0.0);
	parameters.addParameter (selector);

	return kResultOk;
}

tresult PLUGIN_API MinisonicController::getMidiControllerAssignment (int32 busIndex, int16 channel,
                                                                     CtrlNumber midiControllerNumber, ParamID& id)
{
	if (busIndex != 0 || channel < 0 || channel > 15)
		return kResultFalse;
	switch (midiControllerNumber)
	{
		case ControllerNumbers::kPitchBend:    id = kPitchBendWheel; return kResultTrue;
		case ControllerNumbers::kCtrlModWheel: id = kModWheel;       return kResultTrue;
		default: return kResultFalse;
	}
}

//------------------------------------------------------------------------
tresult PLUGIN_API MinisonicController::terminate ()
{
	mEditors.clear ();
	return EditControllerEx1::terminate ();
}

//------------------------------------------------------------------------
tresult PLUGIN_API MinisonicController::setComponentState (IBStream* state)
{
	if (!state)
		return kResultFalse;
	IBStreamer streamer (state, kLittleEndian);

	int32 version = 0, count = 0;
	if (!streamer.readInt32 (version) || version > kStateVersion || !streamer.readInt32 (count))
		return kResultFalse;

	mRestoring = true;
	const tresult result = readState (streamer, version, count);
	mRestoring = false;
	return result;
}

tresult MinisonicController::readState (IBStreamer& streamer, int32 version, int32 count)
{
	// Defaults first, exactly as the processor's setState does.
	for (int i = 0; i < kParamCount; ++i)
		setParamNormalized (kParams[i].id, kParams[i].defaultNormalized ());
	setParamNormalized (kBypass, 0.0);

	for (int32 i = 0; i < count; ++i)
	{
		double v = 0.0;
		if (!streamer.readDouble (v))
			return kResultFalse;
		if (i < kParamCount)
			setParamNormalized (static_cast<ParamID> (i), migrateNormalized (version, static_cast<ParamID> (i), v));
	}
	setParamNormalized (kEs1Trig, 0.0);

	int32 bypass = 0;
	if (streamer.readInt32 (bypass))
		setParamNormalized (kBypass, bypass ? 1.0 : 0.0);
	// The preset NAME comes back; its values do not - the project's own
	// values above are what the user had, tweaks and all.
	int32 program = 0;
	if (!streamer.readInt32 (program))
		program = 0;
	setParamNormalized (kProgram, presetNormalizedFromIndex (program));
	return kResultOk;
}

//------------------------------------------------------------------------
tresult PLUGIN_API MinisonicController::notify (IMessage* message)
{
	if (message == nullptr)
		return kInvalidArgument;
	if (std::strcmp (message->getMessageID (), kAudioSettingsMessage) == 0)
	{
		IAttributeList* attrs = message->getAttributes ();
		double sampleRate = 0.0;
		if (attrs && attrs->getFloat (kSampleRateAttribute, sampleRate) == kResultOk && sampleRate > 1000.0)
		{
			About::AudioSettings a;
			a.known      = true;
			a.sampleRate = sampleRate;
			int64 v = 0;
			if (attrs->getInt (kMaxBlockAttribute, v) == kResultOk)    a.maxBlock = static_cast<int> (v);
			if (attrs->getInt (kSampleBitsAttribute, v) == kResultOk)  a.sampleBits = static_cast<int> (v);
			if (attrs->getInt (kProcessModeAttribute, v) == kResultOk) a.processMode = static_cast<int> (v);
			if (attrs->getInt (kChannelsAttribute, v) == kResultOk)    a.channels = static_cast<int> (v);
			mAudio = a;
			for (auto* editor : mEditors)
				editor->audioSettingsChanged ();
		}
		return kResultOk;
	}
	return EditControllerEx1::notify (message);
}

//------------------------------------------------------------------------
void MinisonicController::showPreset (int index)
{
	double values[kNumParams];
	if (!factoryPresetValues (index, values))
		return;
	mShowingPreset = true;
	for (int i = 0; i < kParamCount; ++i)
		if (!isGlobalSetting (static_cast<ParamID> (i)))
			setParamNormalized (static_cast<ParamID> (i), values[i]);
	mShowingPreset = false;
	if (componentHandler != nullptr)
		componentHandler->restartComponent (kParamValuesChanged);
}

//------------------------------------------------------------------------
tresult PLUGIN_API MinisonicController::setParamNormalized (ParamID tag, ParamValue value)
{
	const tresult result = EditControllerEx1::setParamNormalized (tag, value);
	if (result != kResultOk)
		return result;
	if (!mRestoring && !mShowingPreset)
		tellProcessor (tag, value);
	if (tag == kProgram && !mRestoring)
		showPreset (presetIndexFromNormalized (value));
	for (auto* editor : mEditors)
		editor->updateControl (tag, value);
	return result;
}

void MinisonicController::tellProcessor (ParamID tag, ParamValue value)
{
	// Not the wheels or the lamps: they are not in the state.
	if (!isTableParam (tag) && tag != kBypass && tag != kProgram)
		return;
	if (IPtr<IMessage> message = owned (allocateMessage ()))
	{
		message->setMessageID (kParamToldMessage);
		IAttributeList* attrs = message->getAttributes ();
		attrs->setInt (kParamIdAttribute, tag);
		attrs->setFloat (kValueAttribute, value);
		sendMessage (message);
	}
}

void MinisonicController::editFromPanel (ParamID tag, ParamValue value)
{
	beginEdit (tag);
	setParamNormalized (tag, value);
	performEdit (tag, value);
	endEdit (tag);

	// A cable is NOT AUTOMATABLE (see initialize), and REAPER makes no undo
	// step for an edit to such a parameter: its undo then took back the step
	// before, which could be adding the plug-in. Saying that the project has
	// changed gets the cable a step of its own.
	if (isPatchParam (tag))
		setDirty (true);
}

IPlugView* PLUGIN_API MinisonicController::createView (FIDString name)
{
	if (name && FIDStringsEqual (name, ViewType::kEditor))
		return new MinisonicEditor (this);
	return nullptr;
}

//------------------------------------------------------------------------
void MinisonicController::editorAttached (EditorView* editor)
{
	if (auto* e = dynamic_cast<MinisonicEditor*> (editor))
		if (std::find (mEditors.begin (), mEditors.end (), e) == mEditors.end ())
			mEditors.push_back (e);
}

void MinisonicController::editorRemoved (EditorView* editor)
{
	editorDestroyed (editor);
}

void MinisonicController::editorDestroyed (EditorView* editor)
{
	mEditors.erase (std::remove_if (mEditors.begin (), mEditors.end (),
	                                [editor] (MinisonicEditor* e) { return static_cast<EditorView*> (e) == editor; }),
	                mEditors.end ());
}

} // namespace Minisonic
