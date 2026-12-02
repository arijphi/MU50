#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "Sf2DrumNames.h"
#include <juce_core/juce_core.h>
#include "Mu50Effects.h"
#include <array>
#include <bitset>
#include <atomic>
#include <vector>

struct tsf;

// The MU50's 16-part multitimbral sound engine (XG "Multi" mode).
//
// Sound comes from a General MIDI SoundFont played by TinySoundFont.
// What matters here is the MU50 behaviour: each part has its own receive
// channel, bank, program, volume, pan, note shift... and these can be changed
// either by ordinary MIDI messages or by XG SysEx parameter changes.
//
// Threading: load() runs on the message thread before audio starts.
// prepare(), handleMidi() and render() run on the audio thread only.
// The Part fields are atomics so the editor can read them for display.
class Mu50Engine
{
public:
    static constexpr int numParts = 16;
    static constexpr int maxPolyphony = 32; // like the real MU50

    struct Part
    {
        std::atomic<int> receiveChannel { 0 }; // 0-15, or 127 = off
        std::atomic<int> bankMsb { 0 };
        std::atomic<int> bankLsb { 0 };
        std::atomic<int> program { 0 };
        std::atomic<int> partMode { 0 };       // 0 = normal, 1+ = drum
        std::atomic<int> monoPoly { 1 };       // 0 = mono, 1 = poly
        std::atomic<int> noteShift { 0x40 };   // 0x28-0x58, 0x40 = none
        std::atomic<int> volume { 100 };
        std::atomic<int> expression { 127 };
        std::atomic<int> pan { 64 };           // 0 = random, 1-127 = L63..R63
        std::atomic<int> dryLevel { 127 };
        std::atomic<int> chorusSend { 0 };
        std::atomic<int> reverbSend { 40 };
        std::atomic<int> variationSend { 0 };

        bool isDrum() const noexcept { return partMode.load() != 0; }
    };

    Mu50Engine();
    ~Mu50Engine();

    // Message thread. Returns true if the SoundFont loaded.
    bool load (const juce::File& soundFont);
    // Message thread, after load(): a second, GS-style SoundFont played in
    // TG300B and C/M modes (GS variations by bank MSB, CM-64 kit). Returns true if it loaded.
    bool loadGs (const juce::File& soundFont);
    bool isLoaded() const noexcept { return synth != nullptr; }
    juce::String getSoundFontName() const { return soundFontName; }
    juce::String getGsSoundFontName() const { return gsSoundFontName; }
    bool hasGsSoundFont() const noexcept { return gsSynth != nullptr; }

    // Audio thread.
    void prepare (double sampleRate, int maxBlockSize);
    // fromPanel: a message made by the front panel (or a saved setup), which the
    // UTIL > System receive switches do not filter.
    void handleMidi (const juce::uint8* data, int size, bool fromPanel = false) noexcept;
    void render (juce::AudioBuffer<float>& buffer, int startSample, int numSamples) noexcept;

    // Audio thread, once per block: silences parts that have just been muted,
    // and carries out a reset asked for by the front panel.
    void applyMutes() noexcept;

    // XG System On / GM System On: every part back to its default.
    void resetAll() noexcept;
    void clearEffects() noexcept;   // empties the effect buffers and cuts the voices (after a sound gone wild)

    const Part& getPart (int index) const noexcept { return parts[(size_t) index]; }

    // Controller values of a part, for the faders that follow the engine
    // (read from the message thread: only for display).
    int getModWheel (int p) const noexcept { return modWheel[(size_t) (p & 15)]; }
    int getAc1 (int p) const noexcept      { return ac1Value[(size_t) (p & 15)]; }
    int getAc2 (int p) const noexcept      { return ac2Value[(size_t) (p & 15)]; }
    int getMasterVolume() const noexcept { return masterVolume.load(); }
    int getMasterTranspose() const noexcept { return masterTranspose.load(); }
    int getReverbReturn() const noexcept { return reverbReturn.load(); }
    int getChorusReturn() const noexcept { return chorusReturn.load(); }
    int getVariationReturn() const noexcept { return variationReturn.load(); }

