#include "Mu50Effects.h"

namespace Mu50Fx
{
namespace
{
    constexpr float twoPi = juce::MathConstants<float>::twoPi;

    float softClip (float x) noexcept { return std::tanh (x); }
}

//==============================================================================
bool Reverb::setType (int msb, int lsb)
{
    juce::Reverb::Parameters p;
    p.wetLevel = 0.42f;
    p.dryLevel = 0.0f;
    p.width = 1.0f;
    p.freezeMode = 0.0f;
    float pre = 0.02f;

    switch (msb)
    {
        case 0x01: p.roomSize = lsb == 0 ? 0.82f : 0.88f; p.damping = 0.45f; pre = 0.025f; break; // Hall1/2
        case 0x02:                                                                                // Room1/2/3
            p.roomSize = lsb == 0 ? 0.55f : lsb == 1 ? 0.65f : 0.45f;
            p.damping = lsb == 2 ? 0.65f : 0.50f;
            pre = 0.008f;
            break;
        case 0x03: p.roomSize = lsb == 0 ? 0.74f : 0.78f; p.damping = 0.30f; pre = 0.015f; break; // Stage1/2
        case 0x04: p.roomSize = 0.70f; p.damping = 0.12f; pre = 0.0f; p.wetLevel = 0.26f; break; // Plate
        case 0x10: p.roomSize = 0.60f; p.damping = 0.20f; pre = 0.01f; break;                    // White Room
        case 0x11: p.roomSize = 0.94f; p.damping = 0.55f; pre = 0.05f; p.width = 0.6f; break;    // Tunnel
        case 0x13: p.roomSize = 0.62f; p.damping = 0.75f; pre = 0.02f; break;                    // Basement
        case 0x09: p.roomSize = 0.30f; p.damping = 0.40f; pre = 0.0f; break;                     // ER1/2 (variation)
        case 0x0A:
        case 0x0B: p.roomSize = 0.35f; p.damping = 0.30f; pre = 0.0f; p.wetLevel = 0.4f; break;  // gate reverbs
        default:
            if (msb == 0x00)
                return false;

            p.roomSize = 0.8f; p.damping = 0.45f;
            break;
    }

    reverb.setParameters (p);
    typeParams = p;
    preDelay = juce::jmax (1.0f, pre * sr);
    return true;
}

void Reverb::setParams (float timeRatio, float diffusion, float initialDelayMs, float hpfHz, float lpfHz) noexcept
{
    auto p = typeParams;
    // Freeverb's room size is roughly logarithmic in decay time.
    p.roomSize = juce::jlimit (0.05f, 0.98f, typeParams.roomSize + 0.17f * std::log2 (juce::jmax (0.01f, timeRatio)));
    p.width = juce::jlimit (0.0f, 1.0f, 0.4f + 0.6f * diffusion) * typeParams.width;
    reverb.setParameters (p);

    preDelay = juce::jlimit (1.0f, 0.099f * sr, initialDelayMs * 0.001f * sr);
    hpCoef = hpfHz > 0.0f ? std::exp (-twoPi * hpfHz / sr) : 0.0f;
    lpCoef = lpfHz > 0.0f ? 1.0f - std::exp (-twoPi * lpfHz / sr) : 1.0f;
}

void Reverb::process (float* left, float* right, int n) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        float io[2] = { left[i], right[i] };

        for (int ch = 0; ch < 2; ++ch)
        {
            // XG reverb HPF / LPF on the signal going into the reverb
            if (hpCoef > 0.0f)
            {
                const float y = hpCoef * (hpState[ch] + io[ch] - hpPrev[ch]);
                hpPrev[ch] = io[ch];
                hpState[ch] = y;
                io[ch] = y;
            }

            if (lpCoef < 1.0f)
                io[ch] = (lpState[ch] += lpCoef * (io[ch] - lpState[ch]));
        }

        preDelayL.push (io[0]);
        preDelayR.push (io[1]);
        left[i]  = preDelayL.read (preDelay);
        right[i] = preDelayR.read (preDelay);
    }

    reverb.processStereo (left, right, n);
}

