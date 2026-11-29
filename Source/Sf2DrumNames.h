#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <map>

// Names of the drum sounds of a SoundFont's drum kits, for the Drum Setup
// page (the real MU50 shows the name of the drum sound of the selected note).
//
// Reads only the SoundFont's "pdta" lists (preset, instrument and sample
// headers), not the samples. For each key of a kit, the name is the
// instrument's name when the kit gives this key its own instrument, else the
// name of the sample played on that key.
namespace Sf2DrumNames
{
    using KeyNames = std::array<juce::String, 128>;
    using Table = std::map<int, KeyNames>;   // key: bank * 128 + program

    inline Table read (const juce::File& file, int minBank)
    {
        Table table;
        juce::FileInputStream in (file);

        if (! in.openedOk())
            return table;

        auto readId = [&in] { char id[5] {}; in.read (id, 4); return juce::String (id, 4); };

        if (readId() != "RIFF")
            return table;

        in.readInt();

        if (readId() != "sfbk")
            return table;

        juce::MemoryBlock phdr, pbag, pgen, inst, ibag, igen, shdr;

        while (! in.isExhausted())
        {
            const auto id = readId();
            const auto size = (juce::int64) (juce::uint32) in.readInt();
            const auto next = in.getPosition() + size + (size & 1);

            if (id == "LIST" && readId() == "pdta")
            {
                while (in.getPosition() < next && ! in.isExhausted())
                {
                    const auto sub = readId();
                    const auto subSize = (size_t) (juce::uint32) in.readInt();
                    juce::MemoryBlock* dest = sub == "phdr" ? &phdr : sub == "pbag" ? &pbag : sub == "pgen" ? &pgen
                                            : sub == "inst" ? &inst : sub == "ibag" ? &ibag : sub == "igen" ? &igen
                                            : sub == "shdr" ? &shdr : nullptr;
                    if (dest != nullptr)
                    {
                        dest->setSize (subSize);
                        in.read (dest->getData(), (int) subSize);
                    }
                    else
                    {
                        in.skipNextBytes ((juce::int64) subSize);
                    }
                }
            }

            in.setPosition (next);
        }

        auto u16 = [] (const juce::MemoryBlock& b, size_t pos) -> int
        {
            if (pos + 2 > b.getSize()) return 0;
            auto* d = static_cast<const juce::uint8*> (b.getData()) + pos;
            return d[0] | (d[1] << 8);
        };

        auto name20 = [] (const juce::MemoryBlock& b, size_t pos)
        {
            if (pos + 20 > b.getSize()) return juce::String();
            const char* c = static_cast<const char*> (b.getData()) + pos;
            size_t len = 0;
            while (len < 20 && c[len] > 0) ++len;   // zero-terminated, ASCII only
            return juce::String (c, len).trim();
        };

        const int numPresets = (int) (phdr.getSize() / 38) - 1;
        const int numInsts = (int) (inst.getSize() / 22) - 1;
        const int numSamples = (int) (shdr.getSize() / 46) - 1;

        enum { genInstrument = 41, genKeyRange = 43, genSampleId = 53 };

        // The zones of a preset or an instrument: key range and target (instrument or sample).
        struct Zone { int lo = 0, hi = 127, target = -1; };

        auto zones = [&] (const juce::MemoryBlock& bags, const juce::MemoryBlock& gens, int firstBag, int endBag, int targetGen)
        {
            std::vector<Zone> out;

            for (int b = firstBag; b < endBag; ++b)
            {
                Zone z;
                const int g0 = u16 (bags, (size_t) b * 4), g1 = u16 (bags, (size_t) (b + 1) * 4);

                for (int g = g0; g < g1; ++g)
                {
                    const int oper = u16 (gens, (size_t) g * 4), amount = u16 (gens, (size_t) g * 4 + 2);

                    if (oper == genKeyRange) { z.lo = amount & 0xFF; z.hi = amount >> 8; }
                    if (oper == targetGen)   z.target = amount;
                }

                if (z.target >= 0)
                    out.push_back (z);
            }

            return out;
        };

        for (int i = 0; i < numPresets; ++i)
        {
            const size_t p = (size_t) i * 38;
            const int program = u16 (phdr, p + 20), bank = u16 (phdr, p + 22);

            if (bank < minBank || program > 127)
                continue;

            KeyNames names;
            const auto presetZones = zones (pbag, pgen, u16 (phdr, p + 24), u16 (phdr, p + 38 + 24), genInstrument);

            for (int key = 0; key < 128; ++key)
            {
                for (const auto& pz : presetZones)
                {
                    if (key < pz.lo || key > pz.hi || pz.target >= numInsts)
                        continue;

                    const size_t ip = (size_t) pz.target * 22;

                    const auto instZones = zones (ibag, igen, u16 (inst, ip + 20), u16 (inst, ip + 22 + 20), genSampleId);
                    int lo = 127, hi = 0;

                    for (const auto& iz : instZones)
                        if (iz.lo <= key && key <= iz.hi) { lo = juce::jmin (lo, iz.lo); hi = juce::jmax (hi, iz.hi); }

                    if (lo > hi)
                        continue; // this instrument has nothing on this key

                    // An instrument for one drum sound: its name ("Crash Cymbal 1").
                    // A whole kit in one instrument: the name of the sample on the key.
                    int coverLo = 127, coverHi = 0;

                    for (const auto& iz : instZones) { coverLo = juce::jmin (coverLo, iz.lo); coverHi = juce::jmax (coverHi, iz.hi); }

                    if (pz.hi - pz.lo <= 2 || coverHi - coverLo <= 2)
                    {
                        names[(size_t) key] = name20 (inst, ip);
                    }
                    else
                    {
                        for (const auto& iz : instZones)
                            if (key >= iz.lo && key <= iz.hi && iz.target < numSamples)
                            {
                                names[(size_t) key] = name20 (shdr, (size_t) iz.target * 46);
                                break;
                            }
                    }

                    if (names[(size_t) key].isNotEmpty())
                        break;
                }
            }

            table[bank * 128 + program] = std::move (names);
        }

        return table;
    }
}
