//------------------------------------------------------------------------
// Minisonic - telling the processor what the user has asked for, before the
// host does
//
// A host passes parameter changes to the processor with its next audio
// block, and saves the project from the PROCESSOR's getState. REAPER may
// save with no block in between (nothing has played yet, or the track is
// idle), and the project then holds the old settings - tracker issue 12,
// 27 Dec 2026. So the processor is also told directly: by the controller,
// with kParamToldMessage, and by the AU wrapper, through this interface.
//
// It changes NOTHING THAT SOUNDS. The value is only kept for getState, until
// the next block, which brings the host's own changes, or setState.
//
// DEF_CLASS_IID is in MinisonicProcessor.cpp and in MinisonicAU.mm.
//------------------------------------------------------------------------

#pragma once

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace Minisonic {

class IMinisonicTold : public Steinberg::FUnknown
{
public:
	/** This was asked for, and will arrive with a block. Any thread. */
	virtual void PLUGIN_API told (Steinberg::Vst::ParamID id, Steinberg::Vst::ParamValue normalized) = 0;
	/** Is anything still waiting for a block? */
	virtual bool PLUGIN_API anyTold () = 0;

	static const Steinberg::FUID iid;
};

DECLARE_CLASS_IID (IMinisonicTold, 0x3FB2C9D6, 0x18E7450A, 0x8C6A71F3, 0xD295E04B)

} // namespace Minisonic
