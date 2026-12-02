#pragma once

#include "PluginProcessor.h"
#include "FrontPanel.h"
#include "MasterKeyboard.h"
#include "ControlMixer.h"
#include "RpnPanel.h"
#include "Skin.h"
#include <deque>
#include <array>
#include <vector>
#include <functional>

// The front panel, and under it a MIDI monitor in the same case: every
// message received (Logic, MIDI ports, front panel), with filters by kind,
// source and channel, pause and scrolling, like Logic's own monitor.
//
// It is drawn at its native size (1140 px wide) and scaled as a whole by the
// editor below, so the window can be made smaller or larger from its corner.
class EditorContent : public juce::Component,
                      private juce::Timer
{
public:
    explicit EditorContent (MU50EmuProcessor&);
    ~EditorContent() override;

    // Called when the native size changes (monitor opened or closed).
    std::function<void()> onNativeSizeChanged;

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
    Skin::FontScope fonts;   // first: the panels below are drawn with its fonts
    FrontPanel frontPanel;
    juce::TooltipWindow tooltips { this };
    juce::Rectangle<int> monitorArea, logArea, partsArea, footerArea;
    std::unique_ptr<juce::LookAndFeel_V4> look;
    // The panels' settings, kept in the processor (saved with the project, and
    // still there when the window is reopened). shown: the processor's text
    // the panel shows; a recall changes the processor's text, the panel follows.
    struct UiLink
    {
        MU50EmuProcessor::UiText which;
        std::function<juce::String()> get;
        std::function<void (const juce::String&)> set;
        juce::String shown;
        juce::String defaults;   // the panel's own settings, for a project saved without them
    };
    std::vector<UiLink> uiLinks;
    void syncUi();
    juce::String getMonitorUiState() const;
    void setMonitorUiState (const juce::String&);
    juce::TextButton monitorToggle, keyboardToggle, mixerToggle, rpnToggle, midiOutButton, manualButton;
    MasterKeyboard keyboard;
    ControlMixer mixer;
    RpnPanel rpn;
    juce::Rectangle<int> keyboardArea, mixerArea, rpnArea;

    static constexpr int toggleHeight = 36;
    static constexpr int monitorMargin = 36;
    static constexpr int monitorHeight = 428;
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

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EditorContent)
};

// The plugin window: the content above, scaled to the window's size. The
// bottom-right corner resizes it, keeping the proportions (50 % to 150 %).
class MU50EmuEditor : public juce::AudioProcessorEditor
{
public:
    explicit MU50EmuEditor (MU50EmuProcessor&);

    void resized() override;

    EditorContent& getContent() noexcept { return content; }

    static constexpr float minScale = 0.5f, maxScale = 1.5f;

private:
    void nativeSizeChanged();

    MU50EmuProcessor& processor;
    EditorContent content;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MU50EmuEditor)
};
