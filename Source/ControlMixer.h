#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "SysExMonitor.h"
#include <functional>
#include <memory>
#include <vector>

// The MIXEUR fold-out: assignable controls, each sending the CC chosen on its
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

    static constexpr int preferredHeight = 230;

    // Quick SysEx: a SysEx template where "xx" is the slider's value.
    void setQuickTemplate (const juce::String&);
    const juce::String& getQuickTemplate() const noexcept { return quickTemplate; }
    std::function<void (const juce::String&)> onQuickTemplateChanged;

    void mouseDown (const juce::MouseEvent&) override;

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
    // the template's bytes, -1 for xx; empty if it isn't a valid SysEx
    std::vector<int> parseQuickTemplate() const;
    void sendQuickSysEx();

    juce::String quickTemplate { "F0 43 10 4C 08 00 0B xx F7" };   // part 1 volume
    std::unique_ptr<AssignSlider> quickSlider;
    juce::Rectangle<int> quickLcd;
    juce::Component::SafePointer<juce::CallOutBox> quickEntry;
    std::unique_ptr<Wheel> pitchWheel, modWheel;   // pitch bend (back to the centre) and modulation (CC1)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ControlMixer)
};
