#include "Mu50Engine.h"

#define TSF_IMPLEMENTATION
#include "ThirdParty/TinySoundFont/tsf.h"

namespace
{
    constexpr int drumChannelDefault = 9; // part 10

    // XG pan (1 = L63 ... 64 = centre ... 127 = R63) to MIDI CC10 value.
    int xgPanToCc (int pan) noexcept
    {
        return pan == 0 ? 64 : juce::jlimit (0, 127, pan); // 0 = "random": centre for now
    }
}

Mu50Engine::Mu50Engine()
{
    for (auto& keys : playingKey)
        keys.fill (-1);

    for (int p = 0; p < numParts; ++p)
        parts[(size_t) p].receiveChannel = p;
}

Mu50Engine::~Mu50Engine()
{
    if (synth != nullptr)
        tsf_close (synth);
}

bool Mu50Engine::load (const juce::File& soundFont)
{
    jassert (synth == nullptr);

    synth = tsf_load_filename (soundFont.getFullPathName().toRawUTF8());

    if (synth == nullptr)
        return false;

    soundFontName = soundFont.getFileNameWithoutExtension();

    // Pre-allocate everything the audio thread will need.
    tsf_set_max_voices (synth, maxPolyphony * 2); // one note can use 2 voices (stereo samples)
    tsf_set_output (synth, TSF_STEREO_INTERLEAVED, 44100, 0.0f);

    for (int p = 0; p < numParts; ++p)
        resetPart (p);

    applyMasterVolume();
    return true;
}

void Mu50Engine::prepare (double sampleRate, int maxBlockSize)
{
    interleaved.assign ((size_t) juce::jmax (512, maxBlockSize) * 2, 0.0f);

    if (synth != nullptr)
    {
        tsf_set_output (synth, TSF_STEREO_INTERLEAVED, (int) sampleRate, 0.0f);
        applyMasterVolume(); // set_output resets the global gain
    }
}

void Mu50Engine::render (juce::AudioBuffer<float>& buffer, int startSample, int numSamples) noexcept
{
    if (synth == nullptr || interleaved.empty() || numSamples <= 0)
        return;

    const int chunkMax = (int) interleaved.size() / 2;
    auto* left  = buffer.getWritePointer (0);
    auto* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;

    while (numSamples > 0)
    {
        const int n = juce::jmin (numSamples, chunkMax);
        tsf_render_float (synth, interleaved.data(), n, 0);

        for (int i = 0; i < n; ++i)
        {
            const float l = interleaved[(size_t) (2 * i)];
            const float r = interleaved[(size_t) (2 * i + 1)];

            if (right != nullptr)
            {
                left[startSample + i]  += l;
                right[startSample + i] += r;
            }
            else
            {
                left[startSample + i] += 0.5f * (l + r);
            }
        }

        startSample += n;
        numSamples -= n;
    }
}

//==============================================================================
void Mu50Engine::handleMidi (const juce::uint8* data, int size) noexcept
{
    if (size <= 0)
        return;

    if (data[0] == 0xF0)
        handleSysEx (data, size);
    else if (data[0] >= 0x80 && data[0] < 0xF0)
        handleChannelMessage (data, size);
}