//==============================================================================
void Modulation::setKind (Kind k, int variant)
{
    switch (k)
    {
        case Kind::chorus:
            voices = 1; feedback = 0.0f;
            rate = variant == 0 ? 0.55f : variant == 1 ? 0.80f : 0.35f;
            baseMs = 13.0f; depthMs = variant == 2 ? 4.5f : 3.0f;
            break;

        case Kind::celeste:
            voices = 3; feedback = 0.0f;
            rate = variant == 0 ? 0.30f : variant == 1 ? 0.45f : 0.22f;
            baseMs = 9.0f; depthMs = 2.0f;
            break;

        case Kind::flanger:
            voices = 1; feedback = variant == 0 ? 0.55f : 0.72f;
            rate = variant == 0 ? 0.20f : 0.12f;
            baseMs = 2.2f; depthMs = 1.8f;
            break;

        case Kind::symphonic:
            voices = 3; feedback = 0.0f; rate = 0.6f; baseMs = 16.0f; depthMs = 5.0f;
            break;
    }
}

void Modulation::setParams (float rateHz, float depthMilliseconds, float feedbackAmount, float offsetMs) noexcept
{
    rate = juce::jlimit (0.0f, 40.0f, rateHz);
    depthMs = juce::jlimit (0.0f, 20.0f, depthMilliseconds);
    feedback = juce::jlimit (-0.95f, 0.95f, feedbackAmount);
    baseMs = juce::jlimit (0.3f, 35.0f, offsetMs);
}

void Modulation::process (float* left, float* right, int n) noexcept
{
    const float inc = rate / sr;
    const float base = baseMs * 0.001f * sr, depth = depthMs * 0.001f * sr;

    for (int i = 0; i < n; ++i)
    {
        dl.push (left[i] + fbL * feedback);
        dr.push (right[i] + fbR * feedback);

        float l = 0.0f, r = 0.0f;

        for (int v = 0; v < voices; ++v)
        {
            const float ph = phase + (float) v / (float) voices;
            const float modL = std::sin (twoPi * ph);
            const float modR = std::sin (twoPi * (ph + 0.25f)); // 90 degrees apart: wide stereo
            l += dl.read (base + depth * (0.5f + 0.5f * modL));
            r += dr.read (base + depth * (0.5f + 0.5f * modR));
        }

        l /= (float) voices;
        r /= (float) voices;
        fbL = l; fbR = r;
        left[i] = l;
        right[i] = r;

        phase += inc;
        if (phase >= 1.0f) phase -= 1.0f;
    }
}

//==============================================================================
void Variation::prepare (double sampleRate, int maxBlock)
{
    sr = (float) sampleRate;
    reverb.prepare (sampleRate);
    modulation.prepare (sampleRate);
    dl.prepare ((int) (sampleRate * 1.6));
    dr.prepare ((int) (sampleRate * 1.6));
    scratchL.assign ((size_t) juce::jmax (1, maxBlock), 0.0f);
    scratchR.assign ((size_t) juce::jmax (1, maxBlock), 0.0f);
    dryL.assign ((size_t) juce::jmax (1, maxBlock), 0.0f);
    dryR.assign ((size_t) juce::jmax (1, maxBlock), 0.0f);
}

void Variation::reset()
{
    reverb.reset();
    modulation.reset();
    dl.clear(); dr.clear();
    fbL = fbR = 0.0f;
    lfo = 0.0f;
    for (auto& s : apState) s = { 0.0f, 0.0f };
    toneState[0] = toneState[1] = 0.0f;
    svfLow[0] = svfLow[1] = svfBand[0] = svfBand[1] = 0.0f;
}

