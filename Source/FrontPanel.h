#pragma once

#include "Mu50Panel.h"
#include <juce_gui_basics/juce_gui_basics.h>

// The emulated MU50 front panel: LCD, buttons, knobs. Drawn in vector, after
// the layout of the real unit (no Yamaha artwork). All behaviour lives in
// Mu50Panel; this component only draws and forwards button presses.
class FrontPanel : public juce::Component,
                   private juce::Timer
{
public:
    FrontPanel (Mu50Panel&, const Mu50Engine&, std::atomic<float>& outputGain);
    ~FrontPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int preferredWidth = 1140;
    static constexpr int preferredHeight = 250;

private:
    void timerCallback() override;
    void paintLcd (juce::Graphics&, juce::Rectangle<float> area);
    void paintPlayPage (juce::Graphics&, juce::Rectangle<float> area, const Mu50Panel::Screen&);
    void paintMessagePage (juce::Graphics&, juce::Rectangle<float> area, const Mu50Panel::Screen&);
    void paintMeters (juce::Graphics&, juce::Rectangle<float> area);

    juce::TextButton& addButton (const juce::String& text, std::function<void()> action, bool repeats = false);

    Mu50Panel& panel;
    const Mu50Engine& engine;

    juce::OwnedArray<juce::TextButton> buttons;
    juce::TextButton* playButton = nullptr;
    juce::TextButton* utilButton = nullptr;
    juce::TextButton* modeButton = nullptr;
    juce::TextButton* editButton = nullptr;
    juce::TextButton* effectButton = nullptr;
    juce::TextButton* muteButton = nullptr;
    juce::TextButton* enterButton = nullptr;
    juce::TextButton* exitButton = nullptr;
    juce::TextButton* partDown = nullptr;
    juce::TextButton* partUp = nullptr;
    juce::TextButton* selectLeft = nullptr;
    juce::TextButton* selectRight = nullptr;
    juce::TextButton* valueDown = nullptr;
    juce::TextButton* valueUp = nullptr;

    juce::TextButton copyButton { "Copier" };
    juce::Slider volumeKnob;
    std::atomic<float>& gain;

    juce::Rectangle<int> lcdBounds;
    std::array<float, Mu50Engine::numParts> meters {};

    std::unique_ptr<juce::LookAndFeel_V4> lookAndFeel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FrontPanel)
};
