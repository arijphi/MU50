#pragma once

#include <juce_core/juce_core.h>
#include <algorithm>
#include <vector>

// UTIL > Demo: a short XG piece of our own (Venus Audio), played by the
// emulator itself. It shows the parts entering one by one, the effects
// (Hall reverb, chorus, delay as a System variation), a filter sweep with
// CC74, and XG Display Letter / Bitmap messages on the LCD.
//
// Built once, as MIDI messages with their time in beats (96 BPM).
namespace Mu50Demo
{
    using Bytes = std::vector<juce::uint8>;

    struct Event
    {
        double beat;
        Bytes message;
    };

    constexpr double tempo = 96.0;

    inline Bytes xg (int hh, int mm, int ll, std::initializer_list<int> data)
    {
        Bytes b { 0xF0, 0x43, 0x10, 0x4C, (juce::uint8) hh, (juce::uint8) mm, (juce::uint8) ll };
        for (int d : data) b.push_back ((juce::uint8) (d & 0x7F));
        b.push_back (0xF7);
        return b;
    }

    // Display Letter: 32 characters, two lines of 16.
    inline Bytes letters (const juce::String& line1, const juce::String& line2)
    {
        Bytes b { 0xF0, 0x43, 0x10, 0x4C, 0x06, 0x00, 0x00 };
        const auto text = line1.paddedRight (' ', 16).substring (0, 16) + line2.paddedRight (' ', 16).substring (0, 16);

        for (int i = 0; i < 32; ++i)
            b.push_back ((juce::uint8) juce::jlimit (32, 126, (int) text[i]));

        b.push_back (0xF7);
        return b;
    }

    // Display Bitmap: 16 x 16 dots, from 16 rows of 16 characters ('#' = on).
    inline Bytes bitmap (const char* const rows[16])
    {
        Bytes b { 0xF0, 0x43, 0x10, 0x4C, 0x07, 0x00, 0x00 };

        for (int block = 0; block < 3; ++block)
            for (int row = 0; row < 16; ++row)
            {
                int bits = 0;

                for (int bit = 0; bit < 7; ++bit)
                {
                    const int x = block * 7 + bit;

                    if (x < 16 && rows[row][x] == '#')
                        bits |= 1 << (6 - bit);
                }

                b.push_back ((juce::uint8) bits);
            }

        b.push_back (0xF7);
        return b;
    }

