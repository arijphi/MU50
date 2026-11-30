#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <vector>

// PERFORM mode memories: 128 Preset performances (Pre, read-only) and 128
// Internal ones (Int), each with up to 4 parts played from one MIDI channel.
//
// A performance stores, for each of its 4 parts, the XG Multi Part block
// (08 pp 00 .. 6E) and, for the whole performance, the XG effect block
// (02 01 00 .. 75). Loading it means sending those values as XG messages.
//
// The presets are our own (Venus Audio), built from GM sounds so they work
// with any SoundFont. The Internal memory is kept in a file shared by all
// projects, like the real unit's memory:
//   ~/Library/Application Support/Venus Audio/MU50/Performances.xml
//
// Message thread only.
namespace Mu50Pfm
{
    constexpr int numParts = 4;
    constexpr int partBytes = 0x6F;     // 08 pp 00 .. 6E
    constexpr int effectBytes = 0x76;   // 02 01 00 .. 75
    constexpr int numPerformances = 128;
    constexpr int nameLength = 8;

    struct Performance
    {
        juce::String name;
        std::array<std::array<juce::uint8, partBytes>, numParts> parts {};
        std::array<juce::uint8, effectBytes> effects {};
        // false: only the effect types, returns, pans and connection are sent,
        // so each type keeps its own default parameters (presets).
        bool fullEffects = false;
    };

    // XG Multi Part defaults of a normal (non-drum) part.
    inline int partDefault (int ll)
    {
        switch (ll)
        {
            case 0x00: return 2;
            case 0x05: return 1;
            case 0x08: return 0x40;
            case 0x09: return 0x08;
            case 0x0B: return 100;
            case 0x0C: case 0x0D: case 0x0E: return 64;
            case 0x10: return 127;
            case 0x11: return 127;
            case 0x13: return 40;
            case 0x20: return 0x0A;
            case 0x23: return 0x42;
            case 0x6D: return 1;
            case 0x6E: return 127;
            default:
                if ((ll >= 0x15 && ll <= 0x1F) || (ll >= 0x24 && ll <= 0x26) || (ll >= 0x69 && ll <= 0x6C)
                    || (ll >= 0x4D && ll <= 0x4F) || (ll >= 0x53 && ll <= 0x55))
                    return 0x40;
                return 0;
        }
    }

    // What a preset layer is: a GM program and where / how it plays.
    struct Layer
    {
        int program = -1;            // 0-127, -1 = part off
        int volume = 100, pan = 64;
        int noteLow = 0, noteHigh = 127;
        int shift = 0;               // semitones
        int velLow = 1, velHigh = 127;
        int reverb = 40, chorus = 0;
        int detune = 0;              // x 0.4 Hz
    };

    inline Performance makePerformance (const char* name, std::initializer_list<Layer> layers,
                                        int revMsb = 0x01, int revLsb = 0, int choMsb = 0x41, int choLsb = 0,
                                        int varMsb = 0x05, int varLsb = 0)
    {
        Performance pf;
        pf.name = juce::String (name).substring (0, nameLength);

        int i = 0;
        std::vector<Layer> list (layers);
        list.resize ((size_t) numParts);

        for (auto& part : pf.parts)
        {
            for (int ll = 0; ll < partBytes; ++ll)
                part[(size_t) ll] = (juce::uint8) partDefault (ll);

            const auto& l = list[(size_t) i];
            part[0x04] = (juce::uint8) (l.program >= 0 ? 0 : 0x7F);   // part on / off
            part[0x03] = (juce::uint8) juce::jmax (0, l.program);
            part[0x0B] = (juce::uint8) l.volume;
            part[0x0E] = (juce::uint8) l.pan;
            part[0x0F] = (juce::uint8) l.noteLow;
            part[0x10] = (juce::uint8) l.noteHigh;
            part[0x08] = (juce::uint8) (0x40 + l.shift);
            part[0x6D] = (juce::uint8) l.velLow;
            part[0x6E] = (juce::uint8) l.velHigh;
            part[0x13] = (juce::uint8) l.reverb;
            part[0x12] = (juce::uint8) l.chorus;
            const int detune = 0x80 + l.detune * 4;                    // 0.1 Hz steps, 0x80 = 0
            part[0x09] = (juce::uint8) ((detune >> 4) & 0x0F);
            part[0x0A] = (juce::uint8) (detune & 0x0F);
            ++i;
        }

        auto& fx = pf.effects;
        fx[0x00] = (juce::uint8) revMsb; fx[0x01] = (juce::uint8) revLsb; fx[0x0C] = 0x40; fx[0x0D] = 0x40;
        fx[0x20] = (juce::uint8) choMsb; fx[0x21] = (juce::uint8) choLsb; fx[0x2C] = 0x40; fx[0x2D] = 0x40;
        fx[0x40] = (juce::uint8) varMsb; fx[0x41] = (juce::uint8) varLsb; fx[0x56] = 0x40; fx[0x57] = 0x40;
        fx[0x5A] = 0x00; fx[0x5B] = 0x7F;
        return pf;
    }

