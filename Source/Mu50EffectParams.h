#pragma once

#include <juce_core/juce_core.h>
#include <vector>

// The adjustable parameters of each XG effect type, as the EFFECT pages show
// them, with the value each type starts with.
//
// Addresses (XG 02 01 ll):
//   Reverb    parameters 1-10 at 02..0B, 11-16 at 10..15
//   Chorus    parameters 1-10 at 22..2B, 11-16 at 30..35
//   Variation parameters 1-10 at 42..55 (two bytes each: MSB, LSB), 11-16 at 70..75
//
// Only the parameters this emulator turns into sound are listed. Their
// default values are chosen so the effect sounds as it did before they could
// be changed; they follow the XG parameter ranges, not Yamaha's exact values.
namespace Mu50FxParams
{
    enum class Block { reverb, chorus, variation };

    enum class Unit
    {
        plain,      // 0..127
        signed64,   // -64..+63
        revTime,    // 0..69 -> 0.3 .. 30 s
        initDelay,  // 0..63 -> 0 .. 100 ms
        hpf,        // 0 = Thru, 1..52 -> 20 Hz .. 8 kHz
        lpf,        // 34..59 -> 1 .. 12 kHz, 60 = Thru
        lfoHz,      // 0..127 -> 0 .. 39.7 Hz
        offsetMs,   // 0..127 -> 0.5 .. 32 ms (chorus delay offset)
        delayMs,    // 1..7430 -> 0.1 .. 743 ms (two-byte variation delays)
        karaokeMs,  // 0..127 -> 0 .. 381 ms
        eqGain,     // 52..76 -> -12 .. +12 dB
        dryWet      // 1..127: D63>W .. D=W .. D<W63
    };

    struct Param
    {
        const char* name;   // LCD name, at most 8 characters
        int number;         // XG effect parameter number, 1..16
        int min, max, def;
        Unit unit;
    };

    // Effect parameter number -> address in the 02 01 block.
    inline int address (Block b, int number) noexcept
    {
        switch (b)
        {
            case Block::reverb:    return number <= 10 ? 0x02 + number - 1 : 0x10 + number - 11;
            case Block::chorus:    return number <= 10 ? 0x22 + number - 1 : 0x30 + number - 11;
            case Block::variation: return number <= 10 ? 0x42 + (number - 1) * 2 : 0x70 + number - 11;
        }
        return 0;
    }

    // Variation parameters 1-10 take two data bytes.
    inline bool isTwoByte (Block b, int number) noexcept { return b == Block::variation && number <= 10; }

    //==========================================================================
    // Conversions shared by the engine (sound) and the panel (LCD).
    inline float revTimeSeconds (int v)  { return 0.3f * std::pow (100.0f, (float) juce::jlimit (0, 69, v) / 69.0f); }
    inline float initDelayMs (int v)     { return (float) juce::jlimit (0, 63, v) * 1.6f; }
    inline float hpfHz (int v)           { return v <= 0 ? 0.0f : 20.0f * std::pow (400.0f, (float) (juce::jlimit (1, 52, v) - 1) / 51.0f); }
    inline float lpfHz (int v)           { return v >= 60 ? 0.0f : 1000.0f * std::pow (12.0f, (float) (juce::jlimit (34, 59, v) - 34) / 25.0f); }
    inline float offsetMs (int v)        { return 0.5f + 0.25f * (float) juce::jlimit (0, 127, v); }
    inline float karaokeMs (int v)       { return 3.0f * (float) juce::jlimit (0, 127, v); }
    inline float eqDb (int v)            { return (float) (juce::jlimit (52, 76, v) - 64); }

    inline float lfoHz (int v)
    {
        v = juce::jlimit (0, 127, v);
        return v <= 64 ? 0.04f * (float) v : 2.56f * std::pow (39.7f / 2.56f, (float) (v - 64) / 63.0f);
    }

    inline int revTimeValue (float seconds)  { return juce::roundToInt (69.0f * std::log (seconds / 0.3f) / std::log (100.0f)); }
    inline int lfoValue (float hz)           { return hz <= 2.56f ? juce::roundToInt (hz / 0.04f)
                                                                  : 64 + juce::roundToInt (63.0f * std::log (hz / 2.56f) / std::log (39.7f / 2.56f)); }

