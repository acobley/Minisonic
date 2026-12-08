//------------------------------------------------------------------------
// Minisonic - factory presets
//
// A preset is a whole instrument: knob settings AND cables. Applying one
// starts from every knob's default and an EMPTY patch panel, then sets
// what the preset names - so nothing leaks in from the last sound, and
// the default patch's cables do not either.
//
// They reach the host as a VST3 program list behind kProgram, which
// Steinberg's AU wrapper turns into AU factory presets, so they appear in
// the host's own preset menu either way. The processor and the controller
// both apply them from this one table. No SDK header.
//------------------------------------------------------------------------

#pragma once

#include "MinisonicParams.h"

namespace Minisonic {

/** The program-change parameter (not in the table, not saved as a value:
    the index is appended to the state). */
constexpr ParamID kProgram = 1003;
static_assert (kProgram != kEs1Live && kProgram != kEs2Live && kProgram != kExtInMeter && kProgram != kBypass, "kProgram must not share an id");

int factoryPresetCount ();
const char* factoryPresetName (int index);

/** Every table parameter's normalised value for preset `index` (defaults,
    and no cables, for anything it does not name). False if out of range. */
bool factoryPresetValues (int index, double normalizedOut[kNumParams]);

/** The program parameter's normalised value -> preset index, accepting
    BOTH conventions: the VST3 one, i / (count - 1), and the one
    Steinberg's AU wrapper sends from NewFactoryPresetSet, i / count.
    (round (v * (count - 1)) picks the preset BELOW the one asked for near
    the top of an AU host's menu - found in VocalProcessor.) */
int presetIndexFromNormalized (double normalized);
double presetNormalizedFromIndex (int index);

} // namespace Minisonic