bool Variation::setType (int msb, int lsb)
{
    reset();
    typeMsb = msb;
    wet = 1.0f; lfoDepth = 1.0f; outGain = 1.0f; wahOffset = 0.0f; wahQ = 0.16f; eqActive = false;

    switch (msb)
    {
        case 0x00: algo = Algo::none; return false;
        case 0x40: algo = Algo::thru; return true;

        case 0x01: case 0x02: case 0x03: case 0x04: case 0x09: case 0x0A: case 0x0B:
        case 0x10: case 0x11: case 0x13:
            algo = Algo::reverb;
            reverb.setType (msb, lsb);
            return true;

        case 0x05: algo = Algo::delay;      delayL = 0.25f; delayC = 0.50f; delayR = 0.375f; delayFb = 0.30f; return true; // Delay L,C,R
        case 0x06: algo = Algo::delay;      delayL = 0.25f; delayC = 0.0f;  delayR = 0.375f; delayFb = 0.35f; return true; // Delay L,R
        case 0x07: algo = Algo::echo;       delayL = 0.40f; delayR = 0.42f; delayFb = delayFbR = 0.45f; return true;
        case 0x08: algo = Algo::crossDelay; delayL = 0.30f; delayR = 0.45f; delayFb = 0.45f; return true;
        case 0x14: algo = Algo::echo;       delayL = lsb == 0 ? 0.22f : lsb == 1 ? 0.15f : 0.30f;
                                            delayR = delayL * 1.04f; delayFb = delayFbR = 0.5f; return true; // Karaoke 1-3

        case 0x41: algo = Algo::modulation; modulation.setKind (Modulation::Kind::chorus,  lsb); return true;
        case 0x42: algo = Algo::modulation; modulation.setKind (Modulation::Kind::celeste, lsb); return true;
        case 0x43: algo = Algo::modulation; modulation.setKind (Modulation::Kind::flanger, lsb); return true;
        case 0x44: algo = Algo::modulation; modulation.setKind (Modulation::Kind::symphonic, 0); return true;

        case 0x45: algo = Algo::rotary;  lfoRate = 6.2f; modulation.setKind (Modulation::Kind::chorus, 1); return true;
        case 0x46: algo = Algo::tremolo; lfoRate = 5.0f; return true;
        case 0x47: algo = Algo::autoPan; lfoRate = 1.2f; return true;
        case 0x48: algo = Algo::phaser;  lfoRate = 0.4f; return true;
        case 0x49: algo = Algo::distortion; drive = 12.0f; return true;
        case 0x4A: algo = Algo::distortion; drive = 4.0f;  return true;
        case 0x4B: algo = Algo::distortion; drive = 2.5f;  return true;
        case 0x4C: case 0x4D: algo = Algo::eq; return true; // flat at default settings
        case 0x4E: algo = Algo::autoWah; lfoRate = 1.6f; return true;

        default:   algo = Algo::thru; return true;
    }
}

// The XG parameters of the current variation type (see Mu50EffectParams.h
// for what each number means for each type).
void Variation::setParams (const int* v) noexcept
{
    auto signed64 = [] (int x) { return (float) (x - 64) / 64.0f; };
    auto lfoHz = [] (int x) { x = juce::jlimit (0, 127, x); return x <= 64 ? 0.04f * (float) x : 2.56f * std::pow (39.7f / 2.56f, (float) (x - 64) / 63.0f); };
    auto ms = [] (int x) { return juce::jlimit (0.0001f, 1.5f, (float) x / 10000.0f); }; // 0.1 ms units -> s

    // Parameter 10 is Dry/Wet for most types (insertion use).
    wet = juce::jlimit (0.0f, 1.0f, (float) (v[9] - 1) / 126.0f);

    switch (typeMsb)
    {
        case 0x05: delayL = ms (v[0]); delayR = ms (v[1]); delayC = ms (v[2]); delayFb = 0.9f * signed64 (v[4]); break;
        case 0x06: delayL = ms (v[0]); delayR = ms (v[1]); delayC = 0.0f;      delayFb = 0.9f * signed64 (v[4]); break;
        case 0x07: delayL = ms (v[0]); delayFb = 0.9f * signed64 (v[1]); delayR = ms (v[2]); delayFbR = 0.9f * signed64 (v[3]); break;
        case 0x08: delayL = ms (v[0]); delayR = ms (v[1]); delayFb = 0.9f * signed64 (v[2]); break;
        case 0x14: delayL = juce::jmax (0.0001f, 0.003f * (float) v[0]); delayR = delayL * 1.04f;
                   delayFb = delayFbR = 0.9f * signed64 (v[1]); break;
        case 0x45: case 0x46: case 0x47: case 0x48:
            lfoRate = lfoHz (v[0]);
            lfoDepth = (float) v[1] / (typeMsb == 0x47 ? 127.0f : 64.0f);
            break;
        case 0x49: case 0x4A:
            drive = 1.0f + 15.0f * (float) v[0] / 127.0f;
            outGain = (float) v[4] / 64.0f;
            break;
        case 0x4B:
            drive = 1.0f + 15.0f * (float) v[0] / 127.0f;
            outGain = (float) v[3] / 64.0f;
            break;
        case 0x4C: case 0x4D:
        {
            const float lowDb  = (float) (juce::jlimit (52, 76, typeMsb == 0x4C ? v[0] : v[1]) - 64);
            const float midDb  = typeMsb == 0x4C ? (float) (juce::jlimit (52, 76, v[2]) - 64) : 0.0f;
            const float highDb = (float) (juce::jlimit (52, 76, typeMsb == 0x4C ? v[4] : v[3]) - 64);
            eqActive = std::abs (lowDb) + std::abs (midDb) + std::abs (highDb) > 0.0f;

            for (int ch = 0; ch < 2; ++ch)
            {
                eqLow[ch].setCoefficients (juce::IIRCoefficients::makeLowShelf (sr, 200.0, 0.7, juce::Decibels::decibelsToGain (lowDb)));
                eqMid[ch].setCoefficients (juce::IIRCoefficients::makePeakFilter (sr, 1000.0, 0.9, juce::Decibels::decibelsToGain (midDb)));
                eqHigh[ch].setCoefficients (juce::IIRCoefficients::makeHighShelf (sr, 4000.0, 0.7, juce::Decibels::decibelsToGain (highDb)));
            }
            break;
        }
        case 0x4E:
            lfoRate = lfoHz (v[0]);
            lfoDepth = (float) v[1] / 64.0f;
            wahOffset = signed64 (v[2]);
            wahQ = juce::jlimit (0.05f, 0.6f, 0.16f * std::pow (2.0f, -signed64 (v[3]) * 1.5f));
            break;
        default: break;
    }

    // Reverb and chorus types: the engine sets them through getReverb() / getModulation().
}

