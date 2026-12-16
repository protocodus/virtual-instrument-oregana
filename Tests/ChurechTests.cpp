// Churech contracts: silence stays silence, a dry mix is the sound itself,
// the church rings longer in a larger building and with a longer Decay, the
// sound's own level falls with Distance, Duck draws the church down under a
// sound, the cuts take what they cut, a changed control neither clicks nor
// jumps, and the same samples come out however the host cuts its blocks and
// at every host rate.
#include "DSP/Churech.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

namespace {

using namespace oregana;

int failures = 0;

void Expect(bool ok, const char* test, const char* what, double value) {
    std::printf("%s %s: %s (%.4g)\n", ok ? "PASS" : "FAIL", test, what, value);
    if (!ok) ++failures;
}

double Db(double x) { return 20.0 * std::log10(x + 1.0e-30); }

struct Take {
    int rate = 48000;
    std::vector<float> left, right;
    std::size_t At(double seconds) const { return Min(left.size(), static_cast<std::size_t>(seconds * rate)); }
    double Rms(double from, double to) const {
        double sum = 0.0;
        for (std::size_t i = At(from); i < At(to); ++i) sum += static_cast<double>(left[i]) * left[i] + static_cast<double>(right[i]) * right[i];
        return std::sqrt(sum / static_cast<double>(Max<std::size_t>(At(to) - At(from), 1)));
    }
    double Peak(double from, double to) const {
        float peak = 0.0f;
        for (std::size_t i = At(from); i < At(to); ++i) peak = Max(peak, Max(Abs(left[i]), Abs(right[i])));
        return peak;
    }
    // The largest step between two samples: a click stands far above a
    // tail's or a tone's own.
    double Jump(double from, double to) const {
        float most = 0.0f;
        for (std::size_t i = At(from) + 1; i < At(to); ++i)
            most = Max(most, Max(Abs(left[i] - left[i - 1]), Abs(right[i] - right[i - 1])));
        return most;
    }
};

using Source = float (*)(std::size_t i, int rate);

float Click(std::size_t i, int) { return i == 0 ? 1.0f : 0.0f; }
// Pink-ish noise for 0.5 s, then silence: a stroke that fills the church.
float Burst(std::size_t i, int rate) {
    if (i >= static_cast<std::size_t>(rate / 2)) return 0.0f;
    static std::uint32_t state = 1;
    if (i == 0) state = 1;
    return 0.25f * NextNoise(state);
}
float Tone(std::size_t i, int rate) { return 0.3f * static_cast<float>(std::sin(kTwoPi * 220.0 * static_cast<double>(i) / rate)); }

// `change`, if given, is applied at `changeAt` seconds.
Take Play(const Churech::Controls& controls, Source source, double seconds, int rate = 48000, int block = 64,
          const Churech::Controls* change = nullptr, double changeAt = 0.0) {
    auto churech = std::make_unique<Churech>();
    churech->Prepare(rate);
    churech->Set(controls);
    Take take;
    take.rate = rate;
    const auto frames = static_cast<std::size_t>(seconds * rate);
    take.left.resize(frames);
    take.right.resize(frames);
    std::vector<float> inLeft(frames), inRight(frames);
    for (std::size_t i = 0; i < frames; ++i) inLeft[i] = inRight[i] = source(i, rate);
    const auto changeFrame = static_cast<std::size_t>(changeAt * rate);
    for (std::size_t done = 0; done < frames;) {
        auto n = Min<std::size_t>(static_cast<std::size_t>(block), frames - done);
        if (change != nullptr && done <= changeFrame && changeFrame < done + n) {
            if (changeFrame > done) n = changeFrame - done;
            else churech->Set(*change);
        }
        churech->Process(&inLeft[done], &inRight[done], &take.left[done], &take.right[done], static_cast<int>(n));
        done += n;
    }
    return take;
}

// The time the tail takes to fall from -5 to -35 dB below its loudest
// 10 ms, doubled: T30 as a room's decay is read.
double DecaySeconds(const Take& take) {
    const auto window = static_cast<std::size_t>(0.01 * take.rate);
    std::vector<double> levels;
    for (std::size_t i = 0; i + window <= take.left.size(); i += window) {
        double sum = 0.0;
        for (std::size_t k = i; k < i + window; ++k) sum += static_cast<double>(take.left[k]) * take.left[k] + static_cast<double>(take.right[k]) * take.right[k];
        levels.push_back(10.0 * std::log10(sum + 1.0e-30));
    }
    std::size_t loudest = 0;
    for (std::size_t i = 0; i < levels.size(); ++i)
        if (levels[i] > levels[loudest]) loudest = i;
    std::size_t from = loudest, to = loudest;
    while (from < levels.size() && levels[from] > levels[loudest] - 5.0) ++from;
    to = from;
    while (to < levels.size() && levels[to] > levels[loudest] - 35.0) ++to;
    return 2.0 * static_cast<double>(to - from) * 0.01;
}

Churech::Controls Wet() {
    Churech::Controls c;
    c.mix = 1.0;
    return c;
}

void SilenceStaysSilent() {
    const Take take = Play(Wet(), [](std::size_t, int) { return 0.0f; }, 1.0);
    Expect(take.Peak(0.0, 1.0) == 0.0, "Silence", "no sound in gives exact silence out", take.Peak(0.0, 1.0));
    // And once a burst has rung out under -140 dB, exact silence again.
    Churech::Controls c = Wet();
    c.type = Churech::kChapel;
    const Take after = Play(c, Burst, 6.0);
    Expect(after.Peak(5.5, 6.0) == 0.0, "Silence", "a chapel rung out returns to exact silence", after.Peak(5.5, 6.0));
}

void DryIsTheSound() {
    Churech::Controls c;
    c.mix = 0.0;
    const Take take = Play(c, Tone, 0.5);
    double most = 0.0;
    for (std::size_t i = 0; i < take.left.size(); ++i) most = Max(most, static_cast<double>(Abs(take.left[i] - Tone(i, 48000))));
    Expect(most == 0.0, "Dry", "Mix 0 at the nearest place is the sound itself", most);
}

void LargerRingsLonger() {
    double previous = 0.0;
    for (int type = 0; type < Churech::kTypes; ++type) {
        Churech::Controls c = Wet();
        c.type = type;
        const double t = DecaySeconds(Play(c, Burst, 14.0));
        char what[96];
        std::snprintf(what, sizeof what, "type %d rings longer than the one before, near its building's %.1f s", type,
                      Churech::kBuildings[static_cast<std::size_t>(type)].decay);
        const double asked = Churech::kBuildings[static_cast<std::size_t>(type)].decay;
        // The air takes the treble sooner than the middle: a broadband T30
        // reads shorter than the mid-range decay asked for.
        Expect(t > previous && t > 0.4 * asked && t < 1.3 * asked, "Types", what, t);
        previous = t;
    }
    Churech::Controls shorter = Wet(), longer = Wet();
    shorter.decay = 0.5;
    longer.decay = 2.0;
    const double ts = DecaySeconds(Play(shorter, Burst, 14.0)), tl = DecaySeconds(Play(longer, Burst, 14.0));
    Expect(tl > 3.0 * ts, "Decay", "Decay x2 rings over three times as long as x0.5", tl / ts);
}

void DistanceLowersTheSound() {
    // Since 0.15.1, Mix = 0% stays bit-exact unity dry regardless of Distance;
    // the gain-compensated direct attenuation engages cleanly across 0..15% Mix.
    Churech::Controls near, far;
    near.mix = far.mix = 0.25;
    near.earlyLevel = far.earlyLevel = 0.0;
    far.distance = 1.0;
    const double drop = Db(Play(far, Tone, 0.03).Rms(0.005, 0.03) / Play(near, Tone, 0.03).Rms(0.005, 0.03));
    Expect(drop < -2.0 && drop > -3.5, "Distance", "the furthest place lowers direct insert level ~2.6 dB", drop);

    // On an insert (Mix 30%), overall track loudness stays balanced within 2.5 dB across Distance.
    Churech::Controls insNear, insFar;
    insNear.mix = insFar.mix = 0.3;
    insFar.distance = 1.0;
    const double insertDelta = Db(Play(insFar, Burst, 1.5).Rms(0.05, 0.6) / Play(insNear, Burst, 1.5).Rms(0.05, 0.6));
    Expect(Abs(insertDelta) < 2.5, "Distance", "insert Mix 30% stays balanced across Distance, dB", insertDelta);

    // And the church's answer changes arrival with the place.
    Churech::Controls wetNear = Wet(), wetFar = Wet();
    wetFar.distance = 1.0;
    const Take a = Play(wetNear, Click, 0.3), b = Play(wetFar, Click, 0.3);
    auto first = [](const Take& t) {
        for (std::size_t i = 0; i < t.left.size(); ++i)
            if (Abs(t.left[i]) + Abs(t.right[i]) > 1.0e-4f) return static_cast<double>(i) / t.rate;
        return 1.0;
    };
    Expect(first(b) != first(a), "Distance", "the first reflection moves with the place", first(b) - first(a));
}

void DuckDrawsTheChurchDown() {
    Churech::Controls open = Wet(), ducked = Wet();
    ducked.duck = 1.0;
    const double under = Db(Play(ducked, Tone, 2.0).Rms(1.0, 2.0) / Play(open, Tone, 2.0).Rms(1.0, 2.0));
    Expect(under < -12.0, "Duck", "a -10 dBFS tone draws the church down over 12 dB", under);
    const Take a = Play(open, Burst, 4.0), b = Play(ducked, Burst, 4.0);
    const double after = Db(b.Rms(2.0, 3.0) / a.Rms(2.0, 3.0));
    Expect(after > -1.0, "Duck", "the tail comes back once the sound stops", after);
}

void CutsTakeWhatTheyCut() {
    Churech::Controls open = Wet(), cut = Wet();
    cut.lowCutHz = 1000.0;
    cut.highCutHz = 1000.0;
    const double taken = Db(Play(cut, Burst, 2.0).Rms(0.0, 2.0) / Play(open, Burst, 2.0).Rms(0.0, 2.0));
    Expect(taken < -6.0, "Cuts", "both cuts at 1 kHz leave a narrow band", taken);
}

void ChangesDoNotClick() {
    // A ringing cathedral turned to a chapel, moved to the far place, the
    // pre-delay thrown and the mix and the cuts thrown, at once.
    Churech::Controls from = Wet();
    from.type = Churech::kCathedral;
    Churech::Controls to = from;
    to.type = Churech::kChapel;
    to.distance = 1.0;
    to.seat = 1.0;
    to.preDelayMs = 200.0;
    to.mix = 0.5;
    to.lowCutHz = 400.0;
    to.highCutHz = 2000.0;
    to.outputDb = -6.0;
    const Take still = Play(from, Burst, 2.0);
    const Take turned = Play(from, Burst, 2.0, 48000, 64, &to, 1.0);
    const double ringing = still.Jump(0.9, 1.0), turning = turned.Jump(1.0, 1.1);
    Expect(turning < 2.0 * ringing, "Changes", "every control thrown at once steps no more than the tail itself", turning / ringing);
}

void BlocksAndRates() {
    Churech::Controls c = Wet();
    c.mix = 0.6;
    c.duck = 0.5;
    c.distance = 0.4;
    const Take a = Play(c, Burst, 1.5, 48000, 64), b = Play(c, Burst, 1.5, 48000, 17);
    double most = 0.0;
    for (std::size_t i = 0; i < a.left.size(); ++i) most = Max(most, static_cast<double>(Abs(a.left[i] - b.left[i]) + Abs(a.right[i] - b.right[i])));
    Expect(most == 0.0, "Blocks", "64- and 17-sample blocks give the same samples", most);
    const double reference = Play(c, Burst, 1.5, 48000).Rms(0.2, 1.5);
    for (int rate : { 44100, 88200, 96000, 192000 }) {
        const Take t = Play(c, Burst, 1.5, rate);
        char what[64];
        std::snprintf(what, sizeof what, "at %d Hz the church is within 1 dB of 48 kHz's", rate);
        Expect(Abs(Db(t.Rms(0.2, 1.5) / reference)) < 1.0, "Rates", what, Db(t.Rms(0.2, 1.5) / reference));
    }
}

void TrueStereoPreservesImage() {
    const auto renderClick = [](bool leftOnly) {
        auto churech = std::make_unique<Churech>();
        churech->Prepare(48000);
        churech->Set(Wet());
        Take take;
        take.rate = 48000;
        const std::size_t frames = 96000;
        take.left.resize(frames);
        take.right.resize(frames);
        std::vector<float> inLeft(frames), inRight(frames);
        (leftOnly ? inLeft[0] : inRight[0]) = 1.0f;
        for (std::size_t done = 0; done < frames; done += 64)
            churech->Process(&inLeft[done], &inRight[done], &take.left[done], &take.right[done], 64);
        return take;
    };
    const Take fromLeft = renderClick(true), fromRight = renderClick(false);
    const auto sumSq = [](const std::vector<float>& v, std::size_t a, std::size_t b) {
        double s = 0.0;
        for (std::size_t i = a; i < b; ++i) s += static_cast<double>(v[i]) * v[i];
        return s;
    };
    const std::size_t earlyEnd = static_cast<std::size_t>(0.08 * 48000);
    const double leftBiasDb = 10.0 * std::log10((sumSq(fromLeft.left, 0, earlyEnd) + 1.0e-30) / (sumSq(fromLeft.right, 0, earlyEnd) + 1.0e-30));
    const double rightBiasDb = 10.0 * std::log10((sumSq(fromRight.right, 0, earlyEnd) + 1.0e-30) / (sumSq(fromRight.left, 0, earlyEnd) + 1.0e-30));
    Expect(leftBiasDb > 8.0 && rightBiasDb > 8.0, "TrueStereo", "early reflections preserve strong left/right source separation, dB", Min(leftBiasDb, rightBiasDb));

    const std::size_t lateStart = static_cast<std::size_t>(0.2 * 48000), lateEnd = static_cast<std::size_t>(1.5 * 48000);
    double dot = 0.0, eL = 0.0, eR = 0.0;
    for (std::size_t i = lateStart; i < lateEnd; ++i) {
        const double l = fromLeft.left[i], r = fromRight.left[i];
        dot += l * r;
        eL += l * l;
        eR += r * r;
    }
    const double lateCorr = Abs(dot / Sqrt(eL * eR + 1.0e-30));
    Expect(lateCorr < 0.25, "TrueStereo", "late tails from left and right inputs are decorrelated", lateCorr);
}

void EarlyReflectionsAreWideAndDense() {
    Churech::Controls c = Wet();
    c.type = Churech::kCathedral;
    const Take take = Play(c, Click, 0.3);
    const std::size_t earlyEnd = static_cast<std::size_t>(0.08 * 48000);
    double dot = 0.0, eL = 0.0, eR = 0.0;
    for (std::size_t i = 0; i < earlyEnd; ++i) {
        const double l = take.left[i], r = take.right[i];
        dot += l * r;
        eL += l * l;
        eR += r * r;
    }
    const double earlyCorr = dot / Sqrt(eL * eR + 1.0e-30);
    Expect(earlyCorr < 0.5, "EarlyDensity", "centered cathedral early reflections are stereo, not mono-collapsed", earlyCorr);
    const double gapRelDb = Db(take.Rms(0.015, 0.05) / (take.Rms(0.08, 0.2) + 1.0e-30));
    Expect(gapRelDb > -10.0, "EarlyDensity", "15-50 ms cathedral early window has smooth buildup vs 80-200 ms, dB", gapRelDb);
}

void LoftAndSeat() {
    // Loft (1.0 organ loft under the vault vs 0.0 floor) changes first-reflection geometry and overhead presence.
    Churech::Controls floorC = Wet(), loftC = Wet();
    floorC.loft = 0.0;
    loftC.loft = 1.0;
    const Take tf = Play(floorC, Click, 0.25), tl = Play(loftC, Click, 0.25);
    double diff = 0.0;
    for (std::size_t i = 0; i < tf.left.size(); ++i) diff += Abs(tf.left[i] - tl.left[i]);
    Expect(diff > 0.05, "Loft", "organ loft reflections differ markedly from floor source", diff);

    // Seat moves direct sound on active inserts (mono-safe ILD + head-shadow), while Mix = 0% stays unity dry.
    Churech::Controls dryCenter, dryRight;
    dryCenter.mix = dryRight.mix = 0.20;
    dryCenter.earlyLevel = dryRight.earlyLevel = 0.0;
    dryRight.seat = 1.0;
    const Take tr = Play(dryRight, Tone, 0.03);
    const double dryRatio = Db(tr.Rms(0.005, 0.03) / Play(dryCenter, Tone, 0.03).Rms(0.005, 0.03));
    double earDiff = 0.0;
    for (std::size_t i = tr.At(0.005); i < tr.At(0.03); ++i) earDiff += Abs(tr.left[i] - tr.right[i]);
    Expect(earDiff > 1.0 && Abs(dryRatio) < 4.0, "SeatDirect", "off-axis seat shapes direct left/right level and shadow", earDiff);
}

void FreezeSidechainSafetyAndMemory() {
    // Freeze sustains energy indefinitely without decaying, then releases smoothly when turned off.
    auto ch = std::make_unique<Churech>();
    ch->Prepare(48000);
    Churech::Controls c = Wet();
    c.type = Churech::kChapel;
    c.freeze = false;
    ch->Set(c);
    const int block = 64;
    std::vector<float> zero(block, 0.0f), burst(48000, 0.0f), ol(block), orr(block);
    std::uint32_t rng = 9;
    for (int i = 0; i < 12000; ++i) burst[static_cast<std::size_t>(i)] = 0.25f * NextNoise(rng);
    for (int pos = 0; pos < 12000; pos += block) ch->Process(&burst[static_cast<std::size_t>(pos)], &burst[static_cast<std::size_t>(pos)], ol.data(), orr.data(), block);
    c.freeze = true;
    ch->Set(c);
    auto measureRms = [&](int frames) {
        double p = 0.0;
        for (int pos = 0; pos < frames; pos += block) {
            ch->Process(zero.data(), zero.data(), ol.data(), orr.data(), block);
            for (int i = 0; i < block; ++i) p += static_cast<double>(ol[static_cast<std::size_t>(i)]) * ol[static_cast<std::size_t>(i)] + static_cast<double>(orr[static_cast<std::size_t>(i)]) * orr[static_cast<std::size_t>(i)];
        }
        return std::sqrt(p / (2.0 * frames));
    };
    (void)measureRms(24000); // settle into freeze
    const double earlyF = measureRms(24000);
    (void)measureRms(48000 * 3);
    const double lateF = measureRms(24000);
    Expect(earlyF > 1.0e-3 && Abs(Db(lateF / earlyF)) < 0.2, "Freeze", "frozen tail holds level across 3+ seconds in a chapel, dB drift", Db(lateF / earlyF));

    // External sidechain ducks a steady dry+wet tone while main input does not trigger it.
    ch->Prepare(48000);
    Churech::Controls scC = Wet();
    scC.duck = 1.0;
    ch->Set(scC);
    std::vector<float> quietIn(block, 0.02f), loudSc(block, 0.7f);
    for (int k = 0; k < 400; ++k) ch->Process(quietIn.data(), quietIn.data(), ol.data(), orr.data(), block, zero.data(), zero.data());
    double openScRms = 0.0;
    for (int k = 0; k < 50; ++k) {
        ch->Process(quietIn.data(), quietIn.data(), ol.data(), orr.data(), block, zero.data(), zero.data());
        for (int i = 0; i < block; ++i) openScRms += ol[static_cast<std::size_t>(i)] * ol[static_cast<std::size_t>(i)];
    }
    for (int k = 0; k < 400; ++k) ch->Process(quietIn.data(), quietIn.data(), ol.data(), orr.data(), block, loudSc.data(), loudSc.data());
    double duckedScRms = 0.0;
    for (int k = 0; k < 50; ++k) {
        ch->Process(quietIn.data(), quietIn.data(), ol.data(), orr.data(), block, loudSc.data(), loudSc.data());
        for (int i = 0; i < block; ++i) duckedScRms += ol[static_cast<std::size_t>(i)] * ol[static_cast<std::size_t>(i)];
    }
    const double scGr = Db(std::sqrt(duckedScRms / (openScRms + 1.0e-30)));
    Expect(scGr < -15.0 && ch->MeterDuckGr() > 0.5f, "SidechainDuck", "external sidechain draws reverb down cleanly, dB", scGr);

    // Output soft safety limiter + zero-latency 44.1 kHz + compact RAM (< 2.5 MiB).
    ch->Prepare(44100);
    Expect(ch->ChurchLateSamples() == 0, "NativeRate441", "44.1 kHz runs natively with zero latency, samples", ch->ChurchLateSamples());
    Churech::Controls hot = Wet();
    hot.type = Churech::kCathedral;
    hot.decay = 2.0;
    hot.decayBass = 2.0;
    hot.outputDb = 12.0;
    ch->Set(hot);
    std::vector<float> hotIn(block);
    float peakOut = 0.0f;
    for (int k = 0; k < 600; ++k) {
        for (int i = 0; i < block; ++i) hotIn[static_cast<std::size_t>(i)] = 0.9f * static_cast<float>(std::sin(kTwoPi * 80.0 * (k * block + i) / 44100.0));
        ch->Process(hotIn.data(), hotIn.data(), ol.data(), orr.data(), block);
        for (int i = 0; i < block; ++i) peakOut = Max(peakOut, Max(Abs(ol[static_cast<std::size_t>(i)]), Abs(orr[static_cast<std::size_t>(i)])));
    }
    Expect(peakOut < 1.0f && peakOut > 0.85f && ch->MeterOutLeft() > 0.8f, "SafetyLimiter", "soft limiter prevents digital clipping under +12 dB Cathedral overload", peakOut);
    Expect(sizeof(Churech) < 2621440u, "Memory", "Churech instance fits under 2.5 MiB", static_cast<double>(sizeof(Churech)) / 1048576.0);
}

void MonoCombFree() {
    // At Width = 0, mono L+R sum has zero comb notches across frequency (0..40 ms early window).
    Churech::Controls c = Wet();
    c.width = 0.0;
    const Take monoW = Play(c, Click, 0.25);
    double maxStereoDiff = 0.0;
    for (std::size_t i = 0; i < monoW.left.size(); ++i) maxStereoDiff = Max(maxStereoDiff, static_cast<double>(Abs(monoW.left[i] - monoW.right[i])));
    Expect(maxStereoDiff < 1.0e-5, "MonoSafe", "Width = 0 yields identical L and R with zero comb coloring", maxStereoDiff);
}

void LiveLoftUpdatesGeometry() {
    Churech::Controls low = Wet();
    low.type = Churech::kCathedral;
    low.loft = 0.0;
    Churech::Controls high = low;
    high.loft = 1.0;
    const Take stayLow = Play(low, Burst, 1.2);
    const Take sweptHigh = Play(low, Burst, 1.2, 48000, 64, &high, 0.25);
    double sqDiff = 0.0;
    const std::size_t from = sweptHigh.At(0.35), to = sweptHigh.At(1.0);
    for (std::size_t i = from; i < to; ++i) {
        const double dl = sweptHigh.left[i] - stayLow.left[i], dr = sweptHigh.right[i] - stayLow.right[i];
        sqDiff += dl * dl + dr * dr;
    }
    const double rmsDiff = std::sqrt(sqDiff / static_cast<double>(Max<std::size_t>(to - from, 1)));
    Expect(rmsDiff > 1.0e-3, "LiveLoft", "sweeping Loft during live audio updates 3D early reflections", rmsDiff);
}

void DistinctBuildingFdnSizes() {
    std::array<double, Churech::kTypes> onsetMs {};
    for (int t = 0; t < Churech::kTypes; ++t) {
        Churech::Controls c = Wet();
        c.type = t;
        c.earlyLevel = 0.0;
        const Take ir = Play(c, Click, 0.12);
        std::size_t hit = ir.left.size();
        for (std::size_t i = 0; i < ir.left.size(); ++i) {
            if (Abs(ir.left[i]) + Abs(ir.right[i]) > 1.0e-4f) {
                hit = i;
                break;
            }
        }
        onsetMs[static_cast<std::size_t>(t)] = static_cast<double>(hit) * 1000.0 / ir.rate;
    }
    const bool strict = onsetMs[0] < onsetMs[1] && onsetMs[1] < onsetMs[2] && onsetMs[2] < onsetMs[3];
    Expect(strict && onsetMs[0] < 26.0 && onsetMs[3] > 55.0 && onsetMs[3] < 80.0, "FdnSizes",
           "Chapel..Cathedral have strictly distinct FDN onsets, ms (Cathedral)", onsetMs[3]);

    // Pre-delay = 200 ms on a 1-sample impulse must not be eaten by idle sleep before returning.
    Churech::Controls pd = Wet();
    pd.preDelayMs = 200.0;
    const Take pdTake = Play(pd, Click, 0.4);
    Expect(pdTake.Rms(0.22, 0.35) > 1.0e-3 && pdTake.Peak(0.0, 0.19) == 0.0, "PreDelay200",
           "200 ms Pre-delay preserves impulse past idle threshold", pdTake.Rms(0.22, 0.35));
}

void NoCathedralReflectionPileup() {
    Churech::Controls c = Wet();
    c.type = Churech::kCathedral;
    const Take ir = Play(c, Click, 0.25);
    const double preRms = ir.Rms(0.160, 0.168);
    const double at170Rms = ir.Rms(0.170, 0.176);
    const double jumpDb = Db(at170Rms / (preRms + 1.0e-30));
    Expect(jumpDb < 3.0, "CathedralEarly", "no reflection pileup spike at 170-176 ms, dB jump", jumpDb);
}

void DryPathPureAtZeroMix() {
    Churech::Controls c;
    c.mix = 0.0;
    c.outputDb = 0.0;
    // Since 0.15.1, Distance, Seat, and Loft never alter the dry path at Mix = 0%.
    // Since 0.15.3, the safety limiter acts on the wet signal only, leaving even hot dry signals bit-exact.
    c.distance = 1.0;
    c.seat = 1.0;
    c.loft = 0.0;
    auto hotSine = [](std::size_t i, int rate) {
        return 1.6f * static_cast<float>(std::sin(kTwoPi * 440.0 * static_cast<double>(i) / rate));
    };
    const Take t = Play(c, hotSine, 0.2);
    double maxErr = 0.0;
    for (std::size_t i = 0; i < t.left.size(); ++i)
        maxErr = Max(maxErr, static_cast<double>(Max(Abs(t.left[i] - hotSine(i, 48000)), Abs(t.right[i] - hotSine(i, 48000)))));
    Expect(maxErr == 0.0, "DryPurity", "+4 dBFS signal at Mix 0% is bit-exact, never limited, even at Distance 100% / Seat R100", maxErr);
}

void SeatMonoSafeAndFastGlide() {
    // Measure direct-path Seat before Cathedral's 65.9 ms FDN onset (earlyLevel = 0.0, Mix = 20%).
    Churech::Controls centered, offAxis;
    centered.type = offAxis.type = Churech::kCathedral;
    centered.mix = offAxis.mix = 0.20;
    centered.earlyLevel = offAxis.earlyLevel = 0.0;
    offAxis.seat = 1.0;
    auto notchTone = [](std::size_t i, int rate) {
        return 0.4f * static_cast<float>(std::sin(kTwoPi * 1412.0 * static_cast<double>(i) / rate));
    };
    const Take tc = Play(centered, notchTone, 0.064, 48000, 64);
    const Take ts = Play(offAxis, notchTone, 0.064, 48000, 64);
    auto monoRms = [](const Take& t, double a, double b) {
        double p = 0.0;
        for (std::size_t i = t.At(a); i < t.At(b); ++i) {
            const double m = 0.5 * (t.left[i] + t.right[i]);
            p += m * m;
        }
        return std::sqrt(p / static_cast<double>(Max<std::size_t>(t.At(b) - t.At(a), 1)));
    };
    const double monoDropDb = Db(monoRms(ts, 0.005, 0.060) / monoRms(tc, 0.005, 0.060));
    Expect(monoDropDb > -3.0, "SeatMonoSafe", "Seat = 1.0 preserves mono sum at 1412 Hz without comb notch, dB", monoDropDb);

    // Check fast 20 ms glide even at 192 kHz (0.045..0.064 s stays before 65.9 ms Cathedral FDN onset).
    const Take swept192 = Play(centered, notchTone, 0.065, 192000, 64, &offAxis, 0.020);
    const Take settled192 = Play(offAxis, notchTone, 0.065, 192000, 64);
    double lateDiff192 = 0.0;
    for (std::size_t i = swept192.At(0.045); i < swept192.At(0.064); ++i)
        lateDiff192 = Max(lateDiff192, static_cast<double>(Abs(swept192.right[i] - settled192.right[i])));
    Expect(lateDiff192 < 1.0e-4, "SeatGlide192", "192 kHz Seat transition finishes within 25 ms", lateDiff192);
}

void LivingFreezeAndIdleSleep() {
    // Idle room with Freeze enabled outputs exact silence and stays at rest.
    Churech::Controls idleF = Wet();
    idleF.freeze = true;
    const Take silentFreeze = Play(idleF, [](std::size_t, int) { return 0.0f; }, 0.5);
    Expect(silentFreeze.Peak(0.0, 0.5) == 0.0, "FreezeIdle", "idle room with Freeze enabled emits exact silence", silentFreeze.Peak(0.0, 0.5));

    // Active frozen tail maintains living phase evolution rather than locking identically period-to-period.
    auto ch = std::make_unique<Churech>();
    ch->Prepare(48000);
    Churech::Controls c = Wet();
    c.type = Churech::kChapel;
    c.modulation = 0.5;
    ch->Set(c);
    const int block = 64;
    std::vector<float> zero(block, 0.0f), burst(block), ol(block), orr(block);
    std::uint32_t rng = 33;
    for (int pos = 0; pos < 12000; pos += block) {
        for (int i = 0; i < block; ++i) burst[static_cast<std::size_t>(i)] = 0.25f * NextNoise(rng);
        ch->Process(burst.data(), burst.data(), ol.data(), orr.data(), block);
    }
    c.freeze = true;
    ch->Set(c);
    for (int k = 0; k < 400; ++k) ch->Process(zero.data(), zero.data(), ol.data(), orr.data(), block);
    std::vector<float> snapA(24000), snapB(24000);
    for (std::size_t pos = 0; pos < 24000; pos += block) {
        ch->Process(zero.data(), zero.data(), &snapA[pos], orr.data(), block);
    }
    for (int k = 0; k < 1500; ++k) ch->Process(zero.data(), zero.data(), ol.data(), orr.data(), block);
    for (std::size_t pos = 0; pos < 24000; pos += block) {
        ch->Process(zero.data(), zero.data(), &snapB[pos], orr.data(), block);
    }
    double dot = 0.0, eA = 0.0, eB = 0.0;
    for (std::size_t i = 0; i < 24000; ++i) {
        dot += static_cast<double>(snapA[i]) * snapB[i];
        eA += static_cast<double>(snapA[i]) * snapA[i];
        eB += static_cast<double>(snapB[i]) * snapB[i];
    }
    const double wfCorr = Abs(dot / Sqrt(eA * eB + 1.0e-30));
    const double driftDb = Db(Sqrt(eB / (eA + 1.0e-30)));
    Expect(Abs(driftDb) < 0.2 && wfCorr < 0.5, "FreezeAlive", "lossless modulated Freeze evolves naturally without losing level", wfCorr);
}

void CvDirtyFlagMatchesFreshSet() {
    auto chSingle = std::make_unique<Churech>();
    auto chRepeated = std::make_unique<Churech>();
    chSingle->Prepare(48000);
    chRepeated->Prepare(48000);
    Churech::Controls base = Wet();
    base.mix = 0.45;
    chSingle->Set(base);
    chRepeated->Set(base);
    const int block = 64, batches = 300;
    std::vector<float> in(block), lA(block), rA(block), lB(block), rB(block);
    double maxDiff = 0.0;
    for (int b = 0; b < batches; ++b) {
        for (int i = 0; i < block; ++i) in[static_cast<std::size_t>(i)] = Tone(static_cast<std::size_t>(b * block + i), 48000);
        chRepeated->Set(base);
        chSingle->Process(in.data(), in.data(), lA.data(), rA.data(), block);
        chRepeated->Process(in.data(), in.data(), lB.data(), rB.data(), block);
        for (int i = 0; i < block; ++i)
            maxDiff = Max(maxDiff, static_cast<double>(Max(Abs(lA[static_cast<std::size_t>(i)] - lB[static_cast<std::size_t>(i)]),
                                                           Abs(rA[static_cast<std::size_t>(i)] - rB[static_cast<std::size_t>(i)]))));
    }
    Expect(maxDiff == 0.0, "CvDirtyFlagParity", "repeated Set() with fixed room params is bit-exact with single Set()", maxDiff);

    // Modulating Mix at batch rate leaves FDN untouched and glides cleanly without clicks.
    chRepeated->Prepare(48000);
    float prevL = 0.0f, maxJump = 0.0f;
    Churech::Controls lfo = base;
    for (int b = 0; b < 400; ++b) {
        const double phase = static_cast<double>(b) * 64.0 / 48000.0 * 2.0;
        const double tri = 1.0 - 2.0 * Abs((phase - std::floor(phase)) - 0.5);
        lfo.mix = 0.05 + 0.80 * tri;
        chRepeated->Set(lfo);
        for (int i = 0; i < block; ++i) in[static_cast<std::size_t>(i)] = Tone(static_cast<std::size_t>(b * block + i), 48000);
        chRepeated->Process(in.data(), in.data(), lB.data(), rB.data(), block);
        for (int i = 0; i < block; ++i) {
            if (b > 0 || i > 0) maxJump = Max(maxJump, Abs(lB[static_cast<std::size_t>(i)] - prevL));
            prevL = lB[static_cast<std::size_t>(i)];
        }
    }
    Expect(maxJump < 0.05f, "CvMixLfoSmooth", "batch-rate Mix LFO glides without FDN clicks", maxJump);
}

void StereoLinkedLimiterPreservesBalance() {
    auto ch = std::make_unique<Churech>();
    ch->Prepare(48000);
    Churech::Controls c;
    c.mix = 0.0;
    c.outputDb = 0.0;
    ch->Set(c);
    const int block = 64, batches = 200;
    std::vector<float> inL(block), inR(block), outL(block), outR(block);
    float peak = 0.0f;
    double pL = 0.0, pR = 0.0;
    for (int b = 0; b < batches; ++b) {
        for (int i = 0; i < block; ++i) {
            const double s = std::sin(kTwoPi * 330.0 * static_cast<double>(b * block + i) / 48000.0);
            inL[static_cast<std::size_t>(i)] = static_cast<float>(1.6 * s);
            inR[static_cast<std::size_t>(i)] = static_cast<float>(0.4 * s);
        }
        ch->Process(inL.data(), inR.data(), outL.data(), outR.data(), block);
        for (int i = 0; i < block; ++i) {
            peak = Max(peak, Max(Abs(outL[static_cast<std::size_t>(i)]), Abs(outR[static_cast<std::size_t>(i)])));
            if (b >= 40) {
                pL += static_cast<double>(outL[static_cast<std::size_t>(i)]) * outL[static_cast<std::size_t>(i)];
                pR += static_cast<double>(outR[static_cast<std::size_t>(i)]) * outR[static_cast<std::size_t>(i)];
            }
        }
    }
    const double ratio = std::sqrt(pL / (pR + 1.0e-30));
    Expect(peak > 1.5f && Abs(ratio - 4.0) < 1.0e-4, "StereoLinkedLimiter",
           "asymmetric +4 dBFS dry passes unlimited with its 4:1 L/R balance", ratio);

    // And the wet path's stereo-linked limiter still holds a +12 dB Cathedral overload under 0 dBFS.
    ch->Prepare(48000);
    Churech::Controls wetHot = Wet();
    wetHot.type = Churech::kCathedral;
    wetHot.decay = 2.0;
    wetHot.decayBass = 2.0;
    wetHot.outputDb = 12.0;
    ch->Set(wetHot);
    float wetPeak = 0.0f;
    for (int b = 0; b < 500; ++b) {
        for (int i = 0; i < block; ++i) {
            const double s = std::sin(kTwoPi * 90.0 * static_cast<double>(b * block + i) / 48000.0);
            inL[static_cast<std::size_t>(i)] = static_cast<float>(0.9 * s);
            inR[static_cast<std::size_t>(i)] = static_cast<float>(0.9 * s);
        }
        ch->Process(inL.data(), inR.data(), outL.data(), outR.data(), block);
        for (int i = 0; i < block; ++i)
            wetPeak = Max(wetPeak, Max(Abs(outL[static_cast<std::size_t>(i)]), Abs(outR[static_cast<std::size_t>(i)])));
    }
    Expect(wetPeak < 1.0f && wetPeak > 0.85f, "WetLimiter", "the church's +12 dB overload is held under 0 dBFS", wetPeak);
}

void BrightTrebleRelaxesAirCap() {
    Churech::Controls dark = Wet(), bright = Wet();
    dark.type = bright.type = Churech::kCathedral;
    dark.decayTreble = 0.2;
    bright.decayTreble = 0.6;
    const Take td = Play(dark, Burst, 2.2), tb = Play(bright, Burst, 2.2);
    auto hfTailRms = [](const Take& t) {
        double p = 0.0;
        const std::size_t a = t.At(1.0), b = t.At(2.0);
        for (std::size_t i = Max<std::size_t>(a, 2); i < b; ++i) {
            const double d2L = static_cast<double>(t.left[i]) - 2.0 * t.left[i - 1] + t.left[i - 2];
            const double d2R = static_cast<double>(t.right[i]) - 2.0 * t.right[i - 1] + t.right[i - 2];
            p += d2L * d2L + d2R * d2R;
        }
        return std::sqrt(p / static_cast<double>(Max<std::size_t>(b - a, 1)));
    };
    const double liftDb = Db(hfTailRms(tb) / hfTailRms(td));
    Expect(liftDb > 6.0, "BrightTrebleAir", "Cathedral 0.6x Treble retains > +6 dB late HF energy vs 0.2x, dB", liftDb);
}

void WideModulationDepthAtFull() {
    for (int type : { static_cast<int>(Churech::kChapel), static_cast<int>(Churech::kCathedral) }) {
        const int sr = (type == Churech::kChapel) ? 44100 : 48000;
        Churech::Controls normal = Wet(), wideMod = Wet();
        normal.type = wideMod.type = type;
        normal.modulation = 0.25;
        wideMod.modulation = 1.0;
        const Take tn = Play(normal, Burst, 2.0, sr), tw = Play(wideMod, Burst, 2.0, sr);
        double peak = 0.0, diffSq = 0.0, refSq = 0.0;
        const std::size_t a = tw.At(1.0), b = tw.At(1.8);
        for (std::size_t i = 0; i < tw.left.size(); ++i) {
            const float l = tw.left[i], r = tw.right[i];
            if (!(l == l && r == r)) peak = 999.0;
            peak = Max(peak, static_cast<double>(Max(Abs(l), Abs(r))));
        }
        for (std::size_t i = a; i < b; ++i) {
            const double dl = tw.left[i] - tn.left[i], dr = tw.right[i] - tn.right[i];
            diffSq += dl * dl + dr * dr;
            refSq += tn.left[i] * tn.left[i] + tn.right[i] * tn.right[i];
        }
        const double relDiff = std::sqrt(diffSq / (refSq + 1.0e-30));
        char what[80];
        std::snprintf(what, sizeof what, "type %d at %d Hz Mod 100%% is bounded and distinct vs 25%%", type, sr);
        Expect(peak < 1.0 && relDiff > 0.1, "WideModulation", what, relDiff);
    }
}

void FreezeArmedOnSilenceCapturesChord() {
    auto ch = std::make_unique<Churech>();
    ch->Prepare(48000);
    Churech::Controls c = Wet();
    c.type = Churech::kChapel;
    c.freeze = true;
    ch->Set(c);
    const int block = 64;
    std::vector<float> zero(block, 0.0f), burst(block), ol(block), orr(block);
    float silentPeak = 0.0f;
    for (int k = 0; k < 20; ++k) {
        ch->Process(zero.data(), zero.data(), ol.data(), orr.data(), block);
        for (int i = 0; i < block; ++i) silentPeak = Max(silentPeak, Max(Abs(ol[static_cast<std::size_t>(i)]), Abs(orr[static_cast<std::size_t>(i)])));
    }
    Expect(silentPeak == 0.0f, "FreezeArmSilence", "armed Freeze emits exact silence before sound arrives", silentPeak);

    std::uint32_t rng = 77;
    for (int k = 0; k < 263; ++k) {
        for (int i = 0; i < block; ++i) burst[static_cast<std::size_t>(i)] = 0.25f * NextNoise(rng);
        ch->Process(burst.data(), burst.data(), ol.data(), orr.data(), block);
    }
    auto measureRms = [&](int batches) {
        double p = 0.0;
        for (int k = 0; k < batches; ++k) {
            ch->Process(zero.data(), zero.data(), ol.data(), orr.data(), block);
            for (int i = 0; i < block; ++i)
                p += static_cast<double>(ol[static_cast<std::size_t>(i)]) * ol[static_cast<std::size_t>(i)]
                     + static_cast<double>(orr[static_cast<std::size_t>(i)]) * orr[static_cast<std::size_t>(i)];
        }
        return std::sqrt(p / (2.0 * block * batches));
    };
    (void)measureRms(263);
    const double earlyRms = measureRms(300);
    (void)measureRms(1500);
    const double lateRms = measureRms(300);
    const double driftDb = Db(lateRms / (earlyRms + 1.0e-30));
    Expect(earlyRms > 1.0e-3 && Abs(driftDb) < 0.3, "FreezeArmCapture",
           "Freeze armed on silence captures played chord and holds 2+ s in Chapel, dB drift", driftDb);
}

void FreezeTypeSwitchStaysSteady() {
    auto ch = std::make_unique<Churech>();
    ch->Prepare(48000);
    Churech::Controls c = Wet();
    c.type = Churech::kChurch;
    ch->Set(c);
    const int block = 64;
    std::vector<float> zero(block, 0.0f), burst(block), ol(block), orr(block);
    std::uint32_t rng = 99;
    for (int k = 0; k < 250; ++k) {
        for (int i = 0; i < block; ++i) burst[static_cast<std::size_t>(i)] = 0.25f * NextNoise(rng);
        ch->Process(burst.data(), burst.data(), ol.data(), orr.data(), block);
    }
    c.freeze = true;
    ch->Set(c);
    auto stats = [&](int batches) {
        double p = 0.0;
        float prev = 0.0f, jump = 0.0f;
        for (int k = 0; k < batches; ++k) {
            ch->Process(zero.data(), zero.data(), ol.data(), orr.data(), block);
            for (int i = 0; i < block; ++i) {
                const float v = ol[static_cast<std::size_t>(i)];
                p += static_cast<double>(v) * v;
                if (k > 0 || i > 0) jump = Max(jump, Abs(v - prev));
                prev = v;
            }
        }
        return std::pair<double, float> { std::sqrt(p / (block * batches)), jump };
    };
    (void)stats(250);
    const auto before = stats(200);
    c.type = Churech::kCathedral;
    ch->Set(c);
    const auto after = stats(300);
    const double shiftDb = Db(after.first / (before.first + 1.0e-30));
    c.freeze = false;
    ch->Set(c);
    (void)stats(3000);
    const auto released = stats(200);
    Expect(Abs(shiftDb) < 0.5 && after.second < 2.0f * before.second && released.first < before.first * 0.4,
           "FreezeTypeSwitch", "switching Type during Freeze stays steady and releases cleanly, dB", shiftDb);
}

void DcOffsetBlockedInFreeze() {
    auto ch = std::make_unique<Churech>();
    ch->Prepare(48000);
    Churech::Controls c = Wet();
    c.type = Churech::kChurch;
    c.decayBass = 2.0;
    ch->Set(c);
    const int block = 64;
    std::vector<float> dc(block, 0.2f), zero(block, 0.0f), ol(block), orr(block);
    for (int k = 0; k < 500; ++k) ch->Process(dc.data(), dc.data(), ol.data(), orr.data(), block);
    c.freeze = true;
    ch->Set(c);
    double sum = 0.0;
    const int batches = 300;
    for (int k = 0; k < batches; ++k) {
        ch->Process(zero.data(), zero.data(), ol.data(), orr.data(), block);
        for (int i = 0; i < block; ++i) sum += static_cast<double>(ol[static_cast<std::size_t>(i)]);
    }
    const double mean = Abs(sum / (block * batches));
    Expect(mean < 0.02, "DcOffsetBlocked", "5 Hz pre-blocker stops DC accumulation before Freeze", mean);
}

void GoldenRatioCruciformAndEastChoir() {
    constexpr double kPhi = 1.618033988749895;
    constexpr double kInvPhi = 1.0 / kPhi;
    constexpr double kPhiSq = kPhi * kPhi;
    double maxRatioErr = 0.0;
    for (int i = 0; i < Nave::kArchitectures; ++i) {
        const auto& s = Nave::kArchitecturesSpec[static_cast<std::size_t>(i)];
        maxRatioErr = Max(maxRatioErr, Abs(s.crossAt - 0.618));
        maxRatioErr = Max(maxRatioErr, Abs(s.tranWide / s.naveLong - kInvPhi));
        if (i < Nave::kArchCathedral) {
            maxRatioErr = Max(maxRatioErr, Abs(s.naveLong / s.naveWide - kPhiSq));
            maxRatioErr = Max(maxRatioErr, Abs(s.tranWide / s.naveWide - kPhi));
        } else {
            Expect(s.naveLong / s.naveWide > kPhiSq, "CruciformRatio", "Cathedral nave length exceeds phi^2 width", s.naveLong / s.naveWide);
        }
        const double nearListenerY = Max(s.fromWall + 2.5, s.crossAt * s.naveLong - 0.5 * s.tranLong - 1.5);
        const double crossWestEdge = s.crossAt * s.naveLong - 0.5 * s.tranLong;
        const double srcY = 0.78 * s.naveLong;
        const double crossEastEdge = s.crossAt * s.naveLong + 0.5 * s.tranLong;
        Expect(nearListenerY < crossWestEdge && srcY > crossEastEdge, "EastChoir",
               "front pew sits west of crossing while east choir stands east of crossing, m", srcY - nearListenerY);
    }
    Expect(maxRatioErr < 0.005, "GoldenRatio", "all four churches match golden-ratio cruciform proportions, max err", maxRatioErr);

    // Distance 0 (front pews) vs Distance 1 (back pews) shifts early/late energy ratio clearly.
    Churech::Controls front = Wet(), back = Wet();
    front.type = back.type = Churech::kCathedral;
    back.distance = 1.0;
    const Take tf = Play(front, Click, 0.6), tb = Play(back, Click, 0.6);
    const double frontEarlyToLateDb = Db(tf.Rms(0.002, 0.070) / (tf.Rms(0.10, 0.50) + 1.0e-30));
    const double backEarlyToLateDb = Db(tb.Rms(0.002, 0.070) / (tb.Rms(0.10, 0.50) + 1.0e-30));
    Expect(frontEarlyToLateDb - backEarlyToLateDb > 4.0, "ChoirToPewDistance",
           "back pews shift early/late balance toward late field vs front pews, dB", frontEarlyToLateDb - backEarlyToLateDb);

    // Live Width 0.8 -> 0.0 during active audio must converge completely to L == R (< 1e-5) within 0.2 s.
    Churech::Controls wideC = Wet(), monoC = Wet();
    wideC.width = 0.8;
    monoC.width = 0.0;
    const Take liveMono = Play(wideC, Burst, 0.6, 48000, 64, &monoC, 0.15);
    double maxStereoResidual = 0.0;
    for (std::size_t i = liveMono.At(0.35); i < liveMono.At(0.6); ++i)
        maxStereoResidual = Max(maxStereoResidual, static_cast<double>(Abs(liveMono.left[i] - liveMono.right[i])));
    Expect(maxStereoResidual < 1.0e-5, "LiveWidthMonoSettle",
           "live Width 0.8 -> 0.0 settles bit-exact to L == R within 0.2 s", maxStereoResidual);

    std::printf("INFO sizeof(Churech)=%zu bytes (%.3f MiB)\n", sizeof(Churech), static_cast<double>(sizeof(Churech)) / 1048576.0);
}

void DcBlockerNoSubnormalsAndLowHostRates() {
    // Feed a burst then 2.5 s of silence through Churech (covering the ~1.4 s window
    // where a 10 Hz DC blocker decays toward float denormals): preDelay and output
    // must never contain subnormal samples.
    auto ch = std::make_unique<Churech>();
    ch->Prepare(48000);
    Churech::Controls c = Wet();
    c.type = Churech::kChapel;
    c.preDelayMs = 200.0;
    c.decay = 0.5;
    ch->Set(c);
    const int block = 64;
    std::vector<float> zero(block, 0.0f), burst(block), ol(block), orr(block);
    std::uint32_t rng = 12345;
    for (int b = 0; b < 150; ++b) {
        for (int i = 0; i < block; ++i) burst[static_cast<std::size_t>(i)] = 0.25f * NextNoise(rng);
        ch->Process(burst.data(), burst.data(), ol.data(), orr.data(), block);
    }
    bool anySubnormal = false;
    for (int b = 0; b < 1875; ++b) {
        ch->Process(zero.data(), zero.data(), ol.data(), orr.data(), block);
        if (ch->PreDelayHasSubnormals()) anySubnormal = true;
        for (int i = 0; i < block; ++i)
            if (IsSubnormal(ol[static_cast<std::size_t>(i)]) || IsSubnormal(orr[static_cast<std::size_t>(i)])) anySubnormal = true;
    }
    Expect(!anySubnormal, "DcBlockerNoSubnormals", "pre-delay and output stay free of float denormals after burst", anySubnormal ? 1.0 : 0.0);

    // Sub-44.1 kHz hosts (22050 and 32000 Hz) resample cleanly at their true host rate.
    const double refRms = Play(Wet(), Tone, 1.5, 48000).Rms(0.2, 1.5);
    for (int sr : { 22050, 32000 }) {
        auto lowCh = std::make_unique<Churech>();
        lowCh->Prepare(sr);
        const int expectedLatency = static_cast<int>(64.0 * static_cast<double>(sr) / 48000.0 + 0.5);
        Expect(lowCh->Rate() == sr && lowCh->ChurchLateSamples() == expectedLatency, "LowHostRates",
               "Churech reports true rate and resampler latency below 44.1 kHz", lowCh->ChurchLateSamples());
        const double lowRms = Play(Wet(), Tone, 1.5, sr).Rms(0.2, 1.5);
        const double diffDb = Db(lowRms / (refRms + 1.0e-30));
        Expect(Abs(diffDb) < 1.0, "LowHostRates", "wet 220 Hz tone RMS matches 48 kHz within 1 dB", diffDb);
    }
}

void PreDelayQueuedRetarget() {
    // Retargeting preDelay mid-crossfade (0 -> 60 ms, then 60 -> 150 ms 20 ms
    // later while the 50 ms fade is still active) must stay finite and smooth,
    // and then arrive cleanly at the final 150 ms delay without resetting.
    constexpr int rate = 48000;
    constexpr int block = 64;

    // 1. Smoothness and finiteness on a steady tone across the queued fade.
    {
        auto ch = std::make_unique<Churech>();
        ch->Prepare(rate);
        Churech::Controls c = Wet();
        c.preDelayMs = 0.0;
        ch->Set(c);
        Take take;
        take.rate = rate;
        const std::size_t frames = static_cast<std::size_t>(0.40 * rate);
        take.left.resize(frames);
        take.right.resize(frames);
        std::vector<float> in(block);
        bool allFinite = true;
        bool retarget1 = false, retarget2 = false;
        for (std::size_t i = 0; i < frames; i += block) {
            if (!retarget1 && i >= static_cast<std::size_t>(0.20 * rate)) {
                c.preDelayMs = 60.0;
                ch->Set(c);
                retarget1 = true;
            }
            if (!retarget2 && i >= static_cast<std::size_t>(0.22 * rate)) {
                c.preDelayMs = 150.0;
                ch->Set(c);
                retarget2 = true;
            }
            const std::size_t n = Min<std::size_t>(block, frames - i);
            for (std::size_t k = 0; k < n; ++k) in[k] = Tone(i + k, rate);
            ch->Process(in.data(), in.data(), take.left.data() + i, take.right.data() + i, static_cast<int>(n));
            for (std::size_t k = 0; k < n; ++k) {
                if (!IsFinite(take.left[i + k]) || !IsFinite(take.right[i + k])) allFinite = false;
            }
        }
        const double baselineJump = take.Jump(0.15, 0.20);
        const double fadeJump = take.Jump(0.20, 0.36);
        Expect(allFinite && fadeJump < 2.0 * baselineJump, "PreDelayQueuedRetarget",
               "mid-fade pre-delay retarget stays finite and click-free", fadeJump / (baselineJump + 1.0e-12));
    }

    // 2. Arrival at final 150 ms delay without resting or Reset() in between.
    {
        auto ch = std::make_unique<Churech>();
        ch->Prepare(rate);
        Churech::Controls c = Wet();
        c.preDelayMs = 0.0;
        ch->Set(c);
        Take take;
        take.rate = rate;
        const std::size_t frames = static_cast<std::size_t>(0.45 * rate);
        const std::size_t clickAt = static_cast<std::size_t>(0.16 * rate);
        take.left.resize(frames);
        take.right.resize(frames);
        std::vector<float> in(block);
        bool retarget1 = false, retarget2 = false;
        for (std::size_t i = 0; i < frames; i += block) {
            if (!retarget1 && i >= static_cast<std::size_t>(0.01 * rate)) {
                c.preDelayMs = 60.0;
                ch->Set(c);
                retarget1 = true;
            }
            if (!retarget2 && i >= static_cast<std::size_t>(0.03 * rate)) {
                c.preDelayMs = 150.0;
                ch->Set(c);
                retarget2 = true;
            }
            const std::size_t n = Min<std::size_t>(block, frames - i);
            for (std::size_t k = 0; k < n; ++k) {
                const std::size_t idx = i + k;
                in[k] = (idx == clickAt) ? 1.0f : 1.0e-4f * static_cast<float>(std::sin(kTwoPi * 220.0 * static_cast<double>(idx) / rate));
            }
            ch->Process(in.data(), in.data(), take.left.data() + i, take.right.data() + i, static_cast<int>(n));
        }
        const double beforeFinal = take.Peak(0.16, 0.305);
        const double atFinal = take.Peak(0.31, 0.40);
        Expect(beforeFinal < 1.0e-3 && atFinal > 0.02, "PreDelayQueuedRetarget",
               "queued retarget arrives at final 150 ms delay rather than 0 or 60 ms", atFinal);
    }
}

void CutsButterworthAndModulationStability() {
    // 1. Direct Butterworth LP/HP response check on LyapunovSvf<float> at 48 kHz:
    //    -3.01 dB at fc, ~ -12.04 dB an octave into the stopband (bilinear prewarped).
    constexpr double sr = 48000.0;
    constexpr double qButterworth = 0.70710678118654752440;
    auto measureSteadyDb = [](protocodus::dsp::filters::TptSvfMode mode, double fc, double freq) {
        protocodus::dsp::filters::LyapunovSvf<float> f;
        f.Prepare(sr);
        f.SetParameters(mode, fc, qButterworth);
        const int settle = 4800;
        const int measure = 4800;
        double sumSq = 0.0;
        for (int i = 0; i < settle + measure; ++i) {
            const float x = static_cast<float>(std::sin(kTwoPi * freq * static_cast<double>(i) / sr));
            const float y = f.Process(x);
            if (i >= settle) sumSq += static_cast<double>(y) * y;
        }
        return 10.0 * std::log10((sumSq / measure) / 0.5 + 1.0e-30);
    };

    const double hpAtFc = measureSteadyDb(protocodus::dsp::filters::TptSvfMode::HighPass, 500.0, 500.0);
    const double hpOctBelow = measureSteadyDb(protocodus::dsp::filters::TptSvfMode::HighPass, 500.0, 250.0);
    const double lpAtFc = measureSteadyDb(protocodus::dsp::filters::TptSvfMode::LowPass, 2000.0, 2000.0);
    const double lpOctAbove = measureSteadyDb(protocodus::dsp::filters::TptSvfMode::LowPass, 2000.0, 4000.0);
    Expect(Abs(hpAtFc + 3.0103) < 0.05, "CutsButterworth", "LyapunovSvf HP -3.01 dB at 500 Hz corner", hpAtFc);
    Expect(Abs(hpOctBelow + 12.29) < 0.15, "CutsButterworth", "LyapunovSvf HP ~ -12.3 dB at 250 Hz (1 oct below)", hpOctBelow);
    Expect(Abs(lpAtFc + 3.0103) < 0.05, "CutsButterworth", "LyapunovSvf LP -3.01 dB at 2000 Hz corner", lpAtFc);
    Expect(Abs(lpOctAbove + 12.66) < 0.15, "CutsButterworth", "LyapunovSvf LP ~ -12.7 dB at 4000 Hz (1 oct above)", lpOctAbove);

    // 2. Rapid cutoff modulation through Churech stays finite and returns to exact silence after Clear().
    auto chA = std::make_unique<Churech>();
    auto chB = std::make_unique<Churech>();
    chA->Prepare(48000);
    chB->Prepare(48000);
    Churech::Controls c = Wet();
    c.type = Churech::kChapel;
    c.lowCutHz = 400.0;
    c.highCutHz = 3000.0;
    chA->Set(c);
    chB->Set(c);

    std::vector<float> in(64), outL(64), outR(64), outL2(64), outR2(64);
    bool allFinite = true;
    for (int b = 0; b < 60; ++b) {
        c.lowCutHz = (b % 2 == 0) ? 80.0 : 950.0;
        c.highCutHz = (b % 2 == 0) ? 1200.0 : 12000.0;
        chA->Set(c);
        for (int i = 0; i < 64; ++i)
            in[static_cast<std::size_t>(i)] = 0.35f * static_cast<float>(std::sin(kTwoPi * 330.0 * static_cast<double>(b * 64 + i) / 48000.0));
        chA->Process(in.data(), in.data(), outL.data(), outR.data(), 64);
        for (int i = 0; i < 64; ++i)
            if (!IsFinite(outL[static_cast<std::size_t>(i)]) || !IsFinite(outR[static_cast<std::size_t>(i)])) allFinite = false;
    }
    Expect(allFinite, "CutsModulation", "rapidly modulated low/high cut remains finite", allFinite ? 1.0 : 0.0);

    // 3. Clear() resets cut filter states identically to a freshly prepared instance.
    c.lowCutHz = 400.0;
    c.highCutHz = 3000.0;
    chA->Set(c);
    chA->Clear();
    chB->Set(c);
    for (int i = 0; i < 64; ++i) in[static_cast<std::size_t>(i)] = Tone(static_cast<std::size_t>(i), 48000);
    chA->Process(in.data(), in.data(), outL.data(), outR.data(), 64);
    chB->Process(in.data(), in.data(), outL2.data(), outR2.data(), 64);
    double maxDiff = 0.0;
    for (int i = 0; i < 64; ++i) {
        maxDiff = Max(maxDiff, static_cast<double>(Abs(outL[static_cast<std::size_t>(i)] - outL2[static_cast<std::size_t>(i)])));
        maxDiff = Max(maxDiff, static_cast<double>(Abs(outR[static_cast<std::size_t>(i)] - outR2[static_cast<std::size_t>(i)])));
    }
    Expect(maxDiff == 0.0, "CutsReset", "Clear() with active cuts matches fresh Churech bit-for-bit", maxDiff);
}

} // namespace