void Mu50Engine::handleChannelMessage (const juce::uint8* data, int size) noexcept
{
    if (synth == nullptr)
        return;

    const int status  = data[0] & 0xF0;
    const int channel = data[0] & 0x0F;
    const int d1 = size > 1 ? data[1] & 0x7F : 0;
    const int d2 = size > 2 ? data[2] & 0x7F : 0;

    for (int p = 0; p < numParts; ++p)
    {
        auto& part = parts[(size_t) p];

        if (part.receiveChannel.load() != channel)
            continue;

        const bool muted = (muteMask.load() >> p) & 1u;

        switch (status)
        {
            case 0x90:
                if (d2 > 0)
                {
                    if (muted)
                        break;

                    int key = d1;

                    if (! part.isDrum())
                        key += (part.noteShift.load() - 0x40) + (masterTranspose.load() - 0x40);

                    if (key < 0 || key > 127)
                        break;

                    if (part.monoPoly.load() == 0)
                        tsf_channel_note_off_all (synth, p);

                    playingKey[(size_t) p][(size_t) d1] = (juce::int8) key;
                    tsf_channel_note_on (synth, p, key, (float) d2 / 127.0f);
                    meterVelocity[(size_t) p] = d2;
                    break;
                }
                [[fallthrough]]; // note-on with velocity 0 = note-off

            case 0x80:
            {
                auto& k = playingKey[(size_t) p][(size_t) d1];

                if (k >= 0)
                    tsf_channel_note_off (synth, p, k);

                k = -1;
                break;
            }

            case 0xB0:
                switch (d1)
                {
                    case 0:   part.bankMsb = d2; break;              // applied at next program change
                    case 32:  part.bankLsb = d2; break;
                    case 7:   part.volume = d2; applyVolume (p); break;
                    case 11:  part.expression = d2; applyVolume (p); break;
                    case 10:  part.pan = juce::jmax (1, d2); applyPan (p); break; // CC10 0 = hard left, not XG "random"
                    case 91:  part.reverbSend = d2; break;
                    case 93:  part.chorusSend = d2; break;
                    case 94:  part.variationSend = d2; break;
                    case 126: part.monoPoly = 0; break;
                    case 127: part.monoPoly = 1; break;
                    default:  tsf_channel_midi_control (synth, p, d1, d2); break; // sustain, RPN, all notes off...
                }
                break;

            case 0xC0:
                part.program = d1;
                applyVoice (p);
                break;

            case 0xE0:
                tsf_channel_set_pitchwheel (synth, p, d1 | (d2 << 7));
                break;

            default:
                break; // aftertouch: not emulated yet
        }
    }
}

void Mu50Engine::handleSysEx (const juce::uint8* d, int n) noexcept
{
    // GM System On: F0 7E <dev> 09 01 F7
    if (n >= 6 && d[1] == 0x7E && d[3] == 0x09 && d[4] == 0x01)
    {
        resetAll();
        return;
    }

    // XG parameter change: F0 43 1n 4C hh mm ll dd [dd...] F7
    if (n >= 9 && d[1] == 0x43 && (d[2] & 0xF0) == 0x10 && d[3] == 0x4C && d[n - 1] == 0xF7)
    {
        const int dev = deviceNumber.load();

        if (dev != 16 && (d[2] & 0x0F) != dev)
            return; // addressed to another device number

        const int hh = d[4], mm = d[5], ll = d[6];
        const int numData = n - 8;

        // Effect types are 2-byte values (MSB, LSB) at a single address.
        if (hh == 0x02 && mm == 0x01 && numData == 2)
        {
            setXgParameter (hh, mm, ll, (d[7] << 7) | d[8]);
            return;
        }

        // Otherwise consecutive bytes go to consecutive addresses.
        for (int i = 0; i < numData; ++i)
            setXgParameter (hh, mm, ll + i, d[7 + i]);
    }
}

void Mu50Engine::setXgParameter (int hh, int mm, int ll, int value) noexcept
{
    if (hh == 0x00 && mm == 0x00)          // System
    {
        switch (ll)
        {
            case 0x04: masterVolume = value; applyMasterVolume(); break;
            case 0x06: masterTranspose = juce::jlimit (0x28, 0x58, value); break;
            case 0x7E: resetAll(); break;  // XG System On
            case 0x7F: resetAll(); break;  // All Parameter Reset
            default: break;                // master tune: later
        }
        return;
    }

    if (hh == 0x08 && mm < numParts)       // Multi Part
    {
        setMultiPartParameter (mm, ll, value);
        return;
    }

    if (hh == 0x02 && mm == 0x01)          // Effect 1
    {
        switch (ll)
        {
            case 0x0C: reverbReturn = value; break;
            case 0x2C: chorusReturn = value; break;
            case 0x56: variationReturn = value; break;
            default: break; // effect types and parameters: later steps
        }
        return;
    }

    // 3n (drum setup): later steps.
}

void Mu50Engine::setMultiPartParameter (int p, int ll, int value) noexcept
{
    auto& part = parts[(size_t) p];

    switch (ll)
    {
        case 0x01: part.bankMsb = value; applyVoice (p); break;
        case 0x02: part.bankLsb = value; applyVoice (p); break;
        case 0x03: part.program = value; applyVoice (p); break;
        case 0x04: part.receiveChannel = value; break;
        case 0x05: part.monoPoly = value; break;
        case 0x07: part.partMode = value; applyVoice (p); break;
        case 0x08: part.noteShift = juce::jlimit (0x28, 0x58, value); break;
        case 0x0B: part.volume = value; applyVolume (p); break;
        case 0x0E: part.pan = value; applyPan (p); break;
        case 0x11: part.dryLevel = value; break;
        case 0x12: part.chorusSend = value; break;
        case 0x13: part.reverbSend = value; break;
        case 0x14: part.variationSend = value; break;
        default: break; // filter, EG, vibrato...: later steps
    }
}

