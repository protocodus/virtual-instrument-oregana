#pragma once

// A host at any rate from MinHostRate to 192 kHz in front of a process that
// runs at 48 kHz only: the organ (OreganaInstrument.h) and its church played as
// an effect (Churech.h). Delegates to ProtocodusDSP::Oversampling::RateBridge.

#include "ProtocodusDSP/Oversampling/RateBridge.h"

namespace oregana {

template <int Outputs, int MinHostRate = 44100>
using RateBridge = protocodus::dsp::oversampling::RateBridge<Outputs, 48000U, 64, MinHostRate>;

} // namespace oregana
