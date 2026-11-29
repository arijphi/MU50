#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>

// Collects the MIDI messages the plugin receives (all of them: notes,
// controllers, SysEx...), without allocating memory
// on the audio thread or the MIDI thread. The editor drains it on a timer.
//
// Independent single-producer FIFOs: one fed by Logic (processBlock), one fed
// by CoreMIDI ports (virtual "MU50 Emu" input and IAC buses), one fed by the
// emulated front panel and one by the master keyboard (message thread).
class SysExMonitor
{
public:
    enum class Source { host = 0, midiPort = 1, panel = 2, keyboard = 3 };
    static constexpr int numSources = 4;

    struct Entry
    {
        static constexpr int maxBytes = 96;
        std::array<juce::uint8, maxBytes> data {};
        int size = 0;          // bytes stored (may be truncated)
        int originalSize = 0;  // bytes actually received
        Source source = Source::host;
        double timeMs = 0.0;   // when it arrived (Time::getMillisecondCounterHiRes)
    };

    // Kinds of messages, for the monitor's filters.
    enum class Kind { note, controller, program, pitchBend, aftertouch, sysex, other, numKinds };
    static Kind kindOf (const Entry& e) noexcept;
    static int channelOf (const Entry& e) noexcept;   // 0-15, or -1

    // "Note On", "CC", "Program"... and the details ("C4  vel 100", "7 Volume = 100").
    static juce::String typeName (const Entry& e);
    static juce::String details (const Entry& e);

    // Called from the audio thread (source = host) or the MIDI thread (source = midiPort).
    void push (Source source, const juce::uint8* bytes, int numBytes) noexcept;

    // Called from the message thread. Returns false when nothing is waiting.
    bool pop (Entry& out) noexcept;

    // Human readable "F0 43 10 4C 08 00 0B 64 F7".
    static juce::String toHex (const Entry& e);

    // Short French description of an XG / GM message, or empty if unknown.
    static juce::String describe (const Entry& e);

private:
    static constexpr int capacity = 1024;

    struct Queue
    {
        juce::AbstractFifo fifo { capacity };
        std::array<Entry, capacity> slots;
    };

    Queue queues[numSources];
};
