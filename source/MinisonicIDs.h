//------------------------------------------------------------------------
// Minisonic - class UIDs and message identifiers
//
// These UIDs were generated fresh for this plug-in from os.urandom.
// NEVER CHANGE THEM once a build has been shipped: hosts store them in the
// project file, so a changed UID means every existing session silently
// loses the plug-in. The same is true of the four-character codes in
// resource/au-info.plist (aumu / MnSo / AECo) and both bundle identifiers
// in CMakeLists.txt.
//------------------------------------------------------------------------

#pragma once

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace Minisonic {

static const Steinberg::FUID kMinisonicProcessorUID  (0x553BA440, 0x716D5B76, 0xE965D528, 0xC9EE8D9C);
static const Steinberg::FUID kMinisonicControllerUID (0x4E19ED63, 0xF7C94151, 0x17798A5D, 0xBF8357E0);

//------------------------------------------------------------------------
// Processor <-> controller messages: TWO.
//
// Everything the two halves share while playing is a parameter - the
// knobs, the buttons and the whole patch (one Enum parameter per receiving
// jack). A message from process() is silently discarded by the host's
// connection proxy, and a host that never connects the two components
// delivers no message at all, with nothing to say so. The ES lamps, which
// the DSP computes per block, travel as hidden read-only output parameters
// (kEs1Live, kEs2Live in MinisonicParams.h) for the same reason.
//
// THE AUDIO SETTINGS (added 6 Dec 2026, as VocalProcessor's and
// WornVinyl's): sent from setActive - the UI thread - when the host has
// just set them. The controller keeps them for the About box; a host that
// never delivers it leaves the box saying "not running yet", nothing worse.
//------------------------------------------------------------------------
static const char* const kAudioSettingsMessage = "MinisonicAudioSettings";
static const char* const kSampleRateAttribute  = "sampleRate";
static const char* const kMaxBlockAttribute    = "maxBlock";
static const char* const kSampleBitsAttribute  = "sampleBits";
static const char* const kProcessModeAttribute = "processMode";
static const char* const kChannelsAttribute    = "channels";

// THE VALUES ASKED FOR (27 Dec 2026), controller to processor, so that a
// project saved before the next audio block has them: see IMinisonicTold.h.
// Undelivered, it is only as it was: the block brings the change.
static const char* const kParamToldMessage = "MinisonicParamTold";
static const char* const kParamIdAttribute = "id";
static const char* const kValueAttribute   = "value";

} // namespace Minisonic
