#include <algorithm>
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

    // XG Multi Part defaults (08 pp ll), for the addresses the panel shows.
    int partDefault (int p, int ll) noexcept
    {
        switch (ll)
        {
            case 0x00: return 2;                       // element reserve
            case 0x04: return p;                       // receive channel
            case 0x05: return 1;                       // poly
            case 0x07: return p == drumChannelDefault ? 1 : 0;
            case 0x01: return p == drumChannelDefault ? 127 : 0;
            case 0x09: return 0x08;                    // detune MSB nibble (0x80 = 0 Hz)
            case 0x0A: return 0x00;
            case 0x0B: return 100;
            case 0x0C: case 0x0D: case 0x0E: return 64;
            case 0x10: return 127;                     // note limit high
            case 0x11: return 127;                     // dry level
            case 0x13: return 40;                      // reverb send
            case 0x08: return 0x40;
            case 0x20: return 0x0A;                    // MW LFO pitch mod depth
            case 0x23: return 0x42;                    // pitch bend: +2 semitones
            case 0x6D: return 1;                       // velocity limit low
            case 0x6E: return 127;
            default:
                if ((ll >= 0x15 && ll <= 0x1F) || (ll >= 0x24 && ll <= 0x26) || (ll >= 0x69 && ll <= 0x6C))
                    return 0x40;                       // offsets and +/- controls
                return 0;
        }
    }
}

Mu50Engine::Mu50Engine()
{
    for (auto& keys : playingKey)
        keys.fill (-1);

    for (int p = 0; p < numParts; ++p)
    {
        parts[(size_t) p].receiveChannel = p;
        resetRawDefaults (p);
    }

    resetEffectAndSystemDefaults();
    resetDrumSetup();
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
    drumNames = Sf2DrumNames::read (soundFont, 120); // drum kit banks: 126-128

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
    chunkSize = juce::jmax (512, maxBlockSize);

    for (auto& b : partBuffers)
        b.assign ((size_t) chunkSize * 2, 0.0f);

    for (auto* v : { &revL, &revR, &choL, &choR, &varL, &varR, &insL, &insR })
        v->assign ((size_t) chunkSize, 0.0f);

    for (int p = 0; p < numParts; ++p)
    {
        sendCutRev[(size_t) p].assign ((size_t) chunkSize * 2, 0.0f);
        sendCutCho[(size_t) p].assign ((size_t) chunkSize * 2, 0.0f);
        sendCutVar[(size_t) p].assign ((size_t) chunkSize * 2, 0.0f);
    }

    voiceTemp.assign ((size_t) chunkSize * 2, 0.0f);
    voiceSends.assign ((size_t) (synth != nullptr ? synth->voiceNum + maxPolyphony * 4 : maxPolyphony * 4), {});

    reverbFx.prepare (sampleRate);
    chorusFx.prepare (sampleRate);
    variationFx.prepare (sampleRate, chunkSize);
    reverbFx.reset();
    chorusFx.reset();
    appliedReverbType = appliedChorusType = appliedVariationType = -1;

    if (synth != nullptr)
    {
        tsf_set_output (synth, TSF_STEREO_INTERLEAVED, (int) sampleRate, 0.0f);
        applyMasterVolume(); // set_output resets the global gain
    }
}

void Mu50Engine::updateEffectTypes() noexcept
{
    const int rev = (effectRaw[0x00].load() << 7) | effectRaw[0x01].load();
    const int cho = (effectRaw[0x20].load() << 7) | effectRaw[0x21].load();
    const int var = (effectRaw[0x40].load() << 7) | effectRaw[0x41].load();

    if (rev != appliedReverbType)
    {
        appliedReverbType = rev;
        reverbOn = reverbFx.setType (rev >> 7, rev & 0x7F);
    }

    if (cho != appliedChorusType)
    {
        appliedChorusType = cho;
        chorusFx.reset();
        const int msb = cho >> 7, lsb = cho & 0x7F;
        chorusOn = msb >= 0x41 && msb <= 0x44;

        if (msb == 0x41) chorusFx.setKind (Mu50Fx::Modulation::Kind::chorus, lsb);
        if (msb == 0x42) chorusFx.setKind (Mu50Fx::Modulation::Kind::celeste, lsb);
        if (msb == 0x43) chorusFx.setKind (Mu50Fx::Modulation::Kind::flanger, lsb);
        if (msb == 0x44) chorusFx.setKind (Mu50Fx::Modulation::Kind::symphonic, lsb);
    }

    if (var != appliedVariationType)
    {
        appliedVariationType = var;
        variationOn = variationFx.setType (var >> 7, var & 0x7F);
    }
}

