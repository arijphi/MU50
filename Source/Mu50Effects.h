#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <vector>

// The MU50's three effect blocks: Reverb, Chorus and Variation.
//
// These are approximations: they follow the XG effect types (a hall sounds
// like a hall, a flanger like a flanger...) without trying to copy Yamaha's
// algorithms. Everything is allocated in prepare(); process() runs on the
// audio thread and never allocates.
namespace Mu50Fx
{
    //==========================================================================
    // A delay line with fractional (interpolated) reading.
    class DelayLine
    {
    public:
        void prepare (int maxSamples)
        {
            buffer.assign ((size_t) juce::nextPowerOfTwo (juce::jmax (4, maxSamples + 2)), 0.0f);
            mask = (int) buffer.size() - 1;
            write = 0;
        }

        void clear() { std::fill (buffer.begin(), buffer.end(), 0.0f); }

        void push (float x) noexcept
        {
            buffer[(size_t) write] = x;
            write = (write + 1) & mask;
        }

        // delay in samples (>= 1), linear interpolation
        float read (float delay) const noexcept
        {
            const float pos = (float) write - delay;
            const int i0 = (int) std::floor (pos);
            const float frac = pos - (float) i0;
            const float a = buffer[(size_t) (i0 & mask)];
            const float b = buffer[(size_t) ((i0 + 1) & mask)];
            return a + (b - a) * frac;
        }

    private:
        std::vector<float> buffer;
        int mask = 0, write = 0;
    };

    //==========================================================================
    // Reverb types (Hall, Room, Stage, Plate...) on top of JUCE's Freeverb.
    class Reverb
    {
    public:
        void prepare (double sampleRate)
        {
            reverb.setSampleRate (sampleRate);
            preDelayL.prepare ((int) (sampleRate * 0.1));
            preDelayR.prepare ((int) (sampleRate * 0.1));
            sr = (float) sampleRate;
        }

        void reset() { reverb.reset(); preDelayL.clear(); preDelayR.clear(); }

        // msb/lsb: XG reverb type. Returns false for "no effect".
        bool setType (int msb, int lsb);

        // The XG reverb parameters: time (as a ratio of the type's own time),
        // diffusion 0..1, initial delay in ms, high-pass and low-pass in Hz (0 = Thru).
        void setParams (float timeRatio, float diffusion, float initialDelayMs, float hpfHz, float lpfHz) noexcept;

        // Wet signal only.
        void process (float* left, float* right, int n) noexcept;

    private:
        juce::Reverb reverb;
        juce::Reverb::Parameters typeParams;
        DelayLine preDelayL, preDelayR;
        float preDelay = 0.0f, sr = 44100.0f;
        float hpCoef = 0.0f, lpCoef = 1.0f, hpState[2] {}, hpPrev[2] {}, lpState[2] {};
    };

    //==========================================================================
    // Chorus / Celeste / Flanger / Symphonic: modulated short delays.
    class Modulation
    {
    public:
        void prepare (double sampleRate)
        {
            sr = (float) sampleRate;
            dl.prepare ((int) (sampleRate * 0.06));
            dr.prepare ((int) (sampleRate * 0.06));
        }

        void reset() { dl.clear(); dr.clear(); phase = 0.0f; fbL = fbR = 0.0f; }

        enum class Kind { chorus, celeste, flanger, symphonic };
        void setKind (Kind k, int variant);

        // The XG chorus parameters: LFO speed (Hz), depth (ms), feedback (-1..1), delay offset (ms).
        void setParams (float rateHz, float depthMilliseconds, float feedbackAmount, float offsetMs) noexcept;

        // Wet signal only.
        void process (float* left, float* right, int n) noexcept;

    private:
        DelayLine dl, dr;
        float sr = 44100.0f, phase = 0.0f, rate = 0.5f, baseMs = 12.0f, depthMs = 3.0f, feedback = 0.0f;
        float fbL = 0.0f, fbR = 0.0f;
        int voices = 1;
    };

    //==========================================================================
    // The Variation block: any XG variation type, as a system effect (send /
    // return) or an insertion effect on one part.
    class Variation
    {
    public:
        void prepare (double sampleRate, int maxBlock);
        void reset();

        // Returns false for "no effect".
        bool setType (int msb, int lsb);

        // The 16 XG variation parameters of the current type (raw values;
        // parameters 1-10 already combined from their two bytes).
        void setParams (const int* values) noexcept;

        // In place. As a system effect (wetOnly) the output is the effect alone;
        // as an insertion it is the part's processed sound.
        void process (float* left, float* right, int n, bool wetOnly) noexcept;

    private:
        enum class Algo { none, thru, reverb, delay, crossDelay, echo, modulation, rotary, tremolo,
                          autoPan, phaser, distortion, eq, autoWah };

        void processDelay (float* l, float* r, int n, bool wetOnly) noexcept;
        void processAlgo (float* l, float* r, int n, bool wetOnly) noexcept;
    public:
        Reverb& getReverb() noexcept { return reverb; }
        Modulation& getModulation() noexcept { return modulation; }
    private:

        Algo algo = Algo::none;
        float sr = 44100.0f;

        Reverb reverb;
        Modulation modulation;
        DelayLine dl, dr;
        float delayL = 0.25f, delayR = 0.375f, delayC = 0.5f, delayFb = 0.3f;
        float fbL = 0.0f, fbR = 0.0f;

        float lfo = 0.0f, lfoRate = 1.0f;
        float drive = 4.0f, toneState[2] {};

        // phaser
        std::array<std::array<float, 2>, 6> apState {};

        // auto wah: state-variable filter
        float svfLow[2] {}, svfBand[2] {};

        std::vector<float> scratchL, scratchR, dryL, dryR;
        int typeMsb = 0;
        float delayFbR = 0.3f, wet = 1.0f, lfoDepth = 1.0f, outGain = 1.0f, wahOffset = 0.0f, wahQ = 0.16f;

        // EQ types
        juce::IIRFilter eqLow[2], eqMid[2], eqHigh[2];
        bool eqActive = false;
    };
}
