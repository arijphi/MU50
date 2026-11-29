#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "SysExMonitor.h"
#include <array>
#include <bitset>
#include <deque>
#include <functional>
#include <vector>

// A small master keyboard, under the MU50 in the same case: three octaves to
// play with the mouse, the MIDI channel, the octave, the velocity, and a
// horizontal aftertouch slider (channel or polyphonic), with a little LCD on
// the right listing the messages it sends. For teaching: you see the MIDI
// that each gesture produces, and you hear what the MU50 does with it.
class MasterKeyboard : public juce::Component,
                       private juce::Timer
{
public:
    // send: one complete MIDI message, called on the message thread.
    explicit MasterKeyboard (std::function<void (const juce::uint8*, int)> send);
    ~MasterKeyboard() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // Every note off, e.g. when the keyboard is folded away.
    void releaseAll();

    // MIDI received from Logic or a MIDI port (an external master keyboard,
    // a track...): its keys light up, the aftertouch slider follows, and the
    // little LCD lists it. Message thread.
    void showIncoming (const SysExMonitor::Entry&);

    static constexpr int preferredHeight = 352;

private:
    class Keys;

    void sendMessage (std::initializer_list<int> bytes);
    void noteOn (int note);
    void noteOff (int note);
    void sendAftertouch();
    void showChannelMenu();
    void updateLabels();

    std::function<void (const juce::uint8*, int)> send;
    std::unique_ptr<juce::LookAndFeel_V4> look;
    std::unique_ptr<Keys> keys;

    int channel = 0;             // 0-15
    int lowestNote = 48;         // C2 (Yamaha: C3 = 60)
    static constexpr int numWhiteKeys = 22;   // three octaves and the top C
    std::bitset<128> held;       // notes we sent a Note On for
    std::bitset<128> externalHeld;                 // notes received from outside
    std::array<double, 128> externalOnAt {};       // when they started (ms)
    std::array<double, 128> externalOffAt {};      // a short note stays lit a moment
    void timerCallback() override;
    void addLine (const juce::String& source, const SysExMonitor::Entry&);

    juce::TextButton channelButton, octaveDown { "-" }, octaveUp { "+" };
    juce::TextButton holdButton { "HOLD" }, polyButton { "POLY" };
    juce::Slider velocity, aftertouch, controller;
    juce::TextButton ccButton;     // which CC the controller slider sends
    int ccNumber = 16;             // 16 = AC1 by default on the MU50

    // Picks a CC number from a list; then calls done().
    void showCcMenu (juce::TextButton& target, int current, std::function<void (int)> done);

    // The row of assignable controls under the keys: a horizontal slider
    // (pan, centre detent), a vertical fader, two knobs and two switches,
    // each sending the CC chosen on its button.
    class AssignSlider;
    struct Assignable
    {
        juce::String title;
        int cc = 0;
        int defaultValue = 0;
        std::unique_ptr<juce::Slider> slider;        // or
        std::unique_ptr<juce::TextButton> toggle;    // a switch (0 / 127)
        juce::TextButton ccButton;
    };
    std::vector<std::unique_ptr<Assignable>> assignables;
    juce::Rectangle<int> assignArea;
    void addAssignable (const juce::String& title, int cc, int defaultValue, int style);

    // The little monitor: what the keyboard sent, newest first.
    std::deque<juce::String> sent;
    static constexpr int maxSent = 8;

    juce::Rectangle<int> controlsArea, keysArea, lcdArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterKeyboard)
};
