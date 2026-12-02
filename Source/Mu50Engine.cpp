#include <algorithm>
#include "Mu50Engine.h"
#include "Mu50EffectParams.h"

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
            case 0x59: return 0x10;                    // AC1 controller number: CC 16
            case 0x60: return 0x11;                    // AC2 controller number: CC 17
            case 0x23: return 0x42;                    // pitch bend: +2 semitones
            case 0x6D: return 1;                       // velocity limit low
            case 0x6E: return 127;
            default:
                if ((ll >= 0x15 && ll <= 0x1F) || (ll >= 0x24 && ll <= 0x26) || (ll >= 0x69 && ll <= 0x6C)
                    || (ll >= 0x4D && ll <= 0x4F) || (ll >= 0x53 && ll <= 0x55) || (ll >= 0x5A && ll <= 0x5C) || (ll >= 0x61 && ll <= 0x63))
                    return 0x40;                       // offsets and +/- controls (incl. aftertouch / AC1 pitch/filter/amp)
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
    if (mainSynth != nullptr)
        tsf_close (mainSynth);

    if (gsSynth != nullptr)
        tsf_close (gsSynth);
}

bool Mu50Engine::hasXgLayout (tsf* sf) noexcept
{
    // An XG SoundFont numbers its variation banks the XG way (bank = LSB) and has
    // XG-only banks (64 SFX, 126 SFX kits). Its bank numbers then mean nothing in GS.
    for (int prg = 0; prg < 128; ++prg)
        if (tsf_get_presetindex (sf, 64, prg) >= 0 || tsf_get_presetindex (sf, 126, prg) >= 0)
            return true;

    return false;
}

bool Mu50Engine::loadGs (const juce::File& soundFont)
{
    jassert (gsSynth == nullptr && mainSynth != nullptr);
    auto* sf = tsf_load_filename (soundFont.getFullPathName().toRawUTF8());

    if (sf == nullptr)
        return false;

    if (hasXgLayout (sf))
    {
        tsf_close (sf);   // not a GS bank
        return false;
    }

    gsDrumNames = Sf2DrumNames::read (soundFont, 120);
    tsf_set_max_voices (sf, maxPolyphony * 2);
    tsf_set_output (sf, TSF_STEREO_INTERLEAVED, juce::roundToInt (outputSampleRate > 0 ? outputSampleRate : 44100.0), 0.0f);
    gsSoundFontName = soundFont.getFileNameWithoutExtension();
    gsSynth = sf;
    return true;
}

tsf* Mu50Engine::synthForMode() const noexcept
{
    // GS modes: TG300B, and C/M (its MT-32 sounds map to GM, its kit is the GS CM-64 kit).
    const int mode = soundMode.load();
    return (mode == tg300bMode || mode == cmMode) && gsSynth != nullptr ? gsSynth : mainSynth;
}

void Mu50Engine::followModeSoundFont() noexcept
{
    auto* wanted = synthForMode();

    if (wanted == synth || wanted == nullptr)
        return;

    // Cut what the old SoundFont plays, then set every part up again on the new one.
    // Kill its voices outright: a fast release would leave them frozen in the
    // old SoundFont, and they would burst out on the next switch back.
    tsf* old = synth.load();
    for (int p = 0; p < numParts; ++p)
        tsf_channel_sounds_off_all (old, p);

    for (int i = 0; i < old->voiceNum; ++i)
        old->voices[i].playingPreset = -1;

    std::fill (voiceOrigin.begin(), voiceOrigin.end(), nullptr);
    synth = wanted;
    xgLayout = synth == mainSynth ? mainXgLayout : false;
    applyMasterVolume();

    for (int p = 0; p < numParts; ++p)
    {
        playingKey[(size_t) p].fill (-1);
        tsf_channel_sounds_off_all (synth, p);
        tsf_channel_midi_control (synth, p, 121, 0);
        tsf_channel_set_pitchwheel (synth, p, 8192);
        applyVoice (p);
        applyVolume (p);
        applyPan (p);
        applyTuning (p);
        applyPitchBendRange (p);
    }
}

bool Mu50Engine::load (const juce::File& soundFont)
{
    jassert (synth == nullptr);

    synth = mainSynth = tsf_load_filename (soundFont.getFullPathName().toRawUTF8());

    if (synth == nullptr)
        return false;

    soundFontName = soundFont.getFileNameWithoutExtension();
    drumNames = Sf2DrumNames::read (soundFont, 120); // drum kit banks: 126-128

    xgLayout = mainXgLayout = hasXgLayout (synth);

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
    voiceSends.assign ((size_t) (synth != nullptr ? synth.load()->voiceNum + maxPolyphony * 4 : maxPolyphony * 4), {});
    voiceRegionStore.assign (voiceSends.size() * sizeof (tsf_region), 0);
    voiceOrigin.assign (voiceSends.size(), nullptr);
    voiceGlideCents.assign (voiceSends.size(), 0.0f);
    voiceGlideStep.assign (voiceSends.size(), 0.0f);
    voiceExtraCents.assign (voiceSends.size(), 0.0f);
    voicePressureDB.assign (voiceSends.size(), 0.0f);
    outputSampleRate = sampleRate;

    reverbFx.prepare (sampleRate);
    chorusFx.prepare (sampleRate);
    variationFx.prepare (sampleRate, chunkSize);
    reverbFx.reset();
    chorusFx.reset();
    appliedReverbType = appliedChorusType = appliedVariationType = -1;

    for (auto* sf : { mainSynth, gsSynth })
        if (sf != nullptr)
            tsf_set_output (sf, TSF_STEREO_INTERLEAVED, (int) sampleRate, 0.0f);

    if (synth != nullptr)
        applyMasterVolume(); // set_output resets the global gain
}

void Mu50Engine::loadEffectDefaults (int block) noexcept
{
    using namespace Mu50FxParams;
    const auto b = block == 0 ? Block::reverb : block == 1 ? Block::chorus : Block::variation;
    const int typeAddress = block * 0x20;

    for (const auto& prm : paramsFor (b, effectRaw[(size_t) typeAddress].load(), effectRaw[(size_t) typeAddress + 1].load()))
    {
        const int a = address (b, prm.number);

        if (isTwoByte (b, prm.number))
        {
            effectRaw[(size_t) a] = (prm.def >> 7) & 0x7F;
            effectRaw[(size_t) a + 1] = prm.def & 0x7F;
        }
        else
        {
            effectRaw[(size_t) a] = prm.def;
        }
    }

    effectParamsDirty = true;
}

// Current value of an effect parameter (number 1..16) of a block, kept in the
// parameter's range (a SysEx can send anything, e.g. only the MSB of a
// two-byte value: a feedback far out of range would make the delay explode).
int Mu50Engine::getEffectParam (int block, int number) const noexcept
{
    using namespace Mu50FxParams;
    const auto b = block == 0 ? Block::reverb : block == 1 ? Block::chorus : Block::variation;
    const int a = address (b, number);

    int v = isTwoByte (b, number) ? (effectRaw[(size_t) a].load() << 7) | effectRaw[(size_t) a + 1].load()
                                  : effectRaw[(size_t) a].load();

    const int typeAddress = block * 0x20;

    for (const auto& prm : paramsFor (b, effectRaw[(size_t) typeAddress].load(), effectRaw[(size_t) typeAddress + 1].load()))
        if (prm.number == number)
            return juce::jlimit (prm.min, prm.max, v);

    return v;
}

