#pragma once

#include "Mu50Engine.h"
#include "Mu50Performances.h"
#include <array>
#include <functional>
#include <vector>

// The MU50 front panel "brain": which page is shown, which part and which
// parameter are selected, and what each button does. It knows nothing about
// drawing; the editor draws what getScreen() describes.
//
// Every value change made from the panel is turned into the MIDI message the
// real MU50 would use for it (an XG SysEx parameter change, or a control
// change for Expression) and sent to the engine through sendToEngine, so the
// panel and external SysEx follow exactly the same path.
//
// Runs on the message thread only.
class Mu50Panel
{
public:
    using Bytes = std::vector<juce::uint8>;

    Mu50Panel (Mu50Engine& engineToUse, std::function<void (const Bytes&)> sendToEngine);

    // Buttons
    void pressPlay();
    void pressEdit();
    void pressEffect();
    void pressUtil();
    void pressMode();
    void pressMuteSolo();
    void pressEnter();
    void pressExit();
    void pressPart (int delta);      // -1 / +1
    void pressBothParts();           // PART - and + together: All Part on/off
    void pressSelect (int delta);    // -1 = left, +1 = right
    void pressValue (int delta);     // -1 / +1 (x10 when fast)

    // What the LCD shows.
    // play: Multi Play page. menu: list of an EDIT / EFFECT / UTIL mode.
    // params: the parameters of one menu item. confirm: "are you sure?".
    // mode: Sound Module mode choice. sysex / info: full-screen messages.
    enum class Page { play, sysex, info, menu, params, confirm, mode };

    struct Screen
    {
        Page page = Page::play;
        bool allPart = false;
        int part = 0;                    // 0-15
        juce::String port = "A";
        int receiveChannel = 0;          // 0-15, 16 = off, 17 = all (PERFORM)
        juce::String bank, program;      // "000", "001"
        bool cursorOnBank = false;
        bool cursorOnProgram = false;
        juce::String voiceName;          // up to 8 characters
        juce::String paramName;          // "Volume", "Pan"...
        juce::String paramValue;         // "100", "L12"...
        float paramBar = 0.0f;           // 0..1, for the bar graph
        bool paramIsCentred = false;     // pan / note shift: bar from the centre
        juce::String muteState;          // "", "MUTE", "SOLO"
        juce::String mode = "XG";
        juce::String playLine1, playLine2;   // if set: the two text lines of the Play page (PERFORM)

        // Current part's values, for the segment icons under the dot matrix.
        int volume = 100, expression = 127, pan = 64, reverb = 40, chorus = 0, variation = 0, noteShift = 0;
        bool isDrum = false;

        // Which segment icon the selected parameter belongs to:
        // "MIDI", "BANK", "VOL", "EXP", "PAN", "REV", "CHO", "VAR", "KEY", or "" (All Part).
        juce::String selectedIcon;
        juce::String message;            // SysEx page: "F0 43 10 4C ..."; info page: text
        juce::String messageTitle;
        juce::String messageNote;        // SysEx page: "= CC73", at the right of the message

        // menu / params / confirm / mode pages: left block and two text lines.
        juce::String leftTitle, leftSub;
        juce::String line1, line2;
        bool hasPartBars = false;        // params page of a per-part parameter
        std::array<float, 16> partBars {};

        // XG Display Letter / Bitmap sent by a song, shown over the Play page.
        bool showLetters = false, showBitmap = false;
        juce::String letters;            // 32 characters: two lines of 16
        std::array<juce::uint8, 48> bitmap {};
        int contrast = 2;                // UTIL > System > Contrast, 1-8
    };

    Screen getScreen() const;
    juce::String channelMessageHex() const;   // the CC / Program Change doing the same, or empty

    // The message for the selected parameter at its current value, as shown
    // by a double press on ENTER. Empty if the parameter has no message.
    juce::String getCurrentMessageHex() const;

    static juce::String toHex (const Bytes& bytes);

    // Sound Module mode (0 XG, 1 TG300B, 2 C/M, 3 DOC), saved with the project.
    int getSoundModuleMode() const noexcept { return engine.soundMode.load(); }
    void setSoundModuleMode (int m) noexcept { engine.soundMode = juce::jlimit (0, 4, m); }

    // UTIL > DumpOut and Demo are carried out by the plugin (MIDI output, file,
    // playback). dumpOut returns a short text for the LCD.
    std::function<juce::String()> dumpOut;
    std::function<void()> onFactorySet;   // UTIL > Init > FactSet: the plugin's own settings too (Local On)
    std::function<void (bool start)> runDemo;
    std::function<bool()> demoPlaying;

