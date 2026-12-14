#pragma once

// The Rack Extension toolchain compiles with -fno-builtin, which turns the
// libc++ spellings of math functions into out-of-line calls (its sqrt is a
// bit-serial software routine there). Reuses ProtocodusDSP::Math builtins,
// FastMath, and Simd lanes so no libm call ever reaches the audio path.

#include "ProtocodusDSP/Math/Builtins.h"
#include "ProtocodusDSP/Math/FastMath.h"
#include "ProtocodusDSP/Math/Random.h"
#include "ProtocodusDSP/Math/RandomBits.h"
#include "ProtocodusDSP/Math/Simd.h"

#include <cstdint>

namespace oregana {

namespace dsp_math = protocodus::dsp::math;

using SimdFloat4 = dsp_math::Float4;
using SimdDouble2 = dsp_math::Double2;

using dsp_math::Abs;
using dsp_math::Atan;
using dsp_math::Atan2;
using dsp_math::CatmullRom;
using dsp_math::Clamp;
using dsp_math::Copysign;
using dsp_math::Cos;
using dsp_math::DecibelsToGain;
using dsp_math::Exp;
using dsp_math::Exp10;
using dsp_math::Exp2;
using dsp_math::Floor;
using dsp_math::FlushDenormal;
using dsp_math::GainToDecibels;
using dsp_math::Hadamard16;
using dsp_math::Hadamard16Unscaled;
using dsp_math::Hadamard4;
using dsp_math::Hypot;
using dsp_math::IsFinite;
using dsp_math::IsSubnormal;
using dsp_math::Lcg32;
using dsp_math::Log;
using dsp_math::Log10;
using dsp_math::Log1p;
using dsp_math::Log2;
using dsp_math::Lround;
using dsp_math::Max;
using dsp_math::Min;
using dsp_math::Mix32;
using dsp_math::MulAdd;
using dsp_math::MulSub;
using dsp_math::Pow;
using dsp_math::Random;
using dsp_math::Sin;
using dsp_math::SinCos;
using dsp_math::Sqrt;
using dsp_math::Sum;
using dsp_math::Tan;
using dsp_math::Transpose4x4;

using dsp_math::kHalfPi;
using dsp_math::kPi;
using dsp_math::kTwoPi;

// Every pipe runs at this rate whatever the host's: a pipe's tuning and
// regulation (PipeRegulation.h) are measured from the model at this rate, as a
// tuner measures a pipe in its own air, and would not hold at another.
constexpr double kPipeRate = 48000.0;
constexpr double kSoundSpeed = 343.0;   // m/s at 20 C

// Four pipes to an instruction (FluePipe.h, ReedPipe.h), backed by
// ProtocodusDSP::Math::Simd (packed structs aligned to 4 bytes so Rack's
// 8-byte heap alignment never faults). Each lane does a pipe's own arithmetic
// in its own order, so four pipes together give the bits of four pipes apart.
#if defined(PROTOCODUSDSP_VECTOR_LANES)
#define OREGANA_FOUR 1
using Float4 = dsp_math::Float4;
using Int4 = dsp_math::Int4;
using UInt4 = dsp_math::UInt4;
inline Float4 Four(float x) { return Float4::Splat(x); }
inline Float4 ToFloat(Int4 x) { return dsp_math::ToFloat4(x); }
inline Int4 Truncated(Float4 x) { return dsp_math::ToInt4(x); }
// a where the comparison held, else b.
inline Float4 Choose(Int4 held, Float4 a, Float4 b) { return dsp_math::Select(held, a, b); }
// a where the comparison held, else 0; and a where it did not.
inline Float4 Where(Int4 held, Float4 a) { return dsp_math::Select(held, a, Float4::Splat(0.0f)); }
inline Float4 Unless(Int4 held, Float4 a) { return dsp_math::Select(held, Float4::Splat(0.0f), a); }
inline Float4 Load4(const float* p) { return Float4::Load(p); }
inline void Store4(float* p, Float4 v) { v.Store(p); }
#endif

// Four-lane-matched white noise in -1..1 from a 32-bit linear congruential
// generator (Numerical Recipes' constants): FluePipe and ReedPipe pair scalar
// NextNoise(uint32_t&) with NextNoise(UInt4&) so four pipes stepped together
// stay bit-identical to four stepped apart. Scalar-only PRNG streams use
// protocodus::dsp::math::Random.
inline float NextNoise(std::uint32_t& state) {
    state = Lcg32(state);
    return static_cast<float>(static_cast<std::int32_t>(state)) * 4.6566129e-10f;
}
#if defined(OREGANA_FOUR)
inline Float4 NextNoise(UInt4& state) {
    state = Lcg32(state);
    Int4 signedState;
    dsp_math::MemCopy(&signedState, &state, sizeof signedState);
    return ToFloat(signedState) * 4.6566129e-10f;
}
#endif

} // namespace oregana