    inline std::vector<Event> build()
    {
        std::vector<Event> ev;
        auto at = [&ev] (double beat, Bytes m) { ev.push_back ({ beat, std::move (m) }); };
        auto cc = [&at] (double beat, int ch, int c, int v) { at (beat, { (juce::uint8) (0xB0 | ch), (juce::uint8) c, (juce::uint8) v }); };
        auto pc = [&at] (double beat, int ch, int p) { at (beat, { (juce::uint8) (0xC0 | ch), (juce::uint8) p }); };
        auto note = [&at] (double beat, int ch, int key, int vel, double len)
        {
            at (beat, { (juce::uint8) (0x90 | ch), (juce::uint8) key, (juce::uint8) vel });
            at (beat + len * 0.95, { (juce::uint8) (0x80 | ch), (juce::uint8) key, 0 });
        };

        enum { piano = 0, strings = 1, bass = 2, lead = 3, epiano = 4, brass = 5, drums = 9 };

        // --- Setup ---------------------------------------------------------
        at (0.0, xg (0x00, 0x00, 0x7E, { 0x00 }));                          // XG System On
        at (0.02, xg (0x02, 0x01, 0x00, { 0x01, 0x01 }));                    // Reverb Hall2
        at (0.02, xg (0x02, 0x01, 0x20, { 0x41, 0x00 }));                    // Chorus1
        at (0.02, xg (0x02, 0x01, 0x40, { 0x05, 0x00 }));                    // Variation Delay L,C,R
        at (0.02, xg (0x02, 0x01, 0x5A, { 0x01 }));                          // ... as a System effect
        at (0.03, letters ("  VENUS AUDIO", " MU50 XG  DEMO"));

        const int programs[] = { 0, 48, 33, 73, 4, 61 };
        const int volumes[]  = { 96, 0, 104, 100, 84, 92 };
        const int pans[]     = { 52, 82, 64, 70, 40, 58 };
        const int reverbs[]  = { 50, 80, 20, 60, 50, 60 };
        const int choruses[] = { 10, 30, 0, 10, 70, 10 };
        const int delays[]   = { 0, 0, 0, 70, 0, 0 };

        for (int ch = 0; ch < 6; ++ch)
        {
            pc (0.04, ch, programs[ch]);
            cc (0.04, ch, 7, volumes[ch]);
            cc (0.04, ch, 10, pans[ch]);
            cc (0.04, ch, 91, reverbs[ch]);
            cc (0.04, ch, 93, choruses[ch]);
            cc (0.04, ch, 94, delays[ch]);
        }

        cc (0.04, drums, 7, 100);
        cc (0.04, drums, 91, 40);

        // --- Harmony: 16 bars + a final chord -------------------------------
        struct Chord { int root; int voicing[4]; };
        const Chord am { 45, { 57, 60, 64, 69 } }, f { 41, { 53, 57, 60, 65 } }, c { 48, { 60, 64, 67, 72 } },
                    g { 43, { 55, 59, 62, 67 } }, dm { 38, { 62, 65, 69, 74 } }, em { 40, { 52, 55, 59, 64 } };
        const Chord bars[16] = { am, f, c, g,  am, f, c, g,  am, f, c, g,  dm, g, em, am };

        const int start = 1;   // the music starts on beat 1 (after the setup)

        for (int bar = 0; bar < 16; ++bar)
        {
            const double b0 = start + bar * 4.0;
            const auto& ch = bars[bar];

            // Piano: arpeggio in eighths, all along
            const int pattern[8] = { 0, 1, 2, 3, 2, 1, 2, 3 };

            for (int i = 0; i < 8; ++i)
                note (b0 + i * 0.5, piano, ch.voicing[pattern[i]], i % 4 == 0 ? 78 : 62, 0.5);

            // Strings: whole-note chords, fading in over the first 4 bars
            for (int k = 1; k < 4; ++k)
                note (b0, strings, ch.voicing[k] + 12, 70, 4.0);

            // Bass and drums from bar 5
            if (bar >= 4)
            {
                note (b0,       bass, ch.root, 100, 1.0);
                note (b0 + 1.5, bass, ch.root, 80, 0.5);
                note (b0 + 2.0, bass, ch.root + 12, 90, 1.0);
                note (b0 + 3.0, bass, ch.root + 7, 85, 1.0);

                for (int beat = 0; beat < 4; ++beat)
                {
                    note (b0 + beat, drums, beat % 2 == 0 ? 36 : 38, beat % 2 == 0 ? 110 : 96, 0.25);
                    note (b0 + beat, drums, 42, 70, 0.25);
                    note (b0 + beat + 0.5, drums, 42, 50, 0.25);
                }
            }

            // Electric piano comping from bar 9 (chorus)
            if (bar >= 8)
                for (double off : { 0.5, 2.5 })
                    for (int k = 0; k < 3; ++k)
                        note (b0 + off, epiano, ch.voicing[k], 64, 0.75);

            // Brass stabs in the last 4 bars
            if (bar >= 12)
                for (double off : { 0.0, 2.5 })
                    for (int k = 1; k < 4; ++k)
                        note (b0 + off, brass, ch.voicing[k], 96, 0.5);
        }

        // Strings fade in over bars 1-4
        for (int i = 0; i <= 16; ++i)
            cc (start + i, strings, 7, juce::jmin (88, i * 6));

        // Filter sweep on the strings in bars 13-16 (CC74 brightness)
        for (int i = 0; i <= 32; ++i)
            cc (start + 48.0 + i * 0.5, strings, 74, juce::jlimit (0, 127, 20 + i * 3));

        // Melody (flute, with the delay), bars 9-12 then 13-16 an octave higher on the last phrase
        struct N { double t; int key; double len; };
        const N tune[] = {
            { 0, 76, 1 }, { 1, 72, 1 }, { 2, 69, 1.5 }, { 3.5, 71, 0.5 },
            { 4, 72, 1 }, { 5, 77, 1 }, { 6, 76, 1 }, { 7, 74, 1 },
            { 8, 72, 1.5 }, { 9.5, 74, 0.5 }, { 10, 76, 1 }, { 11, 79, 1 },
            { 12, 79, 1 }, { 13, 77, 0.5 }, { 13.5, 76, 0.5 }, { 14, 74, 2 } };

        for (const auto& n : tune)
            note (start + 32.0 + n.t, lead, n.key, 96, n.len);

        const N tune2[] = {
            { 0, 77, 1 }, { 1, 74, 1 }, { 2, 81, 2 },
            { 4, 79, 1 }, { 5, 74, 1 }, { 6, 83, 2 },
            { 8, 79, 1 }, { 9, 76, 1 }, { 10, 71, 1 }, { 11, 74, 1 },
            { 12, 76, 1.5 }, { 13.5, 72, 0.5 }, { 14, 69, 2 } };

        for (const auto& n : tune2)
            note (start + 48.0 + n.t, lead, n.key, 100, n.len);

        // --- LCD messages along the way --------------------------------------
        static const char* const noteArt[16] = {
            "                ", "      ######    ", "      #######   ", "      #    ##   ",
            "      #     #   ", "      #          ", "      #         ", "      #         ",
            "      #         ", "   ####         ", "  ######        ", " #######        ",
            " #######        ", "  #####         ", "                ", "                " };

        at (start + 16.0, letters ("+ BASS, DRUMS", "  Kit: Standard"));
        at (start + 32.0, bitmap (noteArt));
        at (start + 32.0, letters ("+ FLUTE + DELAY", "+ E.PIANO CHORUS"));
        at (start + 48.0, letters ("+ BRASS", "CC74: FILTER UP"));

        // --- Ending: C major, crash, long reverb tail -------------------------
        const double end = start + 64.0;
        for (int key : { 48, 60, 64, 67, 72 })
            note (end, piano, key, 90, 4.0);
        for (int key : { 72, 76, 79 })
            note (end, strings, key, 80, 4.0);
        for (int key : { 64, 67, 72 })
            note (end, brass, key, 100, 1.5);
        note (end, lead, 84, 96, 4.0);
        note (end, bass, 36, 110, 4.0);
        note (end, drums, 49, 120, 2.0);
        note (end, drums, 36, 120, 0.5);
        at (end, letters ("  VENUS AUDIO", "TECHNOLOGY COLL."));

        std::stable_sort (ev.begin(), ev.end(), [] (const Event& a, const Event& b) { return a.beat < b.beat; });
        return ev;
    }

    // When the piece is over (beats), reverb tail included.
    inline double lengthInBeats() { return 1.0 + 64.0 + 8.0; }
}