void Mu50Engine::render (juce::AudioBuffer<float>& buffer, int startSample, int numSamples) noexcept
{
    if (synth == nullptr || partBuffers[0].empty() || numSamples <= 0)
        return;

    updateEffectTypes();

    auto* left  = buffer.getWritePointer (0) + startSample;
    auto* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) + startSample : nullptr;

    while (numSamples > 0)
    {
        const int n = juce::jmin (numSamples, chunkSize);
        renderChunk (left, right, n);
        left += n;
        if (right != nullptr) right += n;
        numSamples -= n;
    }
}

void Mu50Engine::renderChunk (float* left, float* right, int n) noexcept
{
    // 1. Every voice into the buffer of its part (TinySoundFont channel = part).
    for (auto& b : partBuffers)
        std::fill (b.begin(), b.begin() + n * 2, 0.0f);

    partHasSendCut.fill (false);

    for (int i = 0; i < synth->voiceNum; ++i)
    {
        auto* v = synth->voices + i;

        if (v->playingPreset == -1 || v->playingChannel < 0 || v->playingChannel >= numParts)
            continue;

        const int p = v->playingChannel;
        const VoiceSends vs = (size_t) i < voiceSends.size() ? voiceSends[(size_t) i] : VoiceSends {};

        if (vs.rev >= 1.0f && vs.cho >= 1.0f && vs.var >= 1.0f)
        {
            tsf_voice_render (synth, v, partBuffers[(size_t) p].data(), n);
            continue;
        }

        // A drum note with its own (lower) effect sends: render it apart, add it to
        // its part, and remember how much of it must not reach each effect.
        if (! partHasSendCut[(size_t) p])
        {
            partHasSendCut[(size_t) p] = true;
            std::fill (sendCutRev[(size_t) p].begin(), sendCutRev[(size_t) p].begin() + n * 2, 0.0f);
            std::fill (sendCutCho[(size_t) p].begin(), sendCutCho[(size_t) p].begin() + n * 2, 0.0f);
            std::fill (sendCutVar[(size_t) p].begin(), sendCutVar[(size_t) p].begin() + n * 2, 0.0f);
        }

        std::fill (voiceTemp.begin(), voiceTemp.begin() + n * 2, 0.0f);
        tsf_voice_render (synth, v, voiceTemp.data(), n);

        juce::FloatVectorOperations::add (partBuffers[(size_t) p].data(), voiceTemp.data(), n * 2);
        juce::FloatVectorOperations::addWithMultiply (sendCutRev[(size_t) p].data(), voiceTemp.data(), 1.0f - vs.rev, n * 2);
        juce::FloatVectorOperations::addWithMultiply (sendCutCho[(size_t) p].data(), voiceTemp.data(), 1.0f - vs.cho, n * 2);
        juce::FloatVectorOperations::addWithMultiply (sendCutVar[(size_t) p].data(), voiceTemp.data(), 1.0f - vs.var, n * 2);
    }

    // 2. Mix the parts: dry sound, and the sends to the three effects.
    for (auto* bus : { &revL, &revR, &choL, &choR, &varL, &varR })
        std::fill (bus->begin(), bus->begin() + n, 0.0f);

    const bool varSystem = effectRaw[0x5A].load() != 0;
    const int varPart = effectRaw[0x5B].load();

    for (int p = 0; p < numParts; ++p)
    {
        const auto& part = parts[(size_t) p];
        const float* src = partBuffers[(size_t) p].data();

        const float dry = varSystem ? (float) part.dryLevel.load() / 127.0f : 1.0f; // Dry Level: SYS only
        const float rs = (float) part.reverbSend.load() / 127.0f;
        const float cs = (float) part.chorusSend.load() / 127.0f;
        const float vs = varSystem ? (float) part.variationSend.load() / 127.0f : 0.0f;

        // MU50: a part inserted into a Variation set to NO EFFECT gives no sound
        // (THRU lets it through untouched).
        if (! varSystem && varPart == p && effectRaw[0x40].load() == 0)
            continue;

        const bool insertion = ! varSystem && variationOn && varPart == p;

        if (insertion)
        {
            for (int i = 0; i < n; ++i)
            {
                insL[(size_t) i] = src[2 * i];
                insR[(size_t) i] = src[2 * i + 1];
            }

            variationFx.process (insL.data(), insR.data(), n, false);
        }

        for (int i = 0; i < n; ++i)
        {
            const float l = insertion ? insL[(size_t) i] : src[2 * i];
            const float r = insertion ? insR[(size_t) i] : src[2 * i + 1];

            if (right != nullptr)
            {
                left[i]  += l * dry;
                right[i] += r * dry;
            }
            else
            {
                left[i] += 0.5f * (l + r) * dry;
            }

            float rl = l, rr = r, cl = l, cr = r, vl = l, vr = r;

            if (partHasSendCut[(size_t) p])
            {
                rl -= sendCutRev[(size_t) p][(size_t) (2 * i)]; rr -= sendCutRev[(size_t) p][(size_t) (2 * i + 1)];
                cl -= sendCutCho[(size_t) p][(size_t) (2 * i)]; cr -= sendCutCho[(size_t) p][(size_t) (2 * i + 1)];
                vl -= sendCutVar[(size_t) p][(size_t) (2 * i)]; vr -= sendCutVar[(size_t) p][(size_t) (2 * i + 1)];
            }

            revL[(size_t) i] += rl * rs; revR[(size_t) i] += rr * rs;
            choL[(size_t) i] += cl * cs; choR[(size_t) i] += cr * cs;
            varL[(size_t) i] += vl * vs; varR[(size_t) i] += vr * vs;
        }
    }

    // 3. Effects, in the XG order: Variation -> Chorus -> Reverb.
    auto returnGains = [] (int ret, int pan, float& gl, float& gr)
    {
        const float g = (float) ret / 64.0f;
        gl = g * juce::jlimit (0.0f, 1.0f, (127.0f - (float) pan) / 63.0f);
        gr = g * juce::jlimit (0.0f, 1.0f, ((float) pan - 1.0f) / 63.0f);
    };

    auto addTo = [n] (std::vector<float>& dst, const std::vector<float>& src, float gain)
    {
        if (gain > 0.0f)
            juce::FloatVectorOperations::addWithMultiply (dst.data(), src.data(), gain, n);
    };

    float gl = 0.0f, gr = 0.0f;

    auto output = [&] (const std::vector<float>& l, const std::vector<float>& r, float gainL, float gainR)
    {
        if (right != nullptr)
        {
            juce::FloatVectorOperations::addWithMultiply (left, l.data(), gainL, n);
            juce::FloatVectorOperations::addWithMultiply (right, r.data(), gainR, n);
        }
        else
        {
            juce::FloatVectorOperations::addWithMultiply (left, l.data(), 0.5f * gainL, n);
            juce::FloatVectorOperations::addWithMultiply (left, r.data(), 0.5f * gainR, n);
        }
    };

    if (varSystem && variationOn)
    {
        variationFx.process (varL.data(), varR.data(), n, true);
        returnGains (effectRaw[0x56].load(), juce::jmax (1, effectRaw[0x57].load()), gl, gr);
        output (varL, varR, gl, gr);

        const float toRev = (float) effectRaw[0x58].load() / 127.0f;
        const float toCho = (float) effectRaw[0x59].load() / 127.0f;
        addTo (revL, varL, toRev); addTo (revR, varR, toRev);
        addTo (choL, varL, toCho); addTo (choR, varR, toCho);
    }

    if (chorusOn)
    {
        chorusFx.process (choL.data(), choR.data(), n);
        returnGains (chorusReturn.load(), juce::jmax (1, effectRaw[0x2D].load()), gl, gr);
        output (choL, choR, gl, gr);

        const float toRev = (float) effectRaw[0x2E].load() / 127.0f;
        addTo (revL, choL, toRev); addTo (revR, choR, toRev);
    }

    if (reverbOn)
    {
        reverbFx.process (revL.data(), revR.data(), n);
        returnGains (reverbReturn.load(), juce::jmax (1, effectRaw[0x0D].load()), gl, gr);
        output (revL, revR, gl, gr);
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

                    // XG pan "random": each note gets its own place in the stereo image.
                    // (Only the channel's pan for new notes: notes already playing stay where they are.)
                    if (part.pan.load() == 0 && synth->channels != nullptr && p < synth->channels->channelNum)
                        synth->channels->channels[p].panOffset = randomPan.nextFloat() - 0.5f;

                    // Remembered even for a muted drum note, so it can still be
                    // chosen on the Drum Setup page by playing it.
                    lastNoteOn[(size_t) p] = d1;
                    noteOnCount[(size_t) p].fetch_add (1);

                    // Drum Setup: a drum note can be set not to receive note-on.
                    if (part.isDrum() && getDrumRaw (getDrumSetupOfPart (p), d1, 0x0A) == 0)
                        break;

                    playingKey[(size_t) p][(size_t) d1] = (juce::int8) key;
                    const unsigned int firstPlayIndex = synth->voicePlayIndex;
                    tsf_channel_note_on (synth, p, key, (float) d2 / 127.0f);

                    if (part.isDrum())
                        applyDrumNote (p, key, firstPlayIndex);
                    else
                        clearVoiceSends (p, firstPlayIndex);

                    meterVelocity[(size_t) p] = d2;
                    break;
                }
                [[fallthrough]]; // note-on with velocity 0 = note-off

            case 0x80:
            {
                auto& k = playingKey[(size_t) p][(size_t) d1];

                if (part.isDrum() && getDrumRaw (getDrumSetupOfPart (p), d1, 0x09) == 0)
                    break; // this drum note ignores note-off: it plays to its end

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

    // GS Reset (TG300B mode): F0 41 dd 42 12 40 00 7F 00 41 F7
    if (n >= 11 && d[1] == 0x41 && d[3] == 0x42 && d[4] == 0x12
        && d[5] == 0x40 && d[6] == 0x00 && d[7] == 0x7F && d[8] == 0x00)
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

        // Consecutive bytes go to consecutive addresses (effect type MSB/LSB,
        // detune nibbles, master tune nibbles...).
        for (int i = 0; i < numData; ++i)
            setXgParameter (hh, mm, ll + i, d[7 + i]);
    }
}