void Mu50Engine::clearEffects() noexcept
{
    reverbFx.reset();
    chorusFx.reset();
    variationFx.reset();

    if (synth != nullptr)                 // and the voices, in case one went wild
        for (int p = 0; p < numParts; ++p)
            tsf_channel_sounds_off_all (synth, p);
}

void Mu50Engine::applyEffectParams() noexcept
{
    using namespace Mu50FxParams;

    auto applyReverb = [this] (Mu50Fx::Reverb& fx, int block, int msb, int lsb)
    {
        const auto b = block == 0 ? Block::reverb : Block::variation;
        const auto& list = paramsFor (b, msb, lsb);

        if (list.empty())
            return;

        const float defaultTime = revTimeSeconds (list[0].def);
        fx.setParams (revTimeSeconds (getEffectParam (block, 1)) / defaultTime,
                      (float) getEffectParam (block, 2) / 10.0f,
                      initDelayMs (getEffectParam (block, 3)),
                      hpfHz (getEffectParam (block, 4)),
                      lpfHz (getEffectParam (block, 5)));
    };

    auto applyModulation = [this] (Mu50Fx::Modulation& fx, int block)
    {
        fx.setParams (lfoHz (getEffectParam (block, 1)),
                      (float) getEffectParam (block, 2) * 0.05f,
                      0.9f * (float) (getEffectParam (block, 3) - 64) / 64.0f,
                      offsetMs (getEffectParam (block, 4)));
    };

    const int revMsb = effectRaw[0x00].load(), choMsb = effectRaw[0x20].load(), varMsb = effectRaw[0x40].load();

    if (revMsb != 0)
        applyReverb (reverbFx, 0, revMsb, effectRaw[0x01].load());

    if (choMsb >= 0x41 && choMsb <= 0x44)
        applyModulation (chorusFx, 1);

    std::array<int, 16> v {};

    for (int i = 0; i < 16; ++i)
        v[(size_t) i] = getEffectParam (2, i + 1);

    variationFx.setParams (v.data());

    if (varMsb >= 0x41 && varMsb <= 0x44)
        applyModulation (variationFx.getModulation(), 2);
    else if (varMsb != 0 && ! paramsFor (Block::variation, varMsb, effectRaw[0x41].load()).empty()
             && paramsFor (Block::variation, varMsb, effectRaw[0x41].load())[0].unit == Unit::revTime)
        applyReverb (variationFx.getReverb(), 2, varMsb, effectRaw[0x41].load());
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

    if (effectParamsDirty.exchange (false))
        applyEffectParams();
}