    // Raw XG parameter values as last received, for the EDIT / EFFECT / UTIL
    // pages: Multi Part (08 pp ll), Effect 1 (02 01 ll) and System (00 00 ll).
    int getPartRaw (int partIndex, int ll) const noexcept   { return partRaw[(size_t) partIndex][(size_t) (ll & 0x7F)].load(); }
    int getEffectParam (int block, int number) const noexcept;   // XG effect parameter 1..16
    int getEffectRaw (int ll) const noexcept                { return effectRaw[(size_t) (ll & 0x7F)].load(); }
    int getSystemRaw (int ll) const noexcept                { return systemRaw[(size_t) (ll & 0x7F)].load(); }

    // XG Drum Setup (3n rr ll): per drum note settings, two setups (n = 0, 1).
    static constexpr int numDrumParams = 16;
    static int drumDefault (int note, int ll) noexcept;
    int getDrumRaw (int setup, int note, int ll) const noexcept
    {
        return drumRaw[(size_t) (setup & 1)][(size_t) (note & 0x7F)][(size_t) (ll & 0x0F)].load();
    }

    // Which drum setup a part uses (Part Mode Drum / DrumS1 -> 0, DrumS2 -> 1).
    int getDrumSetupOfPart (int partIndex) const noexcept { return parts[(size_t) partIndex].partMode.load() == 3 ? 1 : 0; }

    // Last note played on each part (for "choose the drum note by playing it").
    std::array<std::atomic<int>, 16> lastNoteOn {};
    std::array<std::atomic<int>, 16> noteOnCount {};

    // Front panel "Initialize" and MODE change: everything back to defaults,
    // done by the audio thread at its next block.
    std::atomic<bool> resetRequested { false };
    std::atomic<bool> drumResetRequested { false };   // UTIL > Init > DrumInit

    // Sound Module mode (MODE button). It changes the voice map and how the
    // parts are laid out at the next reset:
    //  XG     : XG banks (LSB = variation, MSB 64 SFX, 126/127 kits), drums on part 10.
    //  TG300B : GS-style banks (MSB = variation, falls back to the capital voice,
    //           LSB ignored), GS SysEx received, drums on part 10 (DrumS1).
    //  C/M    : fixed bank, MT-32 / CM-64 program map, part 1 off, part 10 drums (DrumS1).
    //  DOC    : fixed bank, part 15 drums (DrumS1), part 10 normal.
    // An XG System On from MIDI switches to XG, a GS Reset to TG300B.
    //  PERFORM: parts 1-4 only, all played from one MIDI channel (performChannel,
    //           0-15 or 16 = all), no drum part; a part with Rcv CH off is unused.
    enum SoundMode { xgMode, tg300bMode, cmMode, docMode, performMode, numSoundModes };
    std::atomic<int> soundMode { xgMode };
    std::atomic<int> performChannel { 0 };
    static constexpr int performParts = 4;
    int drumPartOfMode() const noexcept
    {
        const int m = soundMode.load();
        return m == docMode ? 14 : m == performMode ? -1 : 9;
    }

    // UTIL > System settings of the unit itself (not MIDI parameters).
    enum Setting { muteLock, rcvGmExcl, rcvSysExcl, rcvBankSel, contrast, numSettings };
    static int settingDefault (int id) noexcept { return id == muteLock ? 0 : id == contrast ? 2 : 1; }
    std::array<std::atomic<int>, numSettings> settings { { {0}, {1}, {1}, {1}, {2} } };

    // XG Display Letter / Display Bitmap (06 00 00 / 07 00 00): what a song
    // writes on the LCD. The counters change at each new message.
    std::array<std::atomic<int>, 32> displayLetters {};
    std::array<std::atomic<int>, 48> displayBitmap {};
    std::atomic<int> displayLetterCount { 0 }, displayBitmapCount { 0 };

    // Each GM / XG / GS On, All Parameter Reset...: the panel shows it on the LCD.
    enum ResetKind { resetXg, resetGm, resetAllParams, resetGs, resetDoc };
    std::atomic<int> resetCount { 0 }, lastResetKind { resetXg };

    // Device number (front panel "DevNo."): 0-15, or 16 = "all".
    // XG SysEx whose device number does not match is ignored, like the real unit.
    std::atomic<int> deviceNumber { 16 };