void Mu50Engine::setXgParameter (int hh, int mm, int ll, int value) noexcept
{
    if (hh == 0x00 && mm == 0x00)          // System
    {
        if (ll < 0x7E)
            systemRaw[(size_t) ll] = value;

        switch (ll)
        {
            case 0x04: masterVolume = value; applyMasterVolume(); break;
            case 0x06: masterTranspose = juce::jlimit (0x28, 0x58, value); break;
            case 0x7E: resetAll(); break;  // XG System On
            case 0x7F: resetAll(); break;  // All Parameter Reset
            case 0x00: case 0x01: case 0x02: case 0x03:      // master tune nibbles
                for (int p = 0; p < numParts; ++p)
                    applyTuning (p);
                break;
            default: break;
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
        effectRaw[(size_t) (ll & 0x7F)] = value;

        switch (ll)
        {
            case 0x0C: reverbReturn = value; break;
            case 0x2C: chorusReturn = value; break;
            case 0x56: variationReturn = value; break;
            default: break; // effect sound: later step
        }
        return;
    }

    if ((hh == 0x30 || hh == 0x31) && mm < 128 && ll < numDrumParams)   // Drum Setup
    {
        drumRaw[(size_t) (hh & 1)][(size_t) mm][(size_t) ll] = value;
        return;
    }
}

void Mu50Engine::setMultiPartParameter (int p, int ll, int value) noexcept
{
    auto& part = parts[(size_t) p];
    partRaw[(size_t) p][(size_t) (ll & 0x7F)] = value;

    switch (ll)
    {
        case 0x09:
        case 0x0A: applyTuning (p); break;
        case 0x23: applyPitchBendRange (p); break;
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
        default: break; // filter, EG, vibrato...: stored for the panel, not heard yet
    }
}

//==============================================================================
void Mu50Engine::applyMutes() noexcept
{
    if (resetRequested.exchange (false))
        resetAll();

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
    resetEffectAndSystemDefaults();
    resetDrumSetup();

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
    resetRawDefaults (p);

    playingKey[(size_t) p].fill (-1);

    if (synth == nullptr)
        return;

    tsf_channel_sounds_off_all (synth, p);
    tsf_channel_midi_control (synth, p, 121, 0); // reset controllers
    tsf_channel_set_pitchwheel (synth, p, 8192);
    applyVoice (p);
    applyVolume (p);
    applyPan (p);
    applyTuning (p);
    applyPitchBendRange (p);
}

void Mu50Engine::resetRawDefaults (int p) noexcept
{
    for (int ll = 0; ll < 128; ++ll)
        partRaw[(size_t) p][(size_t) ll] = partDefault (p, ll);
}

void Mu50Engine::resetEffectAndSystemDefaults() noexcept
{
    for (auto& v : effectRaw) v = 0;
    for (auto& v : systemRaw) v = 0;

    // Master tune 00 04 00 00 = 0 cents, master volume 127, transpose 0
    systemRaw[0x01] = 0x04;
    systemRaw[0x04] = 127;
    systemRaw[0x06] = 0x40;

    // Reverb Hall1, Chorus Chorus1, Variation Delay L,C,R
    effectRaw[0x00] = 0x01; effectRaw[0x0C] = 0x40; effectRaw[0x0D] = 0x40;
    effectRaw[0x20] = 0x41; effectRaw[0x2C] = 0x40; effectRaw[0x2D] = 0x40;
    effectRaw[0x40] = 0x05; effectRaw[0x56] = 0x40; effectRaw[0x57] = 0x40;
    effectRaw[0x5A] = 0x00;  // insertion
    effectRaw[0x5B] = 0x7F;  // variation part: off
}

void Mu50Engine::applyTuning (int p) noexcept
{
    if (synth == nullptr)
        return;

    // Master tune: 4 nibbles, 0x0400 = 0, 1 step = 0.1 cent.
    const int mt = (systemRaw[0].load() << 12) | (systemRaw[1].load() << 8)
                 | (systemRaw[2].load() << 4) | systemRaw[3].load();
    const double masterCents = (mt - 1024) * 0.1;

    // Detune: 2 nibbles, 0x80 = 0, 1 step = 0.1 Hz (taken at A = 440 Hz).
    const int dt = (partRaw[(size_t) p][0x09].load() << 4) | partRaw[(size_t) p][0x0A].load();
    const double hz = (dt - 128) * 0.1;
    const double detuneCents = 1200.0 * std::log2 ((440.0 + hz) / 440.0);

    tsf_channel_set_tuning (synth, p, (float) ((masterCents + detuneCents) / 100.0));
}

void Mu50Engine::applyPitchBendRange (int p) noexcept
{
    if (synth != nullptr)
        tsf_channel_set_pitchrange (synth, p, (float) juce::jlimit (0, 24, partRaw[(size_t) p][0x23].load() - 0x40));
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
        // XG kits: SoundFont bank 127 (126 = SFX kits) when the bank has them,
        // otherwise the standard percussion bank 128 (GS-style SoundFonts).
        const int xgBank = msb == 126 ? 126 : 127;

        if (tsf_get_presetindex (synth, xgBank, program) >= 0)
            tsf_channel_set_bank_preset (synth, p, xgBank, program);
        else if (tsf_get_presetindex (synth, 128, program) >= 0)
            tsf_channel_set_bank_preset (synth, p, 128, program);
        else if (tsf_get_presetindex (synth, xgBank, 0) >= 0)
            tsf_channel_set_bank_preset (synth, p, xgBank, 0);   // unknown kit: Standard Kit
        else
            tsf_channel_set_bank_preset (synth, p, 128, 0);
        return;
    }

    // XG SFX voices: bank MSB 64.
    if (msb == 64 && tsf_get_presetindex (synth, 64, program) >= 0)
    {
        tsf_channel_set_bank_preset (synth, p, 64, program);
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

std::vector<int> Mu50Engine::getSoundFontBanks() const
{
    std::vector<int> banks;

    if (synth == nullptr)
        return banks;

    for (int i = 0; i < synth->presetNum; ++i)
    {
        const int b = synth->presets[i].bank;

        if (std::find (banks.begin(), banks.end(), b) == banks.end())
            banks.push_back (b);
    }

    std::sort (banks.begin(), banks.end());
    return banks;
}

juce::String Mu50Engine::getPresetName (int bank, int program) const
{
    if (synth == nullptr)
        return {};

    const char* name = tsf_bank_get_presetname (synth, bank, program);
    return name != nullptr ? juce::String (name).trim() : juce::String();
}

juce::String Mu50Engine::getDrumSoundName (int p, int key) const
{
    if (synth == nullptr || synth->channels == nullptr || p >= synth->channels->channelNum)
        return {};

    const int index = synth->channels->channels[p].presetIndex;

    if (index < 0 || index >= synth->presetNum)
        return {};

    const auto& preset = synth->presets[index];
    const auto it = drumNames.find (preset.bank * 128 + preset.preset);
    return it != drumNames.end() ? it->second[(size_t) (key & 0x7F)] : juce::String();
}

//==============================================================================
int Mu50Engine::drumDefault (int ll) noexcept
{
    switch (ll)
    {
        case 0x00: case 0x01: return 0x40;           // pitch coarse / fine: 0
        case 0x02: return 0x7F;                      // level
        case 0x03: return 0;                         // alternate group: off
        case 0x04: return 0x40;                      // pan (as in the kit)
        case 0x05: case 0x06: case 0x07: return 0x7F; // effect sends: all of the part's send
        case 0x08: return 1;                         // key assign: multi
        case 0x09: return 0;                         // receive note off: off (drums play out)
        case 0x0A: return 1;                         // receive note on
        default:   return 0x40;                      // filter / EG offsets
    }
}

void Mu50Engine::resetDrumSetup() noexcept
{
    for (auto& setup : drumRaw)
        for (auto& note : setup)
            for (int ll = 0; ll < numDrumParams; ++ll)
                note[(size_t) ll] = drumDefault (ll);
}

// A voice slot used before by a drum note with its own sends: back to full sends.
void Mu50Engine::clearVoiceSends (int p, unsigned int firstPlayIndex) noexcept
{
    for (int i = 0; i < synth->voiceNum && (size_t) i < voiceSends.size(); ++i)
    {
        const auto* v = synth->voices + i;

        if (v->playingPreset != -1 && v->playingChannel == p && v->playIndex >= firstPlayIndex)
            voiceSends[(size_t) i] = {};
    }
}

void Mu50Engine::applyDrumNote (int p, int key, unsigned int firstPlayIndex) noexcept
{
    const int setup = getDrumSetupOfPart (p);
    auto raw = [&] (int ll) { return getDrumRaw (setup, key, ll); };

    const double cents = (raw (0x00) - 0x40) * 100.0 + (raw (0x01) - 0x40);
    const float gainDB = raw (0x02) >= 127 ? 0.0f : 20.0f * std::log10 (juce::jmax (1, raw (0x02)) / 127.0f);
    const int pan = raw (0x04);
    const bool panChanged = pan != 0x40;

    for (int i = 0; i < synth->voiceNum; ++i)
    {
        auto* v = synth->voices + i;

        if (v->playingPreset == -1 || v->playingChannel != p || v->playIndex < firstPlayIndex)
            continue;

        v->pitchInputTimecents += cents;
        v->noteGainDB += gainDB;

        if (panChanged)
        {
            const float pos = pan == 0 ? randomPan.nextFloat() : (float) (pan - 1) / 126.0f; // 0 = left .. 1 = right
            v->panFactorLeft  = std::sqrt (1.0f - pos);
            v->panFactorRight = std::sqrt (pos);
        }

        if ((size_t) i < voiceSends.size())
            voiceSends[(size_t) i] = { raw (0x05) / 127.0f, raw (0x06) / 127.0f, raw (0x07) / 127.0f };
    }
}
