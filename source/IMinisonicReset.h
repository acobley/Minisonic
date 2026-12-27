//------------------------------------------------------------------------
// Minisonic - how our Audio Unit wrapper asks the processor for a clean start
//
// NOT IAudioProcessor::setProcessing: REAPER switches that off and on for
// its own VST3 bypass, and expects a held note to still be there afterwards
// (0.2.0.1 cleared it, and the note stayed silent). Only an AudioUnitReset
// means "forget everything", so it has a door of its own.
//
// DEF_CLASS_IID is in MinisonicProcessor.cpp and in MinisonicAU.mm: the VST3
// and the AU wrapper are separate binaries.
//------------------------------------------------------------------------

#pragma once

#include "pluginterfaces/base/funknown.h"

namespace Minisonic {

class IMinisonicReset : public Steinberg::FUnknown
{
public:
	/** Forget the last pass's sound: held notes, tails, filter, envelopes.
	    Called on the audio thread, between blocks: no allocation. */
	virtual void PLUGIN_API resetSound () = 0;

	static const Steinberg::FUID iid;
};

DECLARE_CLASS_IID (IMinisonicReset, 0x5D1E7A34, 0x92C84F0B, 0xA6E3195C, 0x7B40D28F)

} // namespace Minisonic
