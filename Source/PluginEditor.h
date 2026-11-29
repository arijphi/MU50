#pragma once

#include "PluginProcessor.h"
#include "FrontPanel.h"
#include <deque>
#include <array>
#include <vector>

// The front panel, and under it a MIDI monitor in the same case: every
// message received (Logic, MIDI ports, front panel), with filters by kind,
// source and channel, pause and scrolling, like Logic's own monitor.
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
        double timeMs = 0.0;
        SysExMonitor::Source source = SysExMonitor::Source::host;
        SysExMonitor::Kind kind = SysExMonitor::Kind::other;
        int channel = -1;
        juce::String type, details, hex;
    };

    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseDown (const juce::MouseEvent&) override;

    bool passes (const Line&) const noexcept;
    std::vector<const Line*> visibleLines() const;
    juce::String formatLine (const Line&) const;
    void filtersChanged();
    void showChannelMenu();
    int logRows() const noexcept;

    MU50EmuProcessor& processor;
    FrontPanel frontPanel;
    juce::TooltipWindow tooltips { this };
    juce::Rectangle<int> monitorArea, logArea, partsArea, footerArea;
    juce::Image caseTexture;
    std::unique_ptr<juce::LookAndFeel_V4> look;
    juce::TextButton monitorToggle;

    static constexpr int toggleHeight = 28;
    static constexpr int monitorHeight = 470;
    static constexpr int maxHistory = 2000;
    void updateSize();

    std::deque<Line> history;              // newest first
    std::array<int, (size_t) SysExMonitor::Kind::numKinds> counts {};
    double startMs = 0.0;
    int scrollOffset = 0;                  // in visible (filtered) lines, 0 = newest
    const Line* selected = nullptr;
    int ticks = 0;

    // Filters
    static constexpr int numKinds = (int) SysExMonitor::Kind::numKinds;
    juce::TextButton allButton { "Tout" };
    juce::OwnedArray<juce::TextButton> kindButtons, sourceButtons;
    juce::TextButton channelButton;
    int channelFilter = -1;                // -1 = all channels

    juce::TextButton pauseButton { "Pause" };
    juce::TextButton copyButton { "Copier" };
    juce::TextButton clearButton { "Effacer" };

    std::vector<juce::Button*> monitorButtons() const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MU50EmuEditor)
};
