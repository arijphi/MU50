#pragma once

#include "Mu50Panel.h"
#include <juce_gui_basics/juce_gui_basics.h>

// The emulated MU50 front panel, drawn after the real unit: black half-rack
// body, champagne centre plate, yellow-green backlit LCD with a dot-matrix
// area (level meters + two text lines) and a row of segment icons (PART,
// MIDI, BANK/PGM#, VOL, EXP, PAN, REV, CHO, VAR, KEY), round buttons.
// No Yamaha artwork or logos are used.
//
// All behaviour lives in Mu50Panel; this component only draws and forwards
// button presses.
class FrontPanel : public juce::Component,
                   private juce::Timer
{
public:
    FrontPanel (Mu50Panel&, const Mu50Engine&, std::atomic<float>& outputGain,
                std::atomic<float>& inputGain, const std::atomic<bool>& inputConnected,
                std::atomic<bool>& powered);
    ~FrontPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // The icons at the bottom of the LCD can be dragged up/down or scrolled.
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override; // back to the default value
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    static constexpr int preferredWidth = 1140;
    static constexpr int preferredHeight = 240;

    // The look of the unit, for the other parts of the window: a panel of the
    // case, an LCD window (black frame + backlight), the LCD ink, the cream
    // printing on the case.
    static void paintCase (juce::Graphics&, juce::Rectangle<int> bounds, bool bottomScrews = true);
    static std::unique_ptr<juce::LookAndFeel_V4> makeLook();
    static juce::Font panelFont (float height, bool bold = true);
    static void paintLcdWindow (juce::Graphics&, juce::Rectangle<float> glass);
    static juce::Colour lcdInk();
    static juce::Colour caseText();
    static juce::Colour bronze();
    // A section's title and its "VENUS AUDIO" line; consumes titleHeight from area.
    static constexpr int titleHeight = 46;
    static void paintSectionTitle (juce::Graphics&, const juce::String& title, juce::Rectangle<int>& area);
    static void paintEngraved (juce::Graphics&, const juce::String& text, juce::Rectangle<float> r,
                               juce::Justification, juce::Colour);

    class RoundButton;

    // The instance's MIDI port, printed under the brand ("PORT MIDI : MU50 2").
    void setPortLabel (const juce::String& t) { if (t != portLabel) { portLabel = t; repaint(); } }
    // A warning shown instead of the port label (amber), e.g. audio stopped by the host.
    void setWarning (const juce::String& t) { if (t != warning) { warning = t; repaint(); } }

    // A text field in a small window of its own (it can take the keyboard,
    // which the plugin's window leaves to Logic), over `area` of `over`.
    static juce::Component::SafePointer<juce::CallOutBox> launchTextEntry (juce::Component& over, juce::Rectangle<int> area,
                                                                          const juce::String& current, const juce::String& title,
                                                                          const juce::String& hint, int width,
                                                                          std::function<void (const juce::String&)> commit);

private:
    juce::String portLabel;
    juce::String warning;
    void timerCallback() override;

    void paintBody (juce::Graphics&);
    void paintPlate (juce::Graphics&);
    void paintLcd (juce::Graphics&);
    void renderDots (const Mu50Panel::Screen&);
    void paintSegmentRow (juce::Graphics&, juce::Rectangle<float> area, const Mu50Panel::Screen&);

    RoundButton& addButton (const juce::String& label, std::function<void()> action, bool repeats, bool light);

    Mu50Panel& panel;
    const Mu50Engine& engine;
    std::atomic<float>& gain;
    std::atomic<float>& inGain;
    const std::atomic<bool>& inConnected;
    std::atomic<bool>& power;
    bool shownPowered = true;
    juce::uint32 bootUntil = 0;   // power-on message shown until this time

    void togglePower();
    void showLcdMenu (juce::Point<int> screenPosition);

    // Long lists of values (0-127...): a click on the LCD lets you type the
    // value instead (Return = OK, Esc = cancel). Right-click still shows the list.
    void showValueEntry();
    static bool valuesAreTypable (const Mu50Panel::ChoiceList&);
    void commitValueEntry (const juce::String& text);
    void closeValueEntry();
    juce::Component::SafePointer<juce::CallOutBox> entryBox;

    // EDIT, per-part parameter: dragging the 16 bars of the LCD
    int barPartAt (juce::Point<float>) const;
    float barFractionAt (juce::Point<float>) const;
    bool draggingBars = false;
    bool lcdClickPending = false;   // pressed on the LCD value: a click (list / field) or a drag
    bool draggingValue = false;     // dragging the LCD value up / down
    float valueAnchorY = 0.0f;
    void openLcdClick (const juce::MouseEvent& e);
    Mu50Panel::ChoiceList entryList;
    static constexpr int typedEntryThreshold = 24;
    bool inputPlugged = false;

    juce::OwnedArray<RoundButton> buttons;
    RoundButton* playButton = nullptr;
    RoundButton* editButton = nullptr;
    RoundButton* utilButton = nullptr;
    RoundButton* effectButton = nullptr;
    RoundButton* modeButton = nullptr;
    RoundButton* muteButton = nullptr;
    RoundButton* enterButton = nullptr;
    RoundButton* exitButton = nullptr;
    RoundButton* partDown = nullptr;
    RoundButton* partUp = nullptr;
    RoundButton* selectDown = nullptr;
    RoundButton* selectUp = nullptr;
    RoundButton* valueDown = nullptr;
    RoundButton* valueUp = nullptr;

    juce::TextButton copyButton { "Copier" };
    juce::Slider volumeKnob, inputKnob;

    juce::Image plateTexture;   // brushed metal, made in resized()

    // lcdBounds is the glass, in the panel's coordinates. What the LCD shows
    // is laid out in its own coordinates (3 px per dot, origin at the glass'
    // top left), then drawn scaled by lcdScale: dotBounds and iconRow are in
    // those LCD coordinates.
    juce::Rectangle<int> plateBounds, lcdBounds, dotBounds;
    juce::Rectangle<float> iconRow;
    float lcdScale = 1.0f;
    juce::Point<float> toLcd (juce::Point<float> p) const    { return (p - lcdBounds.getPosition().toFloat()) / lcdScale; }
    bool overDots (juce::Point<float> p) const              { return dotBounds.toFloat().contains (toLcd (p)); }
    juce::Rectangle<float> fromLcd (juce::Rectangle<float> r) const { return r * lcdScale + lcdBounds.getPosition().toFloat(); }

    juce::String iconAt (juce::Point<float>) const;
    juce::String dragIcon;
    float dragAnchorY = 0.0f;
    float wheelAccumulator = 0.0f;

    // Dot-matrix area of the LCD: a low-resolution image, one pixel per dot.
    static constexpr int dotsWide = 132, dotsHigh = 30;
    juce::Image dots { juce::Image::ARGB, dotsWide, dotsHigh, true };

    std::array<float, Mu50Engine::numParts> meters {};

    std::unique_ptr<juce::LookAndFeel_V4> lookAndFeel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FrontPanel)
};
