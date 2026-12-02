#pragma once

// The Rack Extension toolchain compiles with -fno-builtin, which turns the
// libc++ spellings of math functions into out-of-line calls (its sqrt is a
// bit-serial software routine there). Reuses ProtocodusDSP::Math builtins,
// FastMath, and Simd lanes so no libm call ever reaches the audio path.

#include "ProtocodusDSP/Math/Builtins.h"
#include "ProtocodusDSP/Math/FastMath.h"
#include "ProtocodusDSP/Math/Simd.h"

#include <cstdint>

namespace oregana {

namespace dsp_math = protocodus::dsp::math;

using SimdFloat4 = dsp_math::Float4;
using SimdDouble2 = dsp_math::Double2;

using dsp_math::Abs;
using dsp_math::CatmullRom;
using dsp_math::Clamp;
using dsp_math::Copysign;
using dsp_math::Cos;
using dsp_math::DecibelsToGain;
using dsp_math::Exp;
using dsp_math::Exp2;
using dsp_math::FlushDenormal;
using dsp_math::GainToDecibels;
using dsp_math::Hadamard16;
using dsp_math::Hadamard16Unscaled;
using dsp_math::Hadamard4;
using dsp_math::IsFinite;
using dsp_math::Log;
using dsp_math::Log1p;
using dsp_math::Log2;
using dsp_math::Max;
using dsp_math::Min;
using dsp_math::MulAdd;
using dsp_math::MulSub;
using dsp_math::Pow;
using dsp_math::Sin;
using dsp_math::SinCos;
using dsp_math::Sqrt;
using dsp_math::Sum;
using dsp_math::Tan;
using dsp_math::Transpose4x4;

using dsp_math::kHalfPi;
using dsp_math::kPi;
using dsp_math::kTwoPi;

inline double Log10(double x) noexcept { return dsp_math::Log2(x) * 0.30102999566398119521; }
inline double Exp10(double x) noexcept { return dsp_math::Exp2(x * 3.32192809488736234787); }

// Every pipe runs at this rate whatever the host's: a pipe's tuning and
// regulation (PipeRegulation.h) are measured from the model at this rate, as a
// tuner measures a pipe in its own air, and would not hold at another.
constexpr double kPipeRate = 48000.0;
constexpr double kSoundSpeed = 343.0;   // m/s at 20 C

// Four pipes to an instruction (FluePipe.h, ReedPipe.h). The GNU vector types
// survive the Rack toolchain, which vectorizes nothing by itself, as NEON and
// SSE2. They are used for locals only: a member of this type would be read
// with aligned loads the heap does not promise. Each lane does a pipe's own
// arithmetic in its own order, so four pipes together give the bits of four
// pipes apart.
#if (defined(__GNUC__) || defined(__clang__)) && !defined(PROTOCODUSDSP_SCALAR_LANES)
#define OREGANA_FOUR 1
typedef float Float4 __attribute__((vector_size(16)));
typedef std::int32_t Int4 __attribute__((vector_size(16)));
typedef std::uint32_t UInt4 __attribute__((vector_size(16)));
inline Float4 Four(float x) { return Float4 { x, x, x, x }; }
inline Float4 ToFloat(Int4 x) { return __builtin_convertvector(x, Float4); }
inline Int4 Truncated(Float4 x) { return __builtin_convertvector(x, Int4); }
// a where the comparison held, else b.
inline Float4 Choose(Int4 held, Float4 a, Float4 b) { return (Float4)((held & (Int4)a) | (~held & (Int4)b)); }
// a where the comparison held, else 0; and a where it did not.
inline Float4 Where(Int4 held, Float4 a) { return (Float4)(held & (Int4)a); }
inline Float4 Unless(Int4 held, Float4 a) { return (Float4)(~held & (Int4)a); }
inline Float4 Abs(Float4 x) { return (Float4)((Int4)x & Int4 { 0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff }); }
inline Float4 Sqrt(Float4 x) {
#if defined(PROTOCODUSDSP_ELEMENTWISE_SQRT)
    return __builtin_elementwise_sqrt(x);
#else
    return Float4 { Sqrt(x[0]), Sqrt(x[1]), Sqrt(x[2]), Sqrt(x[3]) };
#endif
}
inline Float4 Load4(const float* p) {
    Float4 v;
    __builtin_memcpy(&v, p, sizeof v);
    return v;
}
inline void Store4(float* p, Float4 v) { __builtin_memcpy(p, &v, sizeof v); }
#endif

// White noise in -1..1 from a 32-bit linear congruential generator (Numerical
// Recipes' constants): each pipe owns one, so its turbulence is its own and a
// render is the same every time.
inline float NextNoise(std::uint32_t& state) {
    state = state * 1664525u + 1013904223u;
    return static_cast<float>(static_cast<std::int32_t>(state)) * 4.6566129e-10f;
}
#if defined(OREGANA_FOUR)
inline Float4 NextNoise(UInt4& state) {
    state = state * 1664525u + 1013904223u;
    return ToFloat((Int4)state) * 4.6566129e-10f;
}
#endif

} // namespace oregana