//==============================================================================
void Mu50Engine::applyMutes() noexcept
{
    const auto mask = muteMask.load();

    if (mask == appliedMuteMask)
        return;

    const auto newlyMuted = mask & ~appliedMuteMask;
    appliedMuteMask = mask;

    if (synth == nullptr)
        return;

    for (int p = 0; p < numParts; ++p)
        if ((newlyMuted >> p) & 1u)
            tsf_channel_note_off_all (synth, p);
}

void Mu50Engine::resetAll() noexcept
{
    masterVolume = 127;
    masterTranspose = 0x40;
    reverbReturn = 0x40;
    chorusReturn = 0x40;
    variationReturn = 0x40;

    for (int p = 0; p < numParts; ++p)
        resetPart (p);

    applyMasterVolume();
}

void Mu50Engine::resetPart (int p) noexcept
{
    auto& part = parts[(size_t) p];

    part.receiveChannel = p;
    part.bankMsb = p == drumChannelDefault ? 127 : 0;
    part.bankLsb = 0;
    part.program = 0;
    part.partMode = p == drumChannelDefault ? 1 : 0;
    part.monoPoly = 1;
    part.noteShift = 0x40;
    part.volume = 100;
    part.expression = 127;
    part.pan = 64;
    part.dryLevel = 127;
    part.chorusSend = 0;
    part.reverbSend = 40;
    part.variationSend = 0;

    playingKey[(size_t) p].fill (-1);

    if (synth == nullptr)
        return;

    tsf_channel_sounds_off_all (synth, p);
    tsf_channel_midi_control (synth, p, 121, 0); // reset controllers
    tsf_channel_set_pitchwheel (synth, p, 8192);
    applyVoice (p);
    applyVolume (p);
    applyPan (p);
}

void Mu50Engine::applyVoice (int p) noexcept
{
    if (synth == nullptr)
        return;

    auto& part = parts[(size_t) p];
    const int msb = part.bankMsb.load();

    // XG: bank MSB 126/127 select drum kits.
    if (msb == 127 || msb == 126)
        part.partMode = juce::jmax (1, part.partMode.load());
    else if (part.partMode.load() != 0 && msb == 0 && p != drumChannelDefault)
        part.partMode = 0;

    const int program = part.program.load();

    if (part.isDrum())
    {
        if (! tsf_channel_set_presetnumber (synth, p, program, 1))
            tsf_channel_set_presetnumber (synth, p, 0, 1);
        return;
    }

    // XG voice variations live in bank LSB; fall back to the GM sound.
    if (tsf_get_presetindex (synth, part.bankLsb.load(), program) >= 0)
        tsf_channel_set_bank_preset (synth, p, part.bankLsb.load(), program);
    else
        tsf_channel_set_presetnumber (synth, p, program, 0);
}

void Mu50Engine::applyVolume (int p) noexcept
{
    if (synth == nullptr)
        return;

    tsf_channel_midi_control (synth, p, 7,  parts[(size_t) p].volume.load());
    tsf_channel_midi_control (synth, p, 11, parts[(size_t) p].expression.load());
}

void Mu50Engine::applyPan (int p) noexcept
{
    if (synth != nullptr)
        tsf_channel_midi_control (synth, p, 10, xgPanToCc (parts[(size_t) p].pan.load()));
}

void Mu50Engine::applyMasterVolume() noexcept
{
    if (synth != nullptr)
    {
        // Square law like a fader, and -6 dB of headroom for 16 parts playing together.
        const float v = (float) masterVolume.load() / 127.0f;
        tsf_set_volume (synth, juce::jmax (0.0001f, 0.5f * v * v));
    }
}

juce::String Mu50Engine::getVoiceName (int p) const
{
    if (synth == nullptr)
        return {};

    const int index = tsf_channel_get_preset_index (synth, p);
    const char* name = tsf_get_presetname (synth, index);
    return name != nullptr ? juce::String (name) : juce::String();
}
