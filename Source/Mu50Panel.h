#pragma once

#include "Mu50Engine.h"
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
    enum class Page { play, sysex, notYet };

    struct Screen
    {
        Page page = Page::play;
        bool allPart = false;
        int part = 0;                    // 0-15
        juce::String port = "A";
        int receiveChannel = 0;          // 0-15, or > 15 = off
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

        // Current part's values, for the segment icons under the dot matrix.
        int volume = 100, expression = 127, pan = 64, reverb = 40, chorus = 0, variation = 0, noteShift = 0;
        bool isDrum = false;

        // Which segment icon the selected parameter belongs to:
        // "MIDI", "BANK", "VOL", "EXP", "PAN", "REV", "CHO", "VAR", "KEY", or "" (All Part).
        juce::String selectedIcon;
        juce::String message;            // SysEx page: "F0 43 10 4C ..."; notYet page: text
        juce::String messageTitle;
    };

    Screen getScreen() const;

    // The message for the selected parameter at its current value, as shown
    // by a double press on ENTER. Empty if the parameter has no message.
    juce::String getCurrentMessageHex() const;

    static juce::String toHex (const Bytes& bytes);

private:
    enum class Param { rcvCh, bank, program, volume, expression, pan, revSend, choSend, varSend, noteShift,
                       devNo, masterVolume, revReturn, choReturn, varReturn, transpose };

    const std::vector<Param>& currentParams() const;
    Param currentParam() const;

    int getValue (Param) const;
    void setValue (Param, int value);
    Bytes messageFor (Param, int value) const;

    static int minValue (Param);
    static int maxValue (Param);
    static juce::String nameOf (Param);
    juce::String format (Param, int value) const;

    Bytes xg (int hh, int mm, int ll, int value) const;

    Mu50Engine& engine;
    std::function<void (const Bytes&)> send;

    Page page = Page::play;
    juce::String notYetText;
    bool allPart = false;
    int part = 0;
    int singleParamIndex = 3;   // Volume, like the real unit after power-on
    int allParamIndex = 1;      // M.Volume

    enum class MuteMode { normal, mute, solo };
    MuteMode muteMode = MuteMode::normal;
    int mutePart = 0;

    juce::uint32 lastEnterTime = 0;
    juce::String sysexPageHex;

    // The engine applies a change on its next audio block, a few ms later.
    // Remember what was just sent so fast repeated presses build on it.
    struct Pending { int part = -1; Param param = Param::volume; int value = 0; juce::uint32 time = 0; };
    Pending pending;
};