    inline Performance initPerformance() { return makePerformance ("Init Pfm", { Layer { 0 } }); }

    inline const std::vector<Performance>& presets()
    {
        static const std::vector<Performance> list = []
        {
            using L = Layer;
            std::vector<Performance> v {
                makePerformance ("Pno&Str",  { L { 0, 100, 64 }, L { 48, 70, 64, 0, 127, 0, 1, 127, 50, 20 } }),
                makePerformance ("EP Pad",   { L { 4, 100, 56, 0, 127, 0, 1, 127, 40, 40 }, L { 89, 64, 72 } }),
                makePerformance ("BassPno",  { L { 33, 110, 64, 0, 54 }, L { 0, 100, 64, 55, 127 } }),
                makePerformance ("Organ2x",  { L { 16, 100, 44, 0, 127, 0, 1, 127, 30, 0, -3 }, L { 17, 80, 84, 0, 127, 0, 1, 127, 30, 0, 3 } }, 0x02, 0),
                makePerformance ("BrassSec", { L { 61, 100, 54 }, L { 56, 80, 74, 0, 127, 0, 1, 127, 40, 10 } }),
                makePerformance ("StrChoir", { L { 48, 100, 50 }, L { 52, 80, 78, 0, 127, 0, 1, 127, 60, 30 } }, 0x01, 1),
                makePerformance ("Gtr&Pad",  { L { 25, 100, 60, 0, 127, 0, 1, 127, 40, 30 }, L { 88, 60, 68 } }),
                makePerformance ("FluteStr", { L { 73, 100, 64 }, L { 49, 70, 64 } }),
                makePerformance ("SynthLd",  { L { 81, 100, 54, 0, 127, 0, 1, 127, 30, 0, -4 }, L { 80, 80, 74, 0, 127, 12, 1, 127, 30, 0, 4 } }),
                makePerformance ("BellPad",  { L { 11, 90, 64, 0, 127, 0, 1, 127, 60, 20 }, L { 91, 70, 64 } }, 0x01, 1),
                makePerformance ("JazzSpl",  { L { 32, 110, 64, 0, 47 }, L { 0, 100, 64, 48, 127 } }, 0x02, 1),
                makePerformance ("Orchestr", { L { 48, 100, 64 }, L { 60, 70, 40 }, L { 71, 70, 88, 60, 127 }, L { 47, 90, 64, 0, 47 } }, 0x01, 1),
                makePerformance ("VelSwtch", { L { 0, 100, 64, 0, 127, 0, 1, 99 }, L { 1, 110, 64, 0, 127, 0, 100, 127 } }),
                makePerformance ("Oct Str",  { L { 48, 100, 64 }, L { 48, 70, 64, 0, 127, -12 } }, 0x01, 1),
                makePerformance ("Harp&Fl",  { L { 46, 100, 50 }, L { 73, 80, 78 } }),
                makePerformance ("SynthPad", { L { 90, 100, 50, 0, 127, 0, 1, 127, 50, 40 }, L { 95, 80, 78, 0, 127, 0, 1, 127, 50, 40 } }),
                makePerformance ("ChoirOrg", { L { 19, 100, 64 }, L { 52, 80, 64 } }, 0x01, 1),
                makePerformance ("Mallets",  { L { 12, 100, 48 }, L { 11, 80, 80 } }),
                makePerformance ("Sax&Bass", { L { 32, 110, 64, 0, 52 }, L { 65, 100, 64, 53, 127 } }, 0x02, 0),
                makePerformance ("Accordn",  { L { 21, 100, 64 }, L { 21, 60, 64, 0, 127, 12, 1, 127, 40, 0, 2 } }),
                makePerformance ("ChipLead", { L { 80, 100, 44, 0, 127, 0, 1, 127, 20, 0, -2 }, L { 81, 70, 84, 0, 127, 0, 1, 127, 20, 0, 2 } }, 0x02, 2),
                makePerformance ("Celeste",  { L { 8, 100, 64 }, L { 48, 60, 64 } }),
                makePerformance ("RockGtr",  { L { 30, 100, 54 }, L { 29, 70, 74, 0, 127, -12 } }, 0x02, 0),
                makePerformance ("Pizz&Str", { L { 45, 100, 44 }, L { 48, 70, 84 } }),
                makePerformance ("SitarPad", { L { 104, 100, 64 }, L { 89, 60, 64 } }),
                makePerformance ("ClavBass", { L { 33, 110, 64, 0, 52 }, L { 7, 100, 64, 53, 127 } }, 0x02, 0),
                makePerformance ("WindEns",  { L { 73, 90, 80, 72, 127 }, L { 68, 90, 56, 60, 84 }, L { 71, 90, 72, 48, 72 }, L { 70, 90, 48, 0, 59 } }, 0x02, 1),
                makePerformance ("StrQuart", { L { 40, 100, 40, 67, 127 }, L { 40, 95, 56, 55, 66 }, L { 41, 95, 76, 48, 54 }, L { 42, 100, 88, 0, 47 } }, 0x02, 1),
                makePerformance ("Brs&Str",  { L { 61, 100, 50 }, L { 48, 80, 78 } }),
                makePerformance ("PadSplit", { L { 88, 90, 64, 0, 59 }, L { 0, 100, 64, 60, 127 } }),
                makePerformance ("Layer4",   { L { 0, 100, 64 }, L { 48, 60, 40 }, L { 52, 50, 88 }, L { 11, 40, 64, 0, 127, 12 } }, 0x01, 1),
                initPerformance() };

            while ((int) v.size() < numPerformances)
                v.push_back (initPerformance());

            return v;
        }();

        return list;
    }

