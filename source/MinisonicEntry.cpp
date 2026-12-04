//------------------------------------------------------------------------
// Minisonic - plug-in factory
//------------------------------------------------------------------------

#include "MinisonicController.h"
#include "MinisonicIDs.h"
#include "MinisonicProcessor.h"
#include "version.h"

#include "public.sdk/source/main/pluginfactory.h"

#define stringPluginName "Minisonic"

using namespace Steinberg::Vst;
using namespace Minisonic;

//------------------------------------------------------------------------
BEGIN_FACTORY_DEF (stringCompanyName, "https://github.com/", "")

	// An INSTRUMENT: PlugType::kInstrumentSynth. Agrees with the 'aumu'
	// type in resource/au-info.plist and with the buses the processor
	// adds - notes in, stereo out, no audio input.
	DEF_CLASS2 (INLINE_UID_FROM_FUID (kMinisonicProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            stringPluginName,
	            Vst::kDistributable,
	            PlugType::kInstrumentSynth,
	            FULL_VERSION_STR,
	            kVstVersionString,
	            MinisonicProcessor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (kMinisonicControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            stringPluginName "Controller",
	            0,
	            "",
	            FULL_VERSION_STR,
	            kVstVersionString,
	            MinisonicController::createInstance)

END_FACTORY
