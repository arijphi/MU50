#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>

// Single-producer / single-consumer queue of raw MIDI messages, without any
// memory allocation. Used to hand messages from the CoreMIDI thread (MIDI port
// input) to the audio thread, where the synth lives.
class RawMidiFifo
{
public:
    static constexpr int maxBytes = 256;

    void push (const juce::uint8* bytes, int numBytes) noexcept
    {
        if (numBytes <= 0 || numBytes > maxBytes)
            return; // too long for the MU50 anyway (bulk dumps are not handled yet)

        const auto scope = fifo.write (1);

        if (scope.blockSize1 + scope.blockSize2 == 0)
            return; // full: drop rather than block

        auto& slot = slots[(size_t) (scope.blockSize1 > 0 ? scope.startIndex1 : scope.startIndex2)];
        slot.size = numBytes;
        std::copy (bytes, bytes + numBytes, slot.data.begin());
    }

    // Calls fn (const uint8*, int) for every waiting message.
    template <typename Fn>
    void drain (Fn&& fn) noexcept
    {
        const int ready = fifo.getNumReady();

        if (ready == 0)
            return;

        const auto scope = fifo.read (ready);

        for (int i = 0; i < scope.blockSize1; ++i)
            call (slots[(size_t) (scope.startIndex1 + i)], fn);

        for (int i = 0; i < scope.blockSize2; ++i)
            call (slots[(size_t) (scope.startIndex2 + i)], fn);
    }

private:
    struct Slot
    {
        std::array<juce::uint8, maxBytes> data {};
        int size = 0;
    };

    template <typename Fn>
    static void call (const Slot& s, Fn& fn) { fn (s.data.data(), s.size); }

    static constexpr int capacity = 1024;
    juce::AbstractFifo fifo { capacity };
    std::array<Slot, capacity> slots;
};