void Variation::processDelay (float* l, float* r, int n, bool wetOnly) noexcept
{
    const float tL = juce::jmax (1.0f, delayL * sr), tR = juce::jmax (1.0f, delayR * sr), tC = delayC * sr;

    for (int i = 0; i < n; ++i)
    {
        const float inL = l[i], inR = r[i];
        float outL = dl.read (tL), outR = dr.read (tR);

        switch (algo)
        {
            case Algo::crossDelay:
                dl.push (inL + outR * delayFb);
                dr.push (inR + outL * delayFb);
                break;

            case Algo::delay:
            {
                // centre tap: fed back into both lines
                const float c = tC > 1.0f ? 0.5f * (dl.read (tC) + dr.read (tC)) : 0.0f;
                dl.push (inL + c * delayFb);
                dr.push (inR + c * delayFb);
                outL += 0.6f * c;
                outR += 0.6f * c;
                break;
            }

            default: // echo
                dl.push (inL + outL * delayFb);
                dr.push (inR + outR * (algo == Algo::echo ? delayFbR : delayFb));
                break;
        }

        l[i] = wetOnly ? outL : inL + 0.5f * outL;
        r[i] = wetOnly ? outR : inR + 0.5f * outR;
    }
}

void Variation::process (float* l, float* r, int n, bool wetOnly) noexcept
{
    n = juce::jmin (n, (int) scratchL.size());

    // Insertion: Dry/Wet blends the part's own sound back in.
    const bool blend = ! wetOnly && wet < 1.0f && algo != Algo::none;

    if (blend)
    {
        juce::FloatVectorOperations::copy (dryL.data(), l, n);
        juce::FloatVectorOperations::copy (dryR.data(), r, n);
    }

    processAlgo (l, r, n, wetOnly);

    if (blend)
        for (int i = 0; i < n; ++i)
        {
            l[i] = dryL[(size_t) i] + wet * (l[i] - dryL[(size_t) i]);
            r[i] = dryR[(size_t) i] + wet * (r[i] - dryR[(size_t) i]);
        }
}