    // PERFORM mode: the current performance (bank 0 = Preset, 1 = Internal),
    // and its name being edited. Saved with the project.
    int getPerformBank() const noexcept { return perfBank; }
    int getPerformNumber() const noexcept { return perfNumber; }
    juce::String getPerformName() const { return perfName; }
    void setPerformState (int bank, int number, const juce::String& name)
    {
        perfBank = juce::jlimit (0, 1, bank);
        perfNumber = juce::jlimit (0, Mu50Pfm::numPerformances - 1, number);
        perfName = name.substring (0, Mu50Pfm::nameLength);
    }

    // Mouse on the LCD icons (VOL, EXP, PAN, REV, CHO, VAR, KEY, PART, MIDI,
    // BANK): change that value of the current part, like the VALUE buttons.
    // delta 0 only selects the parameter, so the LCD shows it.
    void nudgeIcon (const juce::String& icon, int delta);
    void resetIcon (const juce::String& icon);   // double-click: XG default value

    // EDIT > DrumSetup: the drum note being edited follows the notes played
    // on the part. Call regularly (the editor's timer).
    void followPlayedNotes();
    int getDrumNote() const noexcept { return drumNote; }

    // A click on the LCD text opens a list of everything that can be chosen
    // there, instead of stepping with SELECT / VALUE.
    struct Choice { int value; juce::String label; };

    struct ChoiceList
    {
        juce::String title;
        std::vector<Choice> items;
        int current = -1;          // value of the current choice
    };

    // The value on the LCD can be dragged with the mouse (a PLAY / EDIT /
    // EFFECT / UTIL parameter, also from its SysEx page): its range, else 0.
    // (Not on menus or MODE, where VALUE moves the cursor or changes the mode.)
    int draggableValueSpan() const;

    enum class ClickKind { none, values, voices };
    ClickKind getClickKind() const;

    // values, menu items or modes; long ranges are thinned to about maxEntries
    ChoiceList getValueChoices (int maxEntries = 128) const;

    // The XG effect types of an Effect 1 type address (02 01 00 reverb,
    // 20 chorus, 40 variation): (MSB, LSB, name). Empty for another address.
    struct EffectTypeEntry { int msb, lsb; juce::String name; };
    static std::vector<EffectTypeEntry> effectTypesAt (int ll);

    // EDIT, per-part parameter: the 16 bars on the left of the LCD can be
    // pulled up or down with the mouse. fraction 0 = minimum, 1 = maximum.
    // The part becomes the selected one. Returns false if there are no bars.
    bool setPartBarValue (int partIndex, float fraction);
    void chooseValue (int value);

    // Voices (or drum kits) of the loaded SoundFont, one group per bank.
    struct VoiceGroup { int bank; juce::String title; std::vector<Choice> programs; };
    std::vector<VoiceGroup> getVoiceGroups() const;
    int getCurrentVoiceBank() const;      // SoundFont bank of the current part's voice
    int getCurrentProgram() const;
    void chooseVoice (int bank, int program);

    // Description of one EDIT / EFFECT / UTIL parameter (public for the tables).
    enum class Fmt { plain, signed64, semis, onOff, monoPoly, partMode, note, detune, masterTune,
                     revType, choType, varType, varConnect, varPart, pan, devNo,
                     drumNote, drumPan, altGroup, keyAssign,
                     fxParam, fxParam2, pfmChar, pfmBank, pfmNo };   // effect type parameters (unit: Mu50FxParams::Unit); 2: two data bytes

    static constexpr int unitSetting = -3;   // EditParam.hh: a setting of the unit (ll = Mu50Engine::Setting)
    static constexpr int pfmNameChar = -4;   // EditParam.hh: a letter of the performance name (ll = 0-7)
    static constexpr int pfmJob = -5;        // EditParam.hh: a Copy / Store choice (ll = PfmJob)
    enum PfmJob { copySrcBank, copySrcNo, copyDest, storeDest, numPfmJobs };

    struct EditParam
    {
        const char* name;   // LCD name, at most 8 characters
        int hh, mm, ll;     // XG address; mm = -1: the selected part, -2: the selected drum note;
                            // hh = -1: not a MIDI parameter, -2: the drum note selector;
                            // hh = 0x30: Drum Setup (0x30 or 0x31, after the part's mode)
        int min, max;
        Fmt fmt;
        int unit = 0;       // fxParam / fxParam2: a Mu50FxParams::Unit
    };

    enum class ItemKind { params, initialize, notEmulated, dumpOut, demo };

    struct MenuItem
    {
        const char* name;
        ItemKind kind;
        std::vector<EditParam> params;
    };

    enum class Area { edit, effect, util };

private:
    enum class Param { rcvCh, bank, program, volume, expression, pan, revSend, choSend, varSend, noteShift,
                       devNo, masterVolume, revReturn, choReturn, varReturn, transpose,
                       pfmBank, pfmNumber, pfmChannel };