    //==========================================================================
    // Internal memory, kept in a file.
    class InternalMemory
    {
    public:
        InternalMemory()
        {
            for (auto& m : memory)
                m = initPerformance();
            load();
        }

        const Performance& get (int i) const
        {
            refresh();
            return memory[(size_t) juce::jlimit (0, numPerformances - 1, i)];
        }

        void set (int i, const Performance& pf)
        {
            // Read the file again first: another MU50 of the project may have
            // stored a performance since (else this save would erase it).
            if (! load())
            {
                // A damaged file: keep a copy of it before writing ours.
                const auto f = file();
                f.copyFileTo (f.getParentDirectory().getNonexistentChildFile ("Performances (damaged "
                                                + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ")", ".xml", false));
            }

            memory[(size_t) juce::jlimit (0, numPerformances - 1, i)] = pf;
            save();
        }

        static juce::File file()
        {
            // userApplicationDataDirectory is ~/Library on the Mac
            return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                       .getChildFile ("Application Support").getChildFile ("Venus Audio")
                       .getChildFile ("MU50").getChildFile ("Performances.xml");
        }

    private:
        mutable std::array<Performance, numPerformances> memory;
        mutable juce::Time loadedFileTime;

        // The file was changed by another MU50: read it again.
        void refresh() const
        {
            if (file().getLastModificationTime() != loadedFileTime)
                load();
        }

        static juce::String toHex (const juce::uint8* d, int n)
        {
            return juce::String::toHexString (d, n, 0);
        }

        static void fromHex (const juce::String& s, juce::uint8* d, int n)
        {
            juce::MemoryBlock mb;
            mb.loadFromHexString (s);

            for (int i = 0; i < n && i < (int) mb.getSize(); ++i)
                d[i] = (juce::uint8) (static_cast<const juce::uint8*> (mb.getData())[i] & 0x7F);
        }

        // Reads the file into memory. A missing file = all Init; a damaged one
        // leaves memory as it is and returns false (it must not be saved over).
        bool load() const
        {
            const auto f = file();
            loadedFileTime = f.getLastModificationTime();

            std::array<Performance, numPerformances> read;

            for (auto& m : read)
                m = initPerformance();

            if (! f.existsAsFile())
            {
                memory = read;
                return true;
            }

            const auto xml = juce::XmlDocument::parse (f);

            if (xml == nullptr || ! xml->hasTagName ("MU50Performances"))
                return false;

            for (auto* e : xml->getChildWithTagNameIterator ("Performance"))
            {
                const int i = e->getIntAttribute ("number", -1);

                if (i < 0 || i >= numPerformances)
                    continue;

                auto& pf = read[(size_t) i];
                pf.name = e->getStringAttribute ("name", "Init Pfm").substring (0, nameLength);
                pf.fullEffects = e->getBoolAttribute ("fullEffects", true);
                fromHex (e->getStringAttribute ("effects"), pf.effects.data(), effectBytes);

                for (int p = 0; p < numParts; ++p)
                    fromHex (e->getStringAttribute ("part" + juce::String (p + 1)), pf.parts[(size_t) p].data(), partBytes);
            }

            memory = read;
            return true;
        }

        void save() const
        {
            juce::XmlElement xml ("MU50Performances");

            for (int i = 0; i < numPerformances; ++i)
            {
                const auto& pf = memory[(size_t) i];
                auto* e = xml.createNewChildElement ("Performance");
                e->setAttribute ("number", i);
                e->setAttribute ("name", pf.name);
                e->setAttribute ("fullEffects", pf.fullEffects);
                e->setAttribute ("effects", toHex (pf.effects.data(), effectBytes));

                for (int p = 0; p < numParts; ++p)
                    e->setAttribute ("part" + juce::String (p + 1), toHex (pf.parts[(size_t) p].data(), partBytes));
            }

            file().getParentDirectory().createDirectory();
            xml.writeTo (file());
            loadedFileTime = file().getLastModificationTime();
        }
    };
}