    inline juce::String format (Unit u, int v)
    {
        auto hz = [] (float f) { return f >= 1000.0f ? juce::String (f / 1000.0f, 1) + "k" : juce::String (juce::roundToInt (f)) + "Hz"; };

        switch (u)
        {
            case Unit::plain:     return juce::String (v);
            case Unit::signed64:  return v > 64 ? "+" + juce::String (v - 64) : juce::String (v - 64);
            case Unit::revTime:   return juce::String (revTimeSeconds (v), revTimeSeconds (v) < 10.0f ? 1 : 0) + "s";
            case Unit::initDelay: return juce::String (juce::roundToInt (initDelayMs (v))) + "ms";
            case Unit::hpf:       return v <= 0 ? "Thru" : hz (hpfHz (v));
            case Unit::lpf:       return v >= 60 ? "Thru" : hz (lpfHz (v));
            case Unit::lfoHz:     return juce::String (lfoHz (v), lfoHz (v) < 10.0f ? 2 : 1) + "Hz";
            case Unit::offsetMs:  return juce::String (offsetMs (v), 1) + "ms";
            case Unit::delayMs:   return juce::String ((float) v / 10.0f, 1) + "ms";
            case Unit::karaokeMs: return juce::String (juce::roundToInt (karaokeMs (v))) + "ms";
            case Unit::eqGain:    return (v > 64 ? "+" : "") + juce::String (v - 64) + "dB";
            case Unit::dryWet:    return v == 64 ? "D=W" : v < 64 ? "D>W" + juce::String (64 - v) : "D<W" + juce::String (v - 64);
        }
        return juce::String (v);
    }

