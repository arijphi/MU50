#pragma once

#include "PluginProcessor.h"
#include "FrontPanel.h"
#include <deque>

// Step 1 window: an LCD-looking panel listing the last SysEx messages received.
class MU50EmuEditor : public juce::AudioProcessorEditor,
                      private juce::Timer
{
public:
    explicit MU50EmuEditor (MU50EmuProcessor&);
    ~MU50EmuEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void paintParts (juce::Graphics&, juce::Rectangle<int> area);

    struct Line
    {
        juce::String source, hex, description;
    };

    MU50EmuProcessor& processor;
    FrontPanel frontPanel;
    juce::TooltipWindow tooltips { this };
    juce::Rectangle<int> monitorArea;
    juce::Image caseTexture;
    std::unique_ptr<juce::LookAndFeel_V4> look;
    juce::TextButton monitorToggle;

    static constexpr int toggleHeight = 28;
    static constexpr int monitorHeight = 470;
    void updateSize();
    std::deque<Line> lines;
    juce::String lastHex;
    int ticks = 0;

    juce::TextButton copyButton { "Copier le dernier SysEx" };
    juce::TextButton clearButton { "Effacer" };

    static constexpr int maxLines = 12;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MU50EmuEditor)
};