    // MUTE/SOLO: bit n set = part n muted. Written by the front panel.
    std::atomic<juce::uint32> muteMask { 0 };

    // Last note-on velocity per part, for the front panel level meters.
    // The panel resets it to 0 once it has read it.
    mutable std::array<std::atomic<int>, numParts> meterVelocity {};

    // Name of the sound a part currently uses (for display, message thread).
    juce::String getVoiceName (int partIndex) const;

    // What the loaded SoundFont offers (read-only after load; message thread).
    // Banks are SoundFont banks: XG LSB for normal voices, 64 = SFX voices,
    // 126/127 = XG kits, 128 = GS kits.
    // Which SoundFont: the one playing now (TG300B / C/M: the GS one), the main
    // one, or the GS one.
    enum class Bank { playing, main, gs };
    std::vector<int> getSoundFontBanks (Bank which = Bank::playing) const;
    juce::String getPresetName (int bank, int program, Bank which = Bank::playing) const;

    // Name of the drum sound a drum part plays on a key ("" if unknown).
    juce::String getDrumSoundName (int partIndex, int key) const;

private:
    void handleChannelMessage (const juce::uint8* data, int size) noexcept;
    void handleSysEx (const juce::uint8* data, int size) noexcept;
    void handleGsParameter (int address, const juce::uint8* data, int count) noexcept;  // Roland DT1 (TG300B)
    void handleDisplay (int hh, const juce::uint8* data, int count) noexcept;
    void systemOnReceived (int kind = resetXg) noexcept;
    void loadEffectDefaults (int block) noexcept;    // 0 reverb, 1 chorus, 2 variation
    void applyEffectParams() noexcept;
    std::atomic<bool> effectParamsDirty { true };
    bool currentFromPanel = false;
    void setXgParameter (int hh, int mm, int ll, int value) noexcept;
    void setMultiPartParameter (int partIndex, int ll, int value) noexcept;

    void resetPart (int partIndex) noexcept;
    void applyVoice (int partIndex) noexcept;   // bank + program -> SoundFont preset
    void applyVoiceOtherModes (int partIndex) noexcept;   // TG300B, C/M, DOC voice maps
    void applyVolume (int partIndex) noexcept;
    void applyPan (int partIndex) noexcept;
    void applyMasterVolume() noexcept;
    void applyTuning (int partIndex) noexcept;  // master tune + part detune
    void applyPitchBendRange (int partIndex) noexcept;
    void resetRawDefaults (int partIndex) noexcept;
    void resetEffectAndSystemDefaults() noexcept;

    void updateEffectTypes() noexcept;
    void renderChunk (float* left, float* right, int n) noexcept;

    std::atomic<tsf*> synth { nullptr };   // the SoundFont playing now (read by the UI too): mainSynth, or gsSynth in TG300B / C/M
    tsf* mainSynth = nullptr;
    tsf* gsSynth = nullptr;
    juce::String soundFontName, gsSoundFontName;
    bool xgLayout = false;     // the playing SoundFont uses XG bank numbers (see load)
    bool mainXgLayout = false;
    tsf* synthForMode() const noexcept;
    void followModeSoundFont() noexcept; // switch SoundFont when the mode asks for the other one
    static bool hasXgLayout (tsf*) noexcept;
    int chunkSize = 512;

    // Audio thread: one interleaved buffer per part, and the effect buses.
    std::array<std::vector<float>, numParts> partBuffers;
    std::vector<float> revL, revR, choL, choR, varL, varR, insL, insR;

    Mu50Fx::Reverb reverbFx;
    Mu50Fx::Modulation chorusFx;
    Mu50Fx::Variation variationFx;
    int appliedReverbType = -1, appliedChorusType = -1, appliedVariationType = -1;
    bool reverbOn = true, chorusOn = true, variationOn = true;

    std::array<Part, numParts> parts;
    std::atomic<int> masterVolume { 127 };
    std::atomic<int> masterTranspose { 0x40 };
    std::atomic<int> reverbReturn { 0x40 };
    std::atomic<int> chorusReturn { 0x40 };
    std::atomic<int> variationReturn { 0x40 };
    juce::uint32 appliedMuteMask = 0; // audio thread only
    juce::Random randomPan;            // audio thread only

