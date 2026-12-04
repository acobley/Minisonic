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
// Processor <-> controller messages: NONE, deliberately.
//
// Everything the two halves share is a parameter - the knobs, the buttons
// and the whole patch (one Enum parameter per receiving jack). A message
// from process() is silently discarded by the host's connection proxy, and
// a host that never connects the two components delivers no message at
// all, with nothing to say so. The ES lamps, which the DSP computes per
// block, travel as hidden read-only output parameters (kEs1Live,
// kEs2Live in MinisonicParams.h) for the same reason.
//
// If a message is ever added, send it from setActive, setState or notify
// - the UI thread - and say here which.
//------------------------------------------------------------------------

} // namespace Minisonic