void Mu50Engine::render (juce::AudioBuffer<float>& buffer, int startSample, int numSamples) noexcept
{
    if (synth == nullptr || partBuffers[0].empty() || numSamples <= 0)
        return;

    followModeSoundFont();   // a mode restored with the project, for instance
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
    advancePortamento (n);

    // 1. Every voice into the buffer of its part (TinySoundFont channel = part).
    for (auto& b : partBuffers)
        std::fill (b.begin(), b.begin() + n * 2, 0.0f);

    partHasSendCut.fill (false);

    for (int i = 0; i < synth.load()->voiceNum; ++i)
    {
        auto* v = synth.load()->voices + i;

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
void Mu50Engine::handleMidi (const juce::uint8* data, int size, bool fromPanel) noexcept
{
    if (size <= 0)
        return;

    currentFromPanel = fromPanel;

    if (data[0] == 0xF0)
    {
        // UTIL > System: RcvGMExcl (GM / XG System On, GS Reset) and RcvSysExcl (the rest).
        const bool isSystemOn = (size >= 6 && data[1] == 0x7E && data[3] == 0x09)
                             || (size >= 9 && data[1] == 0x43 && data[3] == 0x4C && data[4] == 0 && data[5] == 0 && data[6] == 0x7E)
                             || (size >= 11 && data[1] == 0x41);

        if (! fromPanel && ! (isSystemOn ? settings[rcvGmExcl].load() : settings[rcvSysExcl].load()))
            return;

        handleSysEx (data, size);
    }
    else if (! fromPanel && ! settings[rcvBankSel].load() && (data[0] & 0xF0) == 0xB0 && size > 1 && (data[1] == 0 || data[1] == 32))
        return; // RcvBankSel off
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

    const bool perform = soundMode.load() == performMode;

    for (int p = 0; p < numParts; ++p)
    {
        auto& part = parts[(size_t) p];

        if (perform)
        {
            const int pc = performChannel.load();

            if (p >= performParts || part.receiveChannel.load() == 0x7F || (pc < 16 && pc != channel))
                continue;
        }
        else if (part.receiveChannel.load() != channel)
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
                    if (part.pan.load() == 0 && synth.load()->channels != nullptr && p < synth.load()->channels->channelNum)
                        synth.load()->channels->channels[p].panOffset = randomPan.nextFloat() - 0.5f;

                    // Remembered even for a muted drum note, so it can still be
                    // chosen on the Drum Setup page by playing it.
                    lastNoteOn[(size_t) p] = d1;
                    noteOnCount[(size_t) p].fetch_add (1);

                    // Drum Setup: a drum note can be set not to receive note-on.
                    if (part.isDrum() && getDrumRaw (getDrumSetupOfPart (p), d1, 0x0A) == 0)
                        break;

                    // Note Limit and Velocity Limit: the part answers only inside them.
                    const auto& pr = partRaw[(size_t) p];

                    if (d1 < pr[0x0F].load() || d1 > pr[0x10].load() || d2 < pr[0x6D].load() || d2 > pr[0x6E].load())
                        break;

                    // Velocity Sense: depth (slope, 64 = normal) and offset (64 = none).
                    // A low offset can leave a note silent, as on the real unit.
                    int velocity = juce::jmin (127, (d2 * pr[0x0C].load()) / 64 + pr[0x0D].load() - 64);

                    if (softPedal[(size_t) p])
                        velocity = juce::jmax (1, (velocity * 3) / 4);   // Soft pedal

                    if (velocity < 1)
                        break;

                    if (part.isDrum())
                        cutDrumNotes (p, d1);

                    playingKey[(size_t) p][(size_t) d1] = (juce::int8) key;
                    keyHeld[(size_t) p].set ((size_t) d1);
                    sostenutoDeferred[(size_t) p].reset ((size_t) d1);
                    keyPressure[(size_t) p][(size_t) key] = 0;
                    const unsigned int firstPlayIndex = synth.load()->voicePlayIndex;
                    tsf_channel_note_on (synth, p, key, (float) velocity / 127.0f);

                    if (part.isDrum())
                        applyDrumNote (p, key, firstPlayIndex);
                    else
                        clearVoiceSends (p, firstPlayIndex);

                    startNewVoices (p, firstPlayIndex);

                    if (! part.isDrum())
                    {
                        // Portamento Control (CC84): this note glides from the given key,
                        // even with the Portamento switch off.
                        if (const int from = portaControlKey[(size_t) p]; from >= 0)
                        {
                            portaControlKey[(size_t) p] = -1;
                            portaFromKey[(size_t) p] = from;
                            startPortamento (p, key, firstPlayIndex, true);
                        }
                        else
                            startPortamento (p, key, firstPlayIndex);
                    }

                    meterVelocity[(size_t) p] = d2;
                    break;
                }
                [[fallthrough]]; // note-on with velocity 0 = note-off

            case 0x80:
            {
                keyHeld[(size_t) p].reset ((size_t) d1);

                if (part.isDrum() && getDrumRaw (getDrumSetupOfPart (p), d1, 0x09) == 0)
                    break; // this drum note ignores note-off: it plays to its end

                // Sostenuto: a note held when the pedal went down waits for the pedal.
                if (sostenuto[(size_t) p] && sostenutoKeys[(size_t) p].test ((size_t) d1))
                {
                    sostenutoDeferred[(size_t) p].set ((size_t) d1);
                    break;
                }

                releaseKey (p, d1);
                break;
            }

            case 0xD0:   // channel aftertouch
                channelPressure[(size_t) p] = d1;
                applyVolume (p);
                refreshPart (p);
                reapplyExtraPitch (p);
                break;

            case 0xA0:   // polyphonic aftertouch, on the key as it sounds
            {
                const int k = playingKey[(size_t) p][(size_t) d1];
                keyPressure[(size_t) p][(size_t) (k >= 0 ? k : d1)] = (juce::uint8) d2;
                refreshPart (p);
                reapplyExtraPitch (p);
                break;
            }

            case 0xB0:
                // Assignable controller AC1: the CC chosen for the part (08 nn 59,
                // CC 16 by default, e.g. 2 for a breath controller) drives the
                // AC1 depths (5A-5F), like aftertouch does.
                if (d1 == partRaw[(size_t) p][0x59].load() && ac1Value[(size_t) p] != d2)
                {
                    ac1Value[(size_t) p] = d2;
                    applyVolume (p);
                    refreshPart (p);
                    reapplyExtraPitch (p);
                }

                // AC2 the same way (08 nn 60, CC 17 by default; depths 61-66).
                if (d1 == partRaw[(size_t) p][0x60].load() && ac2Value[(size_t) p] != d2)
                {
                    ac2Value[(size_t) p] = d2;
                    applyVolume (p);
                    refreshPart (p);
                    reapplyExtraPitch (p);
                }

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
                    case 1:   modWheel[(size_t) p] = d2; refreshPart (p); break;
                    case 66:  // Sostenuto
                    {
                        const bool down = d2 >= 64;

                        if (down && ! sostenuto[(size_t) p])
                            sostenutoKeys[(size_t) p] = keyHeld[(size_t) p];

                        if (! down && sostenuto[(size_t) p])
                        {
                            for (int key = 0; key < 128; ++key)
                                if (sostenutoDeferred[(size_t) p].test ((size_t) key))
                                    releaseKey (p, key);

                            sostenutoDeferred[(size_t) p].reset();
                            sostenutoKeys[(size_t) p].reset();
                        }

                        sostenuto[(size_t) p] = down;
                        break;
                    }
                    case 67:  softPedal[(size_t) p] = d2 >= 64; break;  // Soft
                    case 84:  portaControlKey[(size_t) p] = d2; break; // Portamento Control: source key
                    case 5:   setMultiPartParameter (p, 0x68, d2); break;          // portamento time
                    case 65:  setMultiPartParameter (p, 0x67, d2 >= 64 ? 1 : 0); break; // portamento switch
                    // XG sound controllers: the same as the part's EDIT settings
                    case 71:  setMultiPartParameter (p, 0x19, d2); break; // resonance
                    case 72:  setMultiPartParameter (p, 0x1C, d2); break; // release time
                    case 73:  setMultiPartParameter (p, 0x1A, d2); break; // attack time
                    case 74:  setMultiPartParameter (p, 0x18, d2); break; // brightness = cutoff
                    case 99:  nrpnMsb[(size_t) p] = d2; rpnMsb[(size_t) p] = rpnLsb[(size_t) p] = -1; tsf_channel_midi_control (synth, p, d1, d2); break;
                    case 98:  nrpnLsb[(size_t) p] = d2; rpnMsb[(size_t) p] = rpnLsb[(size_t) p] = -1; tsf_channel_midi_control (synth, p, d1, d2); break;
                    case 101: rpnMsb[(size_t) p] = d2; nrpnMsb[(size_t) p] = nrpnLsb[(size_t) p] = -1; tsf_channel_midi_control (synth, p, d1, d2); break;
                    case 100: rpnLsb[(size_t) p] = d2; nrpnMsb[(size_t) p] = nrpnLsb[(size_t) p] = -1; tsf_channel_midi_control (synth, p, d1, d2); break;
                    case 6:
                        if (nrpnMsb[(size_t) p] >= 0 && nrpnLsb[(size_t) p] >= 0)
                            handleNrpnData (p, d2);
                        else if (rpnMsb[(size_t) p] == 0 && rpnLsb[(size_t) p] == 0)
                            // RPN 0, pitch bend range: the same as the part's PB Pitch setting,
                            // so the panel shows it
                            setMultiPartParameter (p, 0x23, 0x40 + juce::jlimit (0, 24, d2));
                        else
                        {
                            tsf_channel_midi_control (synth, p, d1, d2); // RPN: pitch bend range, tuning
                            reapplyExtraPitch (p);
                        }
                        break;
                    case 38:  // Data Entry LSB: no cents for RPN 0 (PB Pitch is in semitones)
                        if (! (rpnMsb[(size_t) p] == 0 && rpnLsb[(size_t) p] == 0))
                            tsf_channel_midi_control (synth, p, d1, d2);
                        break;
                    case 121: modWheel[(size_t) p] = 0; channelPressure[(size_t) p] = 0; ac1Value[(size_t) p] = 0; ac2Value[(size_t) p] = 0; applyVolume (p); refreshPart (p); tsf_channel_midi_control (synth, p, d1, d2); reapplyExtraPitch (p); break;
                    // Mode messages: like every MIDI receiver, they also act as All Notes Off.
                    // Omni On / Off don't change the reception (XG: each part has its Rcv CH).
                    case 124:
                    case 125: tsf_channel_note_off_all (synth, p); break;
                    case 126: part.monoPoly = 0; tsf_channel_note_off_all (synth, p); break;
                    case 127: part.monoPoly = 1; tsf_channel_note_off_all (synth, p); break;
                    default:  tsf_channel_midi_control (synth, p, d1, d2); break; // sustain, RPN, all notes off...
                }
                break;

            case 0xC0:
                part.program = d1;
                applyVoice (p);
                break;

            case 0xE0:
                tsf_channel_set_pitchwheel (synth, p, d1 | (d2 << 7));
                reapplyExtraPitch (p);
                break;

            default:
                break; // aftertouch: not emulated yet
        }
    }
}

