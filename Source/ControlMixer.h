#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "SysExMonitor.h"
#include <functional>
#include <memory>
#include <vector>

// The MIXEUR fold-out: assignable controls, each sending the CC chosen on its
// button: two horizontal sliders (the first is pan, with a notch at the centre),
// two vertical faders, two knobs and two switches; then a pitch bend wheel and a
// modulation wheel. To show what each controller does.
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

    static constexpr int preferredHeight = 230;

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
    };

    void addAssignable (const juce::String& title, int cc, int defaultValue, int style);
    void showCcMenu (juce::TextButton& target, int current, std::function<void (int)> done);
    void showChannelMenu();
    void updateLabels();
    void sendCc (int cc, int value);

    std::function<void (const juce::uint8*, int)> send;
    std::unique_ptr<juce::LookAndFeel_V4> look;
    int channel = 0;
    juce::TextButton channelButton;
    std::vector<std::unique_ptr<Assignable>> assignables;
    std::unique_ptr<Wheel> pitchWheel, modWheel;   // pitch bend (back to the centre) and modulation (CC1)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ControlMixer)
};