    using RawBlock = std::array<std::atomic<int>, 128>;
    std::array<std::array<std::array<std::atomic<int>, 16>, 128>, 2> drumRaw;
    Sf2DrumNames::Table drumNames, gsDrumNames;
    void resetDrumSetup() noexcept;
    void applyDrumNote (int partIndex, int key, unsigned int firstPlayIndex) noexcept;
    void clearVoiceSends (int partIndex, unsigned int firstPlayIndex) noexcept;

    // XG sound controls (filter, EG, vibrato, modulation wheel) and Drum Setup
    // filter/EG, applied to each voice through its own copy of the SoundFont
    // region. setupVoice: a new note; refreshPart: a control moved while notes play.
    void setupVoice (int voiceIndex, bool newNote) noexcept;
    void refreshPart (int partIndex) noexcept;
    void startNewVoices (int partIndex, unsigned int firstPlayIndex) noexcept;
    void handleNrpnData (int partIndex, int value) noexcept;
    std::vector<unsigned char> voiceRegionStore;   // one tsf_region per voice
    std::vector<const void*> voiceOrigin;          // the SoundFont region each voice plays
    std::array<int, 16> modWheel {};
    std::array<int, 16> nrpnMsb {}, nrpnLsb {};    // -1: no NRPN selected
    std::array<int, 16> rpnMsb {}, rpnLsb {};      // -1: no RPN selected (7F 7F: the null RPN)
    double outputSampleRate = 44100.0;

    // Portamento: the last note of each part, and each voice's glide still to go.
    std::array<int, 16> portaFromKey {};
    std::array<int, 16> portaControlKey {};          // CC84: the next note glides from this key (-1: none)

    // Sostenuto (CC66): the notes held when the pedal goes down keep sounding
    // until it comes up. Soft (CC67): softer new notes.
    std::array<bool, 16> sostenuto {}, softPedal {};
    std::array<std::bitset<128>, 16> keyHeld {}, sostenutoKeys {}, sostenutoDeferred {};

    // Aftertouch: channel (CAT) and polyphonic (PAT), with the XG control
    // depths of the part (CAT 08 pp 4D..52, PAT 53..58).
    std::array<int, 16> channelPressure {};
    std::array<int, 16> ac1Value {};                       // assignable controller AC1 (CC set by 08 nn 59)
    std::array<int, 16> ac2Value {};                       // assignable controller AC2 (CC set by 08 nn 60)
    std::array<std::array<juce::uint8, 128>, 16> keyPressure {};
    float aftertouchCents (int part, int key) const noexcept;
    void releaseKey (int part, int key) noexcept;
    std::vector<float> voiceGlideCents, voiceGlideStep;   // cents, cents per sample
    std::vector<float> voiceExtraCents;                   // pitch we added to each voice
    std::vector<float> voicePressureDB;                   // gain we added for poly aftertouch (PAT 55)
    void reapplyExtraPitch (int partIndex) noexcept;
    void startPortamento (int partIndex, int key, unsigned int firstPlayIndex, bool forced = false) noexcept;
    void advancePortamento (int numSamples) noexcept;
    void cutDrumNotes (int partIndex, int key) noexcept;   // Alternate Group, Key Assign single

    // Per-voice send scaling for drum notes (Drum Setup reverb/chorus/variation sends).
    struct VoiceSends { float rev = 1.0f, cho = 1.0f, var = 1.0f; };
    std::vector<VoiceSends> voiceSends;
    std::vector<float> voiceTemp;
    std::array<std::vector<float>, numParts> sendCutRev, sendCutCho, sendCutVar;
    std::array<bool, numParts> partHasSendCut {};
    std::array<RawBlock, numParts> partRaw;
    RawBlock effectRaw;
    RawBlock systemRaw;

    // Which key each part actually started for each incoming key, so that
    // a note-off still finds its note after a note-shift change.
    std::array<std::array<juce::int8, 128>, numParts> playingKey {};

    JUCE_DECLARE_NON_COPYABLE (Mu50Engine)
};
