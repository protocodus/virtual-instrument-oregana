#pragma once

#include "ProtocodusDSP/Reverbs/Church.h"

namespace oregana {

// Oregana runs at 48 kHz. Churech also runs natively at 44.1 kHz.
using Nave = protocodus::dsp::reverbs::Church48k;

} // namespace oregana