int main() {
    SilenceStaysSilent();
    DryIsTheSound();
    LargerRingsLonger();
    DistanceLowersTheSound();
    DuckDrawsTheChurchDown();
    CutsTakeWhatTheyCut();
    ChangesDoNotClick();
    BlocksAndRates();
    TrueStereoPreservesImage();
    EarlyReflectionsAreWideAndDense();
    LoftAndSeat();
    FreezeSidechainSafetyAndMemory();
    MonoCombFree();
    LiveLoftUpdatesGeometry();
    DistinctBuildingFdnSizes();
    NoCathedralReflectionPileup();
    DryPathPureAtZeroMix();
    SeatMonoSafeAndFastGlide();
    LivingFreezeAndIdleSleep();
    CvDirtyFlagMatchesFreshSet();
    StereoLinkedLimiterPreservesBalance();
    BrightTrebleRelaxesAirCap();
    WideModulationDepthAtFull();
    FreezeArmedOnSilenceCapturesChord();
    FreezeTypeSwitchStaysSteady();
    DcOffsetBlockedInFreeze();
    GoldenRatioCruciformAndEastChoir();
    DcBlockerNoSubnormalsAndLowHostRates();
    PreDelayQueuedRetarget();
    CutsButterworthAndModulationStability();
    std::printf("%s: %d failure(s)\n", failures == 0 ? "CHURECH_PASS" : "CHURECH_FAIL", failures);
    return failures == 0 ? 0 : 1;
}