void Mu50Engine::handleSysEx (const juce::uint8* d, int n) noexcept
{
    // GM System On: F0 7E <dev> 09 01 F7
    // GM System On: back to XG mode (MU50 MIDI data, 2.1.3.1), ignored in C/M mode.
    if (n >= 6 && d[1] == 0x7E && d[3] == 0x09 && d[4] == 0x01)
    {
        if (soundMode.load() == cmMode && ! currentFromPanel)
            return;

        if (! currentFromPanel)
            soundMode = xgMode;

        systemOnReceived (resetGm);
        return;
    }

    // Disk Orchestra On: F0 43 73 01 14 F7 puts the unit in DOC mode (2.1.6.2).
    if (n >= 6 && d[1] == 0x43 && d[2] == 0x73 && d[3] == 0x01 && d[4] == 0x14)
    {
        soundMode = docMode;
        systemOnReceived (resetDoc);
        return;
    }

    // Universal Master Volume: F0 7F <dev> 04 01 ll mm F7
    if (n >= 8 && d[1] == 0x7F && d[3] == 0x04 && d[4] == 0x01)
    {
        masterVolume = d[6] & 0x7F;
        systemRaw[0x04] = masterVolume.load();
        applyMasterVolume();
        return;
    }

    // XG bulk dump: F0 43 0n 4C bh bl hh mm ll data... cs F7
    if (n >= 11 && d[1] == 0x43 && (d[2] & 0xF0) == 0x00 && d[3] == 0x4C && d[n - 1] == 0xF7)
    {
        const int dev = deviceNumber.load();

        if (dev != 16 && (d[2] & 0x0F) != dev)
            return;

        const int count = (d[4] << 7) | d[5];
        const int hh = d[6], mm = d[7], ll = d[8];

        if (count <= 0 || 9 + count + 2 > n)
            return; // incomplete

        int sum = 0;

        for (int i = 4; i < 9 + count + 1; ++i)
            sum += d[i];

        if ((sum & 0x7F) != 0)
            return; // bad checksum: ignored, like the real unit

        if (hh == 0x06 || hh == 0x07)
        {
            handleDisplay (hh, d + 9, count);
            return;
        }

        for (int i = 0; i < count && ll + i < 128; ++i)
            setXgParameter (hh, mm, ll + i, d[9 + i]);

        return;
    }

    // GS Reset: F0 41 dd 42 12 40 00 7F 00 41 F7. From a song, it puts the
    // unit in TG300B mode (GS compatible) first.
    if (n >= 11 && d[1] == 0x41 && d[3] == 0x42 && d[4] == 0x12
        && d[5] == 0x40 && d[6] == 0x00 && d[7] == 0x7F && d[8] == 0x00)
    {
        if (! currentFromPanel)
            soundMode = tg300bMode;

        systemOnReceived (resetGs);
        return;
    }

    // Other GS parameters (Roland DT1: F0 41 dd 42 12 a1 a2 a3 data... sum F7),
    // in TG300B mode only.
    if (n >= 11 && d[1] == 0x41 && d[3] == 0x42 && d[4] == 0x12 && d[n - 1] == 0xF7)
    {
        if (soundMode.load() != tg300bMode)
            return;

        int sum = 0;

        for (int i = 5; i < n - 1; ++i)
            sum += d[i];

        if ((sum & 0x7F) != 0)
            return; // bad checksum

        handleGsParameter ((d[5] << 16) | (d[6] << 8) | d[7], d + 8, n - 10);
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

        if (hh == 0x06 || hh == 0x07)
        {
            handleDisplay (hh, d + 7, numData);
            return;
        }

        // Consecutive bytes go to consecutive addresses (effect type MSB/LSB,
        // detune nibbles, master tune nibbles...).
        for (int i = 0; i < numData; ++i)
            setXgParameter (hh, mm, ll + i, d[7 + i]);
    }
}

// TG300B mode: the most used GS parameters, turned into their XG equivalents.
void Mu50Engine::handleGsParameter (int address, const juce::uint8* data, int count) noexcept
{
    for (int i = 0; i < count; ++i)
    {
        const int a = address + i, v = data[i] & 0x7F;
        const int a1 = (a >> 16) & 0x7F, a2 = (a >> 8) & 0x7F, a3 = a & 0x7F;

        if (a1 != 0x40)
            continue;

        if (a2 == 0x00)                      // system
        {
            if (a3 == 0x04) setXgParameter (0x00, 0x00, 0x04, v);          // master volume
            if (a3 == 0x05) setXgParameter (0x00, 0x00, 0x06, v);          // master key shift
            continue;
        }

        if (a2 == 0x01)                      // effects (macros)
        {
            static const int reverbs[8][2] = { {2,0}, {2,1}, {2,2}, {1,0}, {1,1}, {4,0}, {2,0}, {2,1} };
            static const int choruses[8][2] = { {0x41,0}, {0x41,1}, {0x41,2}, {0x41,0}, {0x41,2}, {0x43,0}, {0x42,0}, {0x42,1} };

            switch (a3)
            {
                case 0x30: setXgParameter (0x02, 0x01, 0x00, reverbs[v & 7][0]); setXgParameter (0x02, 0x01, 0x01, reverbs[v & 7][1]); break;
                case 0x33: setXgParameter (0x02, 0x01, 0x0C, v); break;    // reverb level -> return
                case 0x38: setXgParameter (0x02, 0x01, 0x20, choruses[v & 7][0]); setXgParameter (0x02, 0x01, 0x21, choruses[v & 7][1]); break;
                case 0x3A: setXgParameter (0x02, 0x01, 0x2C, v); break;    // chorus level -> return
                default: break;
            }
            continue;
        }

        if (a2 >= 0x10 && a2 <= 0x1F)        // part blocks: 1x = part 10 for x = 0, x for 1-9, x + 1 for A-F
        {
            const int x = a2 & 0x0F;
            const int p = x == 0 ? 9 : x <= 9 ? x - 1 : x;
            auto& part = parts[(size_t) p];

            switch (a3)
            {
                case 0x00: part.bankMsb = v; partRaw[(size_t) p][0x01] = v; break;           // tone number: bank
                case 0x01: setMultiPartParameter (p, 0x03, v); break;                         // program
                case 0x02: setMultiPartParameter (p, 0x04, v >= 16 ? 0x7F : v); break;        // receive channel
                case 0x13: setMultiPartParameter (p, 0x05, v != 0 ? 1 : 0); break;            // mono / poly
                case 0x15: setMultiPartParameter (p, 0x07, v == 0 ? 0 : v == 1 ? 2 : 3); break; // use for rhythm part
                case 0x16: setMultiPartParameter (p, 0x08, v); break;                         // pitch key shift
                case 0x19: setMultiPartParameter (p, 0x0B, v); break;                         // part level
                case 0x1C: setMultiPartParameter (p, 0x0E, v); break;                         // pan (0 = random)
                case 0x21: setMultiPartParameter (p, 0x12, v); break;                         // chorus send
                case 0x22: setMultiPartParameter (p, 0x13, v); break;                         // reverb send
                default: break;
            }
        }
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
            case 0x7D: resetDrumSetup(); break;  // Drum Setup Reset (value: setup number)
            case 0x7E:                                          // XG System On
                if (! currentFromPanel)
                    soundMode = xgMode;                         // from a song: back to XG mode
                systemOnReceived();
                break;
            case 0x7F: systemOnReceived (resetAllParams); break;  // All Parameter Reset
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
        effectParamsDirty = true;

        // A new effect type starts from that type's own parameter values.
        // (Sent as MSB + LSB, or as the MSB alone.)
        if (ll == 0x00 || ll == 0x01 || ll == 0x20 || ll == 0x21 || ll == 0x40 || ll == 0x41)
            loadEffectDefaults (ll >> 5);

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
        case 0x07:
            part.partMode = value;

            // XG: a drum part plays a kit (bank MSB 127), a normal part a voice.
            // (Otherwise applyVoice would turn a "Drum" part back to Normal.)
            if (soundMode.load() == xgMode)
            {
                if (value != 0 && part.bankMsb.load() < 126)
                    part.bankMsb = 127;
                else if (value == 0 && part.bankMsb.load() >= 126)
                    part.bankMsb = 0;

                partRaw[(size_t) p][0x01] = part.bankMsb.load();
            }

            applyVoice (p);
            break;
        case 0x08: part.noteShift = juce::jlimit (0x28, 0x58, value); break;
        case 0x0B: part.volume = value; applyVolume (p); break;
        case 0x0E: part.pan = value; applyPan (p); break;
        case 0x11: part.dryLevel = value; break;
        case 0x12: part.chorusSend = value; break;
        case 0x13: part.reverbSend = value; break;
        case 0x14: part.variationSend = value; break;
        case 0x15: case 0x16: case 0x17: case 0x18: case 0x19: case 0x20:
            refreshPart (p); // vibrato, filter, MW depth: notes already playing follow
            break;
        case 0x59:
            ac1Value[(size_t) p] = 0;   // AC1 now listens to another CC: start from 0
            [[fallthrough]];
        case 0x60:
            if (ll == 0x60)
                ac2Value[(size_t) p] = 0;
            [[fallthrough]];
        case 0x61: case 0x62: case 0x63: case 0x64: case 0x65: case 0x66:   // AC2 depths
        case 0x21: case 0x22:           // MW filter / amplitude LFO depths
        case 0x4D: case 0x4E: case 0x4F: case 0x50: case 0x51: case 0x52:   // CAT depths
        case 0x53: case 0x54: case 0x55: case 0x56: case 0x57: case 0x58:   // PAT depths
        case 0x5A: case 0x5B: case 0x5C: case 0x5D: case 0x5E: case 0x5F:   // AC1 depths
            // a depth turned while the controller is already up is heard at once
            applyVolume (p);
            refreshPart (p);
            reapplyExtraPitch (p);
            break;
        default: break; // filter, EG, vibrato...: stored for the panel, not heard yet
    }
}

