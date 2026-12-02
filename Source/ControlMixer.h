#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "SysExMonitor.h"
#include <functional>
#include <memory>
#include <vector>

// The CONTROLLERS fold-out: assignable controls, each sending the CC chosen on its
// button: two horizontal sliders (the first is pan, with a notch at the centre),
// two vertical faders, two knobs and two switches; then a pitch bend wheel and a
// modulation wheel. Bottom left, a Quick SysEx: a template with "xx" set by a slider. To show what each controller does.
class ControlMixer : public juce::Component
{
public:
    // send: one complete MIDI message, called on the message thread.
    explicit ControlMixer (std::function<void (const juce::uint8*, int)> send);
    ~ControlMixer() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // A CC received from outside on the mixer's channel moves its control.
    void showIncoming (const SysExMonitor::Entry&);

    static constexpr int preferredHeight = 240;
    static constexpr int controlsTop = 52;   // the CC buttons of the controls
    static constexpr int margin = 36;   // left and right, inside the panel's rim

    // Quick SysEx: a SysEx template where "xx" is the slider's value. In 14 bits,
    // two xx: the first gets the MSB, the second the LSB (0..16383). On an
    // effect type address (02 01 00 / 20 / 40) with two xx, the slider steps
    // through the effect types. Saved as "14|template" when 14 bits is on.
    void setQuickState (const juce::String&);
    juce::String getQuickState() const;
    // The panel's settings as text, saved with the project ("" = keep the current ones).
    juce::String getUiState() const;
    void setUiState (const juce::String&);
    std::function<void (const juce::String&)> onQuickStateChanged;
    std::function<void()> onUiStateChanged;   // a setting saved with getUiState() changed

    void mouseDown (const juce::MouseEvent&) override;

    // Motorised faders: kind 0 = CC; returns -1 when the value is not known.
    std::function<int (int kind, int channel, int a, int b)> readValue;
    void followEngine();   // called about 20 times a second

private:
    class AssignSlider;
    class Wheel;
    struct Assignable
    {
        juce::String title;
        int cc = 0;
        int defaultValue = 0;
        std::unique_ptr<juce::Slider> slider;        // or
        std::unique_ptr<juce::TextButton> toggle;    // a switch (0 / 127)
        juce::TextButton ccButton;
        std::unique_ptr<juce::TextButton> fineButton;   // horizontals: 14 bits (CC n + CC n+32)
        bool fine = false;
    };

    void addAssignable (const juce::String& title, int cc, int defaultValue, int style);
    void showCcMenu (juce::TextButton& target, int current, std::function<void (int)> done);
    void showChannelMenu();
    void updateLabels();
    void sendCc (int cc, int value);
    void setFine (Assignable&, bool on, bool notify = true);

    std::function<void (const juce::uint8*, int)> send;
    std::unique_ptr<juce::LookAndFeel_V4> look;
    int channel = 0;
    juce::TextButton channelButton;
    std::vector<std::unique_ptr<Assignable>> assignables;
    // the template's bytes, -1 for xx; empty if it isn't a valid SysEx
    std::vector<int> parseQuickTemplate() const;
    void sendQuickSysEx();
    void updateQuickMode();
    std::vector<std::pair<int, int>> quickTypes;   // effect types mode: (MSB, LSB) of each step
    juce::StringArray quickTypeNames;
    juce::TextButton quick14Button;

    juce::String quickTemplate { "F0 43 10 4C 08 00 0B xx F7" };   // part 1 volume
    std::unique_ptr<AssignSlider> quickSlider;
    juce::Rectangle<int> quickLcd;
    juce::Component::SafePointer<juce::CallOutBox> quickEntry;
    std::unique_ptr<Wheel> pitchWheel, modWheel;   // pitch bend (back to the centre) and modulation (CC1)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ControlMixer)
};