    const std::vector<Param>& currentParams() const;
    Param currentParam() const;

    int getValue (Param) const;
    void setValue (Param, int value);
    Bytes messageFor (Param, int value) const;

    static int minValue (Param);
    int maxValue (Param) const;
    bool variationIsInsertion() const;
    bool isDrumVarSendSwitch (const EditParam&) const;
    int editMax (const EditParam&) const;
    void applyModeCursor();
    static juce::String nameOf (Param);
    juce::String format (Param, int value) const;

    Bytes xg (int hh, int mm, int ll, int value) const;

    Mu50Engine& engine;
    std::function<void (const Bytes&)> send;

    // EDIT / EFFECT / UTIL
    const std::vector<MenuItem>& menuFor (Area) const;   // EDIT has DrumSetup on a drum part
    static const std::vector<MenuItem>& menuTable (Area, bool drumPart);

    // EFFECT menu: the fixed entries, then the parameters of each block's
    // current effect type. Rebuilt (from the timer) when a type changes.
    std::vector<MenuItem> effectMenu;
    juce::int64 effectMenuKey = -1;
    void rebuildEffectMenu();
    juce::int64 effectTypesKey() const;
    bool onDrumSetup() const;
    int menuPos() const;
    static juce::String areaName (Area);
    const MenuItem& currentItem() const;
    const EditParam& currentEditParam() const;
    int getEditValue (const EditParam&, int partIndex) const;
    int getEditValue (const EditParam& p) const { return getEditValue (p, part); }
    void setEditValue (const EditParam&, int value);
    Bytes editMessage (const EditParam&, int value) const;
    juce::String formatEdit (const EditParam&, int value) const;
    void openArea (Area);
    void showInfo (const juce::String& title, const juce::String& text);

    Page page = Page::play;
    Area area = Area::edit;
    std::array<int, 3> menuIndex {};
    std::array<std::array<int, 16>, 3> paramIndex {};   // cursor in each menu item (PERFORM EDIT has 10 items)
    Page sysexReturnPage = Page::play;
    Page infoReturnPage = Page::play;
    juce::String infoTitle, infoText;

    // Sound Module mode
    int modeCursor = 0;
    bool allPart = false;
    int part = 0;
    int singleParamIndex = 3;   // Volume, like the real unit after power-on
    int allParamIndex = 1;      // M.Volume

    enum class MuteMode { normal, mute, solo };
    MuteMode muteMode = MuteMode::normal;
    int mutePart = 0;

    juce::uint32 lastEnterTime = 0;

    // The engine applies a change on its next audio block, a few ms later.
    // Remember what was just sent so fast repeated presses build on it.
    struct Pending { int part = -1; Param param = Param::volume; int value = 0; juce::uint32 time = 0; };
    Pending pending;

    struct PendingEdit { int part = -1; int note = -1; const EditParam* param = nullptr; int value = 0; juce::uint32 time = 0; };

    // PERFORM mode
    bool performing() const noexcept { return engine.soundMode.load() == Mu50Engine::performMode; }
    int lastPart() const noexcept { return performing() ? Mu50Engine::performParts - 1 : Mu50Engine::numParts - 1; }
    void loadPerformance (int bank, int number);
    void sendPerformance (const Mu50Pfm::Performance&);
    Mu50Pfm::Performance capturePerformance() const;
    void runPerformanceJob (bool store);
    int perfBank = 0, perfNumber = 0;
    juce::String perfName = "Pno&Str";
    std::array<int, numPfmJobs> pfmJobValues { 0, 0, 0, 0 };
    Mu50Pfm::InternalMemory internalMemory;

    // Drum Setup
    int drumNote = 36;                         // C1, the bass drum

    // UTIL > Init: what to initialise (XG Init, GM Init, DrumInit, FactSet)
    int initChoice = 0;
    void runInit();

    // Display Letter / Bitmap: shown until this time, or until a button is pressed.
    int seenLetterCount = 0, seenBitmapCount = 0;
    juce::uint32 lettersUntil = 0, bitmapUntil = 0;

    // A reset received (XG / GM / GS On...): a short animation on the LCD.
    int seenResetCount = -1;
    juce::uint32 resetShownAt = 0;
    static constexpr juce::uint32 resetShowMs = 1600;
    void clearDisplayMessages() noexcept
    {
        lettersUntil = bitmapUntil = 0;

        // Like the real unit: any button stops the demo.
        if (demoPlaying && demoPlaying() && runDemo)
            runDemo (false);
    }
    std::array<int, 16> seenNoteCount {};
    PendingEdit pendingEdit;
};