//==============================================================================
void Mu50Engine::applyMutes() noexcept
{
    if (resetRequested.exchange (false))
        resetAll();

    if (drumResetRequested.exchange (false))
        resetDrumSetup();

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

// XG Display Letter (06): up to 32 characters. Display Bitmap (07): 16 x 16 dots.
void Mu50Engine::handleDisplay (int hh, const juce::uint8* data, int count) noexcept
{
    if (hh == 0x06)
    {
        for (int i = 0; i < 32; ++i)
            displayLetters[(size_t) i] = i < count ? (data[i] & 0x7F) : ' ';

        displayLetterCount.fetch_add (1);
    }
    else
    {
        for (int i = 0; i < 48; ++i)
            displayBitmap[(size_t) i] = i < count ? (data[i] & 0x7F) : 0;

        displayBitmapCount.fetch_add (1);
    }
}

// GM / XG System On, GS Reset received from MIDI. With Mute Lock off
// (UTIL > System), it also clears the part mutes.
void Mu50Engine::systemOnReceived (int kind) noexcept
{
    lastResetKind = kind;
    ++resetCount;

    if (! currentFromPanel && settings[muteLock].load() == 0)
        muteMask = 0;

    resetAll();
}

void Mu50Engine::resetAll() noexcept
{
    if (synth != nullptr)
        followModeSoundFont();   // TG300B and C/M play the GS SoundFont, the other modes the main one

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
    modWheel[(size_t) p] = 0;
    nrpnMsb[(size_t) p] = nrpnLsb[(size_t) p] = -1;
    rpnMsb[(size_t) p] = rpnLsb[(size_t) p] = -1;
    portaFromKey[(size_t) p] = -1;
    portaControlKey[(size_t) p] = -1;
    sostenuto[(size_t) p] = softPedal[(size_t) p] = false;
    keyHeld[(size_t) p].reset(); sostenutoKeys[(size_t) p].reset(); sostenutoDeferred[(size_t) p].reset();
    channelPressure[(size_t) p] = 0;
    ac1Value[(size_t) p] = 0;
    ac2Value[(size_t) p] = 0;
    keyPressure[(size_t) p].fill (0);

    const int mode = soundMode.load();
    const bool drumPart = p == drumPartOfMode();

    part.receiveChannel = (mode == cmMode && p == 0) ? 0x7F               // C/M: part 1 receives nothing
                        : mode == performMode ? (p < performParts ? 0 : 0x7F) // PERFORM: parts 1-4
                        : p;
    part.bankMsb = (drumPart && mode == xgMode) ? 127 : 0;
    part.bankLsb = 0;
    part.program = 0;
    part.partMode = ! drumPart ? 0 : mode == xgMode ? 1 : 2;       // other modes: DrumS1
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
    partRaw[(size_t) p][0x01] = part.bankMsb.load();
    partRaw[(size_t) p][0x04] = part.receiveChannel.load();
    partRaw[(size_t) p][0x07] = part.partMode.load();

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

    for (int block = 0; block < 3; ++block)
        loadEffectDefaults (block);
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
    reapplyExtraPitch (p);
}

// TinySoundFont recomputes a voice's pitch from scratch when the pitch wheel
// or the tuning changes: add back what we added (Drum Setup pitch, portamento).
// (Recomputed here the same way, so calling this twice changes nothing.)
void Mu50Engine::releaseKey (int p, int key) noexcept
{
    auto& k = playingKey[(size_t) p][(size_t) key];

    if (k >= 0)
        tsf_channel_note_off (synth, p, k);

    k = -1;
}

// Pitch change from aftertouch and AC1 (CAT / PAT / AC1 Pitch Control: +/- 24 semitones at full value).
float Mu50Engine::aftertouchCents (int p, int key) const noexcept
{
    const auto& pr = partRaw[(size_t) p];
    return (float) ((pr[0x4D].load() - 64) * channelPressure[(size_t) p]
                  + (pr[0x53].load() - 64) * keyPressure[(size_t) p][(size_t) (key & 0x7F)]
                  + (pr[0x5A].load() - 64) * ac1Value[(size_t) p]
                  + (pr[0x61].load() - 64) * ac2Value[(size_t) p]) * 100.0f / 127.0f;   // + AC1 / AC2 Pitch
}

void Mu50Engine::reapplyExtraPitch (int p) noexcept
{
    if (synth == nullptr || synth.load()->channels == nullptr || p >= synth.load()->channels->channelNum)
        return;

    const auto* c = synth.load()->channels->channels + p;
    const float shift = c->pitchWheel == 8192 ? c->tuning
                      : (c->pitchWheel / 16383.0f * c->pitchRange * 2.0f) - c->pitchRange + c->tuning;

    for (int i = 0; i < synth.load()->voiceNum && (size_t) i < voiceExtraCents.size(); ++i)
    {
        auto* v = synth.load()->voices + i;

        if (v->playingPreset != -1 && v->playingChannel == p)
        {
            tsf_voice_calcpitchratio (v, shift, synth.load()->outSampleRate);
            v->pitchInputTimecents += voiceExtraCents[(size_t) i] + aftertouchCents (p, v->playingKey);
        }
    }
}

void Mu50Engine::applyPitchBendRange (int p) noexcept
{
    if (synth != nullptr)
    {
        tsf_channel_set_pitchrange (synth, p, (float) juce::jlimit (0, 24, partRaw[(size_t) p][0x23].load() - 0x40));
        reapplyExtraPitch (p);
    }
}

void Mu50Engine::applyVoice (int p) noexcept
{
    if (synth == nullptr)
        return;

    auto& part = parts[(size_t) p];
    const int msb = part.bankMsb.load();
    const int mode = soundMode.load();

    if (mode != xgMode && mode != performMode)
    {
        applyVoiceOtherModes (p);
        return;
    }

    // XG: bank MSB 126/127 select drum kits (PERFORM has no drum parts).
    if (mode == performMode)
        part.partMode = 0;
    else if (msb == 127 || msb == 126)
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
        tsf_channel_set_bank_preset (synth, p, 0, program);   // (set_presetnumber would try the previous bank)
}

namespace
{
    // C/M mode: the MT-32 / CM-64 program numbers played with the nearest GM
    // sound of the SoundFont (a usual MT-32 -> GM correspondence).
    constexpr int mt32ToGm[128] = {
          0,   1,   0,   2,   4,   4,   5,   3,  16,  17,  18,  16,  16,  19,  20,  21,
          6,   6,   6,   7,   7,   7,   8, 112,  62,  62,  63,  63,  38,  38,  39,  39,
         88,  95,  52,  98,  97,  99,  14,  54, 102,  96,  53, 102,  81, 100,  14,  80,
         48,  48,  49,  45,  41,  40,  42,  42,  43,  46,  45,  24,  25,  28,  27, 104,
         32,  32,  34,  33,  36,  37,  35,  35,  73,  73,  72,  72,  74,  75,  64,  65,
         66,  67,  71,  71,  68,  69,  70,  22,  56,  59,  57,  57,  60,  60,  58,  61,
         61,  11,  11,  98,  14,   9,  14,  13,  12, 107, 107,  77,  78,  78,  76,  76,
         47, 117, 127, 118, 118, 116, 115, 119, 115, 112,  55, 124, 123,   0,  14, 117 };
}

void Mu50Engine::applyVoiceOtherModes (int p) noexcept
{
    auto& part = parts[(size_t) p];
    const int mode = soundMode.load();
    const int program = part.program.load();

    auto trySet = [this, p] (int bank, int prg)
    {
        if (tsf_get_presetindex (synth, bank, prg) < 0)
            return false;

        tsf_channel_set_bank_preset (synth, p, bank, prg);
        return true;
    };

    if (part.isDrum())
    {
        // TG300B: the program chooses a GS kit. C/M: the CM-64 kit (GS kit 127)
        // when the SoundFont has it, otherwise the Standard Kit. DOC: Standard Kit.
        const int kit = mode == tg300bMode ? program : mode == cmMode ? 127 : 0;

        if (! (trySet (128, kit) || trySet (127, kit) || trySet (128, 0) || trySet (127, 0)))
            tsf_channel_set_presetnumber (synth, p, 0, 1);
        return;
    }

    if (mode == tg300bMode)
    {
        // GS: bank MSB = variation number; a missing variation plays the
        // capital voice (bank 0), like the GS "capital tone" fallback. With an
        // XG SoundFont, bank n is an XG variation unrelated to GS variation n:
        // play the capital voice rather than a wrong sound.
        const int msb = part.bankMsb.load();

        if (! (! xgLayout && msb > 0 && msb < 120 && trySet (msb, program)))
            tsf_channel_set_bank_preset (synth, p, 0, program);
        return;
    }

    // C/M and DOC: one fixed bank.
    tsf_channel_set_bank_preset (synth, p, 0, mode == cmMode ? mt32ToGm[program & 0x7F] : program);
}

void Mu50Engine::applyVolume (int p) noexcept
{
    if (synth == nullptr)
        return;

    // Channel aftertouch Amplitude Control (08 pp 4F): -100 .. +100 % at full pressure.
    const float amp = (float) (partRaw[(size_t) p][0x4F].load() - 64) / 64.0f * (float) channelPressure[(size_t) p] / 127.0f
                    + (float) (partRaw[(size_t) p][0x5C].load() - 64) / 64.0f * (float) ac1Value[(size_t) p] / 127.0f    // AC1 Amplitude
                    + (float) (partRaw[(size_t) p][0x63].load() - 64) / 64.0f * (float) ac2Value[(size_t) p] / 127.0f;   // AC2 Amplitude
    const int volume = juce::jlimit (0, 127, juce::roundToInt ((float) parts[(size_t) p].volume.load() * (1.0f + amp)));
    tsf_channel_midi_control (synth, p, 7,  volume);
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

std::vector<int> Mu50Engine::getSoundFontBanks (Bank which) const
{
    std::vector<int> banks;
    const auto* sf = which == Bank::main ? mainSynth : which == Bank::gs ? gsSynth : synth.load();

    if (sf == nullptr)
        return banks;

    for (int i = 0; i < sf->presetNum; ++i)
    {
        const int b = sf->presets[i].bank;

        if (std::find (banks.begin(), banks.end(), b) == banks.end())
            banks.push_back (b);
    }

    std::sort (banks.begin(), banks.end());
    return banks;
}

juce::String Mu50Engine::getPresetName (int bank, int program, Bank which) const
{
    auto* sf = which == Bank::main ? mainSynth : which == Bank::gs ? gsSynth : synth.load();

    if (sf == nullptr)
        return {};

    const char* name = tsf_bank_get_presetname (sf, bank, program);
    return name != nullptr ? juce::String (name).trim() : juce::String();
}

juce::String Mu50Engine::getDrumSoundName (int p, int key) const
{
    if (synth == nullptr || synth.load()->channels == nullptr || p >= synth.load()->channels->channelNum)
        return {};

    const int index = synth.load()->channels->channels[p].presetIndex;

    if (index < 0 || index >= synth.load()->presetNum)
        return {};

    const auto& preset = synth.load()->presets[index];
    const auto& table = synth == gsSynth ? gsDrumNames : drumNames;
    const auto it = table.find (preset.bank * 128 + preset.preset);
    return it != table.end() ? it->second[(size_t) (key & 0x7F)] : juce::String();
}

//==============================================================================
int Mu50Engine::drumDefault (int note, int ll) noexcept
{
    switch (ll)
    {
        case 0x00: case 0x01: return 0x40;           // pitch coarse / fine: 0
        case 0x02: return 0x7F;                      // level
        case 0x03:                                   // alternate group, as in the XG kits:
            switch (note)
            {
                case 42: case 44: case 46: return 1; // hi-hats: closed / pedal cut open
                case 71: case 72: return 2;          // whistles
                case 73: case 74: return 3;          // guiros
                case 78: case 79: return 4;          // cuicas
                case 80: case 81: return 5;          // triangles
                default: return 0;
            }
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
        for (int n = 0; n < 128; ++n)
            for (int ll = 0; ll < numDrumParams; ++ll)
                setup[(size_t) n][(size_t) ll] = drumDefault (n, ll);
}

//==============================================================================
// XG sound controls on the voices.
//
// Each voice plays a copy of its SoundFont region, changed by the part's
// Filter / EG / Vibrato settings (offsets around 64), the modulation wheel,
// and for drums the Drum Setup filter and EG of the note. Scales are chosen
// by ear to give the range of the real unit, not taken from Yamaha data.
namespace
{
    float timeFactor (int offset) { return std::pow (2.0f, (float) offset / 16.0f); } // -64..63 -> /16 .. x15
}

void Mu50Engine::startNewVoices (int p, unsigned int firstPlayIndex) noexcept
{
    for (int i = 0; i < synth.load()->voiceNum && (size_t) i < voiceOrigin.size(); ++i)
    {
        const auto* v = synth.load()->voices + i;

        if (v->playingPreset != -1 && v->playingChannel == p && v->playIndex >= firstPlayIndex)
            setupVoice (i, true);
    }
}

void Mu50Engine::refreshPart (int p) noexcept
{
    if (synth == nullptr)
        return;

    for (int i = 0; i < synth.load()->voiceNum && (size_t) i < voiceOrigin.size(); ++i)
    {
        const auto* v = synth.load()->voices + i;

        if (v->playingPreset != -1 && v->playingChannel == p && voiceOrigin[(size_t) i] != nullptr)
            setupVoice (i, false);
    }
}

void Mu50Engine::setupVoice (int i, bool newNote) noexcept
{
    auto* v = synth.load()->voices + i;
    auto* copy = reinterpret_cast<tsf_region*> (voiceRegionStore.data()) + i;

    if (newNote)
        voiceOrigin[(size_t) i] = v->region;

    const auto* origin = static_cast<const tsf_region*> (voiceOrigin[(size_t) i]);

    if (origin == nullptr)
        return;

    const int p = v->playingChannel;
    auto raw = [this, p] (int ll) { return partRaw[(size_t) p][(size_t) ll].load() - 64; };

    int cutoff = raw (0x18), resonance = raw (0x19), attack = raw (0x1A), decay = raw (0x1B);

    // Aftertouch Filter Control (CAT 4E, PAT 54): +/- 9600 cents at full pressure.
    const int pressureKey = v->playingKey & 0x7F;
    const int cat = channelPressure[(size_t) p], pat = keyPressure[(size_t) p][(size_t) pressureKey];
    const int ac1 = ac1Value[(size_t) p], ac2 = ac2Value[(size_t) p];
    const int atFilterCents = (raw (0x4E) * cat + raw (0x54) * pat + raw (0x5B) * ac1 + raw (0x62) * ac2) * 150 / 127;   // + AC1 / AC2 Filter
    const int release = raw (0x1C);

    if (parts[(size_t) p].isDrum())
    {
        const int setup = getDrumSetupOfPart (p), note = v->playingKey & 0x7F;
        cutoff    += getDrumRaw (setup, note, 0x0B) - 64;
        resonance += getDrumRaw (setup, note, 0x0C) - 64;
        attack    += getDrumRaw (setup, note, 0x0D) - 64;
        decay     += getDrumRaw (setup, note, 0x0E) - 64;
    }

    *copy = *origin;
    v->region = copy;

    // Drums: the XG Alternate Group decides which sounds cut each other, not the
    // SoundFont's own exclusive classes (so AltGroup "off" lets a hi-hat ring).
    if (parts[(size_t) p].isDrum())
        copy->group = 0;

    // Filter: cutoff down to about 400 Hz at 0 (90 cents a step), up by half
    // a semitone a step; resonance in steps of 0.2 dB (up to +12 dB).
    if (cutoff != 0 || resonance != 0)
    {
        // A sound whose envelope opens the filter: lower its starting point so
        // that the filter at its most open moves by the cutoff offset too.
        const int envPeak = juce::jmax (0, origin->modEnvToFilterFc);
        const int base = juce::jmin (origin->initialFilterFc + envPeak, 13500) - envPeak;

        if (cutoff < 0 || origin->initialFilterFc + envPeak < 13500)
            copy->initialFilterFc = juce::jlimit (1500 - envPeak, 13500, base + cutoff * (cutoff < 0 ? 90 : 50));

        copy->initialFilterQ = juce::jlimit (0, 240, origin->initialFilterQ + resonance * 2);
    }

    if (atFilterCents != 0)
        copy->initialFilterFc = juce::jlimit (1500, 13500, juce::jmin (13500, copy->initialFilterFc) + atFilterCents);

    // Vibrato and modulation wheel (XG MW LFO Pitch Mod depth, default 10).
    const int mwDepth = partRaw[(size_t) p][0x20].load();
    const int atDepth = (cat * partRaw[(size_t) p][0x50].load() + pat * partRaw[(size_t) p][0x56].load()
                         + ac1 * partRaw[(size_t) p][0x5D].load() + ac2 * partRaw[(size_t) p][0x64].load()) * 5 / 127;   // aftertouch / AC1 / AC2 LFO PMod
    const int vibDepth = juce::jmax (0, origin->vibLfoToPitch + (raw (0x16) * 3) / 2 + (modWheel[(size_t) p] * mwDepth * 5) / 127 + atDepth);
    copy->vibLfoToPitch = vibDepth;

    if (vibDepth > 0)
    {
        // An instrument with no vibrato of its own gets a 5.5 Hz one.
        const int baseFreq = origin->vibLfoToPitch != 0 ? origin->freqVibLFO : -686;
        copy->freqVibLFO = juce::jlimit (-4000, 1200, baseFreq + raw (0x15) * 20);
        copy->delayVibLFO = juce::jlimit (0.0f, 5.0f, origin->delayVibLFO * timeFactor (raw (0x17))
                                                      + (raw (0x17) > 0 ? (float) raw (0x17) * 0.02f : 0.0f));
    }

    const float sr = (float) outputSampleRate;

    // LFO filter (wah) and amplitude (tremolo) depths from the modulation
    // wheel (MW 21/22), channel aftertouch (CAT 51/52) and poly aftertouch
    // (PAT 57/58) and AC1 (5E/5F): 0..127 -> up to 2400 cents of filter and +/- 6 dB of level.
    const int mw = modWheel[(size_t) p];
    auto lfoDepth = [&] (int mwLL, int catLL, int patLL, int ac1LL, int ac2LL)
    {
        return (mw * partRaw[(size_t) p][(size_t) mwLL].load() + cat * partRaw[(size_t) p][(size_t) catLL].load()
                + pat * partRaw[(size_t) p][(size_t) patLL].load() + ac1 * partRaw[(size_t) p][(size_t) ac1LL].load()
                + ac2 * partRaw[(size_t) p][(size_t) ac2LL].load()) / 127;
    };
    const int fmod = lfoDepth (0x21, 0x51, 0x57, 0x5E, 0x65), amod = lfoDepth (0x22, 0x52, 0x58, 0x5F, 0x66);

    if (fmod > 0 || amod > 0)
    {
        copy->modLfoToFilterFc = juce::jlimit (-12000, 12000, origin->modLfoToFilterFc + fmod * 19);
        copy->modLfoToVolume = juce::jlimit (-960, 960, origin->modLfoToVolume + amod * 60 / 127);

        // A sound with no LFO of its own gets a 5.5 Hz one.
        if (origin->modLfoToPitch == 0 && origin->modLfoToFilterFc == 0 && origin->modLfoToVolume == 0)
            copy->freqModLFO = -686;

        if (copy->modLfoToFilterFc != 0 && copy->initialFilterFc > 13500)
            copy->initialFilterFc = 13500;   // the wah needs a filter to move
    }

    // Poly aftertouch Amplitude Control (PAT 55): -100 .. +100 % at full pressure.
    if ((size_t) i < voicePressureDB.size())
    {
        const float factor = juce::jlimit (0.01f, 2.0f, 1.0f + (float) raw (0x55) / 64.0f * (float) pat / 127.0f);
        const float db = 20.0f * std::log10 (factor);
        const float before = newNote ? 0.0f : voicePressureDB[(size_t) i];
        v->noteGainDB += db - before;
        voicePressureDB[(size_t) i] = db;
    }

    if (newNote)
    {
        // Envelopes: times multiplied by 2^(offset/16).
        auto scale = [] (tsf_envelope& env, int atk, int dec, int rel, bool decayInTimecents)
        {
            // Positive offsets also add time, so that sounds with an instant attack
            // (piano, drums) get a slow fade-in too: up to about +0.75 s.
            if (atk != 0) env.attack = juce::jmax (env.attack, 0.002f) * timeFactor (atk) + (atk > 0 ? (float) atk * 0.012f : 0.0f);
            if (rel != 0) env.release = juce::jmax (env.release, 0.01f) * timeFactor (rel) + (rel > 0 ? (float) rel * 0.02f : 0.0f);

            if (dec != 0)
            {
                if (decayInTimecents) env.decay += (float) dec * 75.0f;   // 1200 per doubling, /16
                else                  env.decay = juce::jmax (env.decay, 0.01f) * timeFactor (dec);
            }
        };

        scale (copy->ampenv, attack, decay, release, std::abs (copy->ampenv.keynumToDecay) > 0.0f);
        scale (copy->modenv, attack, decay, release, std::abs (copy->modenv.keynumToDecay) > 0.0f);

        const short velocity = v->ampenv.midiVelocity;
        tsf_voice_envelope_setup (&v->ampenv, &copy->ampenv, v->playingKey, velocity, TSF_TRUE, sr);
        tsf_voice_envelope_setup (&v->modenv, &copy->modenv, v->playingKey, velocity, TSF_FALSE, sr);
        tsf_voice_lfo_setup (&v->viblfo, copy->delayVibLFO, copy->freqVibLFO, sr);
        tsf_voice_lfo_setup (&v->modlfo, copy->delayModLFO, copy->freqModLFO, sr);
    }
    else
    {
        // A control moved while the note plays: keep the LFOs where they are, change their speed.
        const float delta = 4.0f * tsf_cents2Hertz ((float) copy->freqVibLFO) / sr;
        v->viblfo.delta = v->viblfo.delta < 0 ? -delta : delta;

        const float modDelta = 4.0f * tsf_cents2Hertz ((float) copy->freqModLFO) / sr;
        v->modlfo.delta = v->modlfo.delta < 0 ? -modDelta : modDelta;
    }

    // Filter coefficients (as tsf_note_on does), keeping the filter's state.
    const float fc = copy->initialFilterFc <= 13500 ? tsf_cents2Hertz ((float) copy->initialFilterFc) / sr : 1.0f;
    v->lowpass.QInv = 1.0 / std::pow (10.0, (copy->initialFilterQ / 10.0) / 20.0);
    const bool wasActive = v->lowpass.active;
    v->lowpass.active = fc < 0.499f;

    if (v->lowpass.active)
    {
        if (! wasActive)
            v->lowpass.z1 = v->lowpass.z2 = 0;

        tsf_voice_lowpass_setup (&v->lowpass, fc);
    }
}

// Portamento: new notes start from the part's previous note and glide to
// their own pitch. Portamento Time 0..127 -> about 0 .. 2.5 s for the glide.
void Mu50Engine::startPortamento (int p, int key, unsigned int firstPlayIndex, bool forced) noexcept
{
    const int from = portaFromKey[(size_t) p];
    portaFromKey[(size_t) p] = key;

    if ((partRaw[(size_t) p][0x67].load() == 0 && ! forced) || from < 0 || from == key)
        return;

    const float t = (float) partRaw[(size_t) p][0x68].load() / 127.0f;
    const float seconds = 0.01f + 2.5f * t * t;
    const float cents = (float) (from - key) * 100.0f;
    const float step = std::abs (cents) / (seconds * (float) outputSampleRate);

    for (int i = 0; i < synth.load()->voiceNum && (size_t) i < voiceGlideCents.size(); ++i)
    {
        auto* v = synth.load()->voices + i;

        if (v->playingPreset != -1 && v->playingChannel == p && v->playIndex >= firstPlayIndex)
        {
            v->pitchInputTimecents += cents;
            voiceGlideCents[(size_t) i] = cents;
            voiceExtraCents[(size_t) i] += cents;
            voiceGlideStep[(size_t) i] = step;
        }
    }
}

void Mu50Engine::advancePortamento (int numSamples) noexcept
{
    for (int i = 0; i < synth.load()->voiceNum && (size_t) i < voiceGlideCents.size(); ++i)
    {
        auto& left = voiceGlideCents[(size_t) i];

        if (std::abs (left) <= 0.0f)
            continue;

        auto* v = synth.load()->voices + i;

        if (v->playingPreset == -1)
        {
            left = 0.0f;
            continue;
        }

        const float move = juce::jmin (std::abs (left), voiceGlideStep[(size_t) i] * (float) numSamples);
        const float change = left > 0 ? -move : move;
        v->pitchInputTimecents += change;
        voiceExtraCents[(size_t) i] += change;
        left += change;

        if (std::abs (left) < 0.01f)
            left = 0.0f;
    }
}

// Drum Setup: Alternate Group (a closed hi-hat cuts the open one) and
// Key Assign "single" (a new hit on the same note cuts the previous one).
void Mu50Engine::cutDrumNotes (int p, int key) noexcept
{
    const int setup = getDrumSetupOfPart (p);
    const int group = getDrumRaw (setup, key, 0x03);
    const bool single = getDrumRaw (setup, key, 0x08) == 0;

    if (group == 0 && ! single)
        return;

    for (int i = 0; i < synth.load()->voiceNum; ++i)
    {
        auto* v = synth.load()->voices + i;

        if (v->playingPreset == -1 || v->playingChannel != p || v->ampenv.segment == TSF_SEGMENT_RELEASE)
            continue;

        const int other = v->playingKey & 0x7F;

        if ((single && other == key) || (group != 0 && other != key && getDrumRaw (setup, other, 0x03) == group))
            tsf_voice_endquick (synth, v);
    }
}

// XG NRPN (data entry MSB): the part's sound controls, and the Drum Setup.
void Mu50Engine::handleNrpnData (int p, int value) noexcept
{
    const int msb = nrpnMsb[(size_t) p], lsb = nrpnLsb[(size_t) p];

    if (msb == 0x01)
    {
        switch (lsb)
        {
            case 0x08: setMultiPartParameter (p, 0x15, value); break; // vibrato rate
            case 0x09: setMultiPartParameter (p, 0x16, value); break; // vibrato depth
            case 0x0A: setMultiPartParameter (p, 0x17, value); break; // vibrato delay
            case 0x20: setMultiPartParameter (p, 0x18, value); break; // cutoff
            case 0x21: setMultiPartParameter (p, 0x19, value); break; // resonance
            case 0x63: setMultiPartParameter (p, 0x1A, value); break; // attack
            case 0x64: setMultiPartParameter (p, 0x1B, value); break; // decay
            case 0x66: setMultiPartParameter (p, 0x1C, value); break; // release
            default: break;
        }
        return;
    }

    // Drum: MSB = parameter, LSB = note
    int ll = -1;

    switch (msb)
    {
        case 0x14: ll = 0x0B; break; // cutoff
        case 0x15: ll = 0x0C; break; // resonance
        case 0x16: ll = 0x0D; break; // attack
        case 0x17: ll = 0x0E; break; // decay
        case 0x18: ll = 0x00; break; // pitch coarse
        case 0x19: ll = 0x01; break; // pitch fine
        case 0x1A: ll = 0x02; break; // level
        case 0x1C: ll = 0x04; break; // pan
        case 0x1D: ll = 0x05; break; // reverb send
        case 0x1E: ll = 0x06; break; // chorus send
        case 0x1F: ll = 0x07; break; // variation send
        default: break;
    }

    if (ll >= 0 && parts[(size_t) p].isDrum())
        setXgParameter (0x30 + getDrumSetupOfPart (p), lsb, ll, value);
}

// A voice slot used before by a drum note with its own sends: back to full sends.
void Mu50Engine::clearVoiceSends (int p, unsigned int firstPlayIndex) noexcept
{
    for (int i = 0; i < synth.load()->voiceNum && (size_t) i < voiceSends.size(); ++i)
    {
        const auto* v = synth.load()->voices + i;

        if (v->playingPreset != -1 && v->playingChannel == p && v->playIndex >= firstPlayIndex)
        {
            voiceSends[(size_t) i] = {};

            if ((size_t) i < voiceExtraCents.size())
                voiceExtraCents[(size_t) i] = 0.0f;
        }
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

    for (int i = 0; i < synth.load()->voiceNum; ++i)
    {
        auto* v = synth.load()->voices + i;

        if (v->playingPreset == -1 || v->playingChannel != p || v->playIndex < firstPlayIndex)
            continue;

        v->pitchInputTimecents += cents;
        v->noteGainDB += gainDB;

        if ((size_t) i < voiceExtraCents.size())
            voiceExtraCents[(size_t) i] = (float) cents;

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