    //==========================================================================
    inline const std::vector<Param>& paramsFor (Block b, int msb, int lsb)
    {
        using U = Unit;
        static const std::vector<Param> none;

        auto reverbSet = [] (float seconds, int initDelay, bool dryWet)
        {
            std::vector<Param> p {
                { "RevTime",  1, 0, 69, revTimeValue (seconds), U::revTime },
                { "Diffusn",  2, 0, 10, 10, U::plain },
                { "InitDly",  3, 0, 63, initDelay, U::initDelay },
                { "HPF",      4, 0, 52, 0, U::hpf },
                { "LPF",      5, 34, 60, 60, U::lpf } };

            if (dryWet)
                p.push_back ({ "Dry/Wet", 10, 1, 127, 127, U::dryWet });

            return p;
        };

        auto modulationSet = [] (float hz, int depth, int feedback, int offset, bool dryWet)
        {
            std::vector<Param> p {
                { "LFOFreq",  1, 0, 127, lfoValue (hz), U::lfoHz },
                { "LFODpth",  2, 0, 127, depth, U::plain },
                { "FB Level", 3, 1, 127, feedback, U::signed64 },
                { "DlyOfst",  4, 0, 127, offset, U::offsetMs } };

            if (dryWet)
                p.push_back ({ "Dry/Wet", 10, 1, 127, 127, U::dryWet });

            return p;
        };

        const bool var = b == Block::variation;

        // Reverb types (in the Reverb block, and in the Variation block)
        if (b == Block::reverb || (var && (msb <= 0x04 || msb == 0x09 || msb == 0x0A || msb == 0x0B || msb == 0x10 || msb == 0x11 || msb == 0x13)))
        {
            static const std::vector<Param> hall = reverbSet (2.5f, 16, false), room = reverbSet (0.9f, 5, false),
                stage = reverbSet (1.7f, 9, false), plate = reverbSet (1.6f, 0, false), white = reverbSet (1.1f, 6, false),
                tunnel = reverbSet (3.5f, 31, false), base = reverbSet (1.3f, 12, false), early = reverbSet (0.5f, 0, false);
            static const std::vector<Param> vHall = reverbSet (2.5f, 16, true), vRoom = reverbSet (0.9f, 5, true),
                vStage = reverbSet (1.7f, 9, true), vPlate = reverbSet (1.6f, 0, true), vEarly = reverbSet (0.5f, 0, true);

            switch (msb)
            {
                case 0x00: return none;
                case 0x01: return var ? vHall : hall;
                case 0x02: return var ? vRoom : room;
                case 0x03: return var ? vStage : stage;
                case 0x04: return var ? vPlate : plate;
                case 0x10: return white;
                case 0x11: return tunnel;
                case 0x13: return base;
                default:   return var ? vEarly : early;   // ER, gate reverbs
            }
        }

        // Chorus types (in the Chorus block, and in the Variation block)
        if (msb >= 0x41 && msb <= 0x44)
        {
            static const std::vector<Param> sets[2][10] = {
                { modulationSet (0.55f, 60, 64, 50, false), modulationSet (0.80f, 60, 64, 50, false), modulationSet (0.35f, 90, 64, 50, false),
                  modulationSet (0.30f, 40, 64, 34, false), modulationSet (0.45f, 40, 64, 34, false), modulationSet (0.22f, 40, 64, 34, false),
                  modulationSet (0.20f, 36, 103, 7, false), modulationSet (0.12f, 36, 115, 7, false), modulationSet (0.60f, 100, 64, 62, false), {} },
                { modulationSet (0.55f, 60, 64, 50, true), modulationSet (0.80f, 60, 64, 50, true), modulationSet (0.35f, 90, 64, 50, true),
                  modulationSet (0.30f, 40, 64, 34, true), modulationSet (0.45f, 40, 64, 34, true), modulationSet (0.22f, 40, 64, 34, true),
                  modulationSet (0.20f, 36, 103, 7, true), modulationSet (0.12f, 36, 115, 7, true), modulationSet (0.60f, 100, 64, 62, true), {} } };

            const int index = msb == 0x41 ? juce::jlimit (0, 2, lsb)
                            : msb == 0x42 ? 3 + juce::jlimit (0, 2, lsb)
                            : msb == 0x43 ? 6 + juce::jlimit (0, 1, lsb)
                            : 8;
            return sets[var ? 1 : 0][index];
        }

        if (! var)
            return none;

        static const Param dryWetParam { "Dry/Wet", 10, 1, 127, 127, U::dryWet };

        static const std::vector<Param> delayLCR { { "Lch",      1, 1, 7430, 2500, U::delayMs }, { "Rch",     2, 1, 7430, 3750, U::delayMs },
                                                   { "Cch",      3, 1, 7430, 5000, U::delayMs }, { "FB Level", 5, 1, 127, 85, U::signed64 }, dryWetParam };
        static const std::vector<Param> delayLR  { { "Lch",      1, 1, 7430, 2500, U::delayMs }, { "Rch",     2, 1, 7430, 3750, U::delayMs },
                                                   { "FB Level", 5, 1, 127, 89, U::signed64 }, dryWetParam };
        static const std::vector<Param> echo     { { "LchDly",   1, 1, 7430, 4000, U::delayMs }, { "LchFB",   2, 1, 127, 96, U::signed64 },
                                                   { "RchDly",   3, 1, 7430, 4200, U::delayMs }, { "RchFB",   4, 1, 127, 96, U::signed64 }, dryWetParam };
        static const std::vector<Param> cross    { { "L>R Dly",  1, 1, 7430, 3000, U::delayMs }, { "R>L Dly", 2, 1, 7430, 4500, U::delayMs },
                                                   { "FB Level", 3, 1, 127, 96, U::signed64 }, dryWetParam };
        static const std::vector<Param> karaoke[3] {
            { { "DlyTime", 1, 0, 127, 73, U::karaokeMs }, { "FB Level", 2, 1, 127, 100, U::signed64 }, dryWetParam },
            { { "DlyTime", 1, 0, 127, 50, U::karaokeMs }, { "FB Level", 2, 1, 127, 100, U::signed64 }, dryWetParam },
            { { "DlyTime", 1, 0, 127, 100, U::karaokeMs }, { "FB Level", 2, 1, 127, 100, U::signed64 }, dryWetParam } };
        static const std::vector<Param> rotary   { { "LFOFreq",  1, 0, 127, lfoValue (6.2f), U::lfoHz }, { "LFODpth", 2, 0, 127, 64, U::plain }, dryWetParam };
        static const std::vector<Param> tremolo  { { "LFOFreq",  1, 0, 127, lfoValue (5.0f), U::lfoHz }, { "AM Depth", 2, 0, 127, 64, U::plain }, dryWetParam };
        static const std::vector<Param> autoPan  { { "LFOFreq",  1, 0, 127, lfoValue (1.2f), U::lfoHz }, { "L/R Dpth", 2, 0, 127, 127, U::plain }, dryWetParam };
        static const std::vector<Param> phaser   { { "LFOFreq",  1, 0, 127, lfoValue (0.4f), U::lfoHz }, { "LFODpth", 2, 0, 127, 64, U::plain }, dryWetParam };
        static const std::vector<Param> dist[3] {
            { { "Drive", 1, 0, 127, 93, U::plain }, { "OutLevel", 5, 0, 127, 64, U::plain }, dryWetParam },
            { { "Drive", 1, 0, 127, 25, U::plain }, { "OutLevel", 5, 0, 127, 64, U::plain }, dryWetParam },
            { { "Drive", 1, 0, 127, 13, U::plain }, { "OutLevel", 4, 0, 127, 64, U::plain }, dryWetParam } };
        static const std::vector<Param> eq3      { { "EQ Low",   1, 52, 76, 64, U::eqGain }, { "EQ Mid",  3, 52, 76, 64, U::eqGain },
                                                   { "EQ High",  5, 52, 76, 64, U::eqGain } };
        static const std::vector<Param> eq2      { { "EQ Low",   2, 52, 76, 64, U::eqGain }, { "EQ High", 4, 52, 76, 64, U::eqGain } };
        static const std::vector<Param> autoWah  { { "LFOFreq",  1, 0, 127, lfoValue (1.6f), U::lfoHz }, { "LFODpth", 2, 0, 127, 64, U::plain },
                                                   { "CutOfst",  3, 0, 127, 64, U::plain }, { "Reso",    4, 0, 127, 64, U::plain }, dryWetParam };

        switch (msb)
        {
            case 0x05: return delayLCR;
            case 0x06: return delayLR;
            case 0x07: return echo;
            case 0x08: return cross;
            case 0x14: return karaoke[juce::jlimit (0, 2, lsb)];
            case 0x45: return rotary;
            case 0x46: return tremolo;
            case 0x47: return autoPan;
            case 0x48: return phaser;
            case 0x49: return dist[0];
            case 0x4A: return dist[1];
            case 0x4B: return dist[2];
            case 0x4C: return eq3;
            case 0x4D: return eq2;
            case 0x4E: return autoWah;
            default:   return none;
        }
    }
}