void Variation::processAlgo (float* l, float* r, int n, bool wetOnly) noexcept
{
    const float inc = lfoRate / sr;

    switch (algo)
    {
        case Algo::none:
            if (wetOnly)
            {
                juce::FloatVectorOperations::clear (l, n);
                juce::FloatVectorOperations::clear (r, n);
            }
            return;

        case Algo::thru:
            return;

        case Algo::eq:
            if (eqActive)
            {
                for (auto* f : { eqLow, eqMid, eqHigh })
                {
                    f[0].processSamples (l, n);
                    f[1].processSamples (r, n);
                }
            }
            return;

        case Algo::reverb:
        case Algo::modulation:
            if (wetOnly)
            {
                if (algo == Algo::reverb) reverb.process (l, r, n); else modulation.process (l, r, n);
                return;
            }

            juce::FloatVectorOperations::copy (scratchL.data(), l, n);
            juce::FloatVectorOperations::copy (scratchR.data(), r, n);

            if (algo == Algo::reverb) reverb.process (scratchL.data(), scratchR.data(), n);
            else modulation.process (scratchL.data(), scratchR.data(), n);

            for (int i = 0; i < n; ++i)
            {
                l[i] = 0.7f * l[i] + scratchL[(size_t) i];
                r[i] = 0.7f * r[i] + scratchR[(size_t) i];
            }
            return;

        case Algo::delay:
        case Algo::echo:
        case Algo::crossDelay:
            processDelay (l, r, n, wetOnly);
            return;

        case Algo::rotary:
        {
            // Leslie-like: chorus-ish pitch wobble plus fast amplitude/pan swirl.
            juce::FloatVectorOperations::copy (scratchL.data(), l, n);
            juce::FloatVectorOperations::copy (scratchR.data(), r, n);
            modulation.process (scratchL.data(), scratchR.data(), n);

            for (int i = 0; i < n; ++i)
            {
                const float s = std::sin (twoPi * lfo);
                const float d = 0.25f * lfoDepth;
                const float gL = 1.0f - d + d * s, gR = 1.0f - d - d * s;
                const float mono = 0.5f * (scratchL[(size_t) i] + scratchR[(size_t) i]);
                l[i] = mono * gL;
                r[i] = mono * gR;
                lfo += inc; if (lfo >= 1.0f) lfo -= 1.0f;
            }
            return;
        }

        case Algo::tremolo:
            for (int i = 0; i < n; ++i)
            {
                const float d = juce::jlimit (0.0f, 1.0f, 0.4f * lfoDepth);
                const float g = 1.0f - d + d * std::sin (twoPi * lfo);
                l[i] *= g; r[i] *= g;
                lfo += inc; if (lfo >= 1.0f) lfo -= 1.0f;
            }
            return;

        case Algo::autoPan:
            for (int i = 0; i < n; ++i)
            {
                const float p = 0.5f + 0.5f * juce::jlimit (0.0f, 1.0f, lfoDepth) * std::sin (twoPi * lfo);
                const float mono = 0.5f * (l[i] + r[i]);
                l[i] = mono * std::sqrt (1.0f - p) * 1.41f;
                r[i] = mono * std::sqrt (p) * 1.41f;
                lfo += inc; if (lfo >= 1.0f) lfo -= 1.0f;
            }
            return;

        case Algo::phaser:
            for (int i = 0; i < n; ++i)
            {
                // sweep of first-order all-pass stages, mixed with the dry sound
                const float sweep = 0.5f + 0.5f * juce::jlimit (0.0f, 2.0f, lfoDepth) * std::sin (twoPi * lfo);
                const float fc = juce::jlimit (60.0f, 8000.0f, 300.0f + 2500.0f * sweep * sweep);
                const float t = std::tan (juce::MathConstants<float>::pi * fc / sr);
                const float a = (t - 1.0f) / (t + 1.0f);
                float io[2] = { l[i], r[i] };

                for (int ch = 0; ch < 2; ++ch)
                {
                    float x = io[ch];

                    for (auto& st : apState)
                    {
                        const float y = a * x + st[(size_t) ch];
                        st[(size_t) ch] = x - a * y;
                        x = y;
                    }

                    io[ch] = 0.5f * (io[ch] + x);
                }

                l[i] = io[0] * 1.4f; r[i] = io[1] * 1.4f;
                lfo += inc; if (lfo >= 1.0f) lfo -= 1.0f;
            }
            return;

        case Algo::distortion:
        {
            const float out = 1.5f / drive * outGain; // small signals: about +3 dB, peaks squashed
            const float lp = 1.0f - std::exp (-twoPi * 4500.0f / sr);

            for (int i = 0; i < n; ++i)
            {
                float x[2] = { l[i], r[i] };

                for (int ch = 0; ch < 2; ++ch)
                {
                    const float y = softClip (x[ch] * drive) * out;
                    toneState[ch] += lp * (y - toneState[ch]); // takes the fizz off
                    x[ch] = toneState[ch];
                }

                l[i] = x[0]; r[i] = x[1];
            }
            return;
        }

        case Algo::autoWah:
            for (int i = 0; i < n; ++i)
            {
                const float sweep = 0.5f + 0.5f * juce::jlimit (0.0f, 2.0f, lfoDepth) * std::sin (twoPi * lfo);
                const float fc = juce::jlimit (80.0f, 6000.0f, (350.0f + 1800.0f * sweep) * std::pow (2.0f, 2.0f * wahOffset));
                const float f = 2.0f * std::sin (juce::MathConstants<float>::pi * juce::jmin (fc, sr * 0.2f) / sr);
                const float q = wahQ;  // narrow peak: a clearly audible "wah"
                float io[2] = { l[i], r[i] };

                for (int ch = 0; ch < 2; ++ch)
                {
                    const float high = io[ch] - svfLow[ch] - q * svfBand[ch];
                    svfBand[ch] += f * high;
                    svfLow[ch] += f * svfBand[ch];
                    io[ch] = 0.15f * io[ch] + 1.3f * svfBand[ch];
                }

                l[i] = io[0]; r[i] = io[1];
                lfo += inc; if (lfo >= 1.0f) lfo -= 1.0f;
            }
            return;
    }
}
}
