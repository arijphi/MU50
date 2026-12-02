#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// The look of the plugin's window: aged dark metal panels with a thin polished
// rim and corner screws, cream printing in Nunito Sans (embedded, so the text
// looks the same on every computer), jacks, knobs, LCD glass, black keys.
// Everything is drawn here, from code: no picture files.
namespace Skin
{
    //==========================================================================
    // Text
    enum class Weight { medium, semiBold, bold, extraBold };

    // Nunito Sans. Its capitals are about 0.52 x the height asked for.
    juce::Font font (float height, Weight = Weight::bold);

    // While an editor is open, Nunito Sans replaces the system's sans serif
    // everywhere in the plugin (menus, tooltips, value boxes, text fields).
    // Make it the editor's first member.
    class FontScope
    {
    public:
        FontScope();
        ~FontScope();

        struct Shared;

    private:
        juce::SharedResourcePointer<Shared> shared;

        JUCE_DECLARE_NON_COPYABLE (FontScope)
    };

    //==========================================================================
    // Colours
    inline const juce::Colour print      { 0xffe6dccb };   // cream printing on the dark panels
    inline const juce::Colour printDim   { 0xffcfc3b0 };   // smaller help lines
    inline const juce::Colour keyText    { 0xfff4efe6 };   // text on the black keys
    inline const juce::Colour face       { 0xff2f2d2b };   // the panels' metal, on average
    inline const juce::Colour rimCopper  { 0xff9a7c64 };
    inline const juce::Colour lime       { 0xffd4ea2c };   // LEDs, slider tracks
    inline const juce::Colour lcdCentre  { 0xffd2ee3c };   // the LCD backlight
    inline const juce::Colour lcdSide    { 0xffa6c628 };
    inline const juce::Colour lcdCorner  { 0xff708e0e };
    inline const juce::Colour lcdInk     { 0xff141f08 };
    inline const juce::Colour plateText  { 0xff1f1b16 };   // printing on the champagne plate

    //==========================================================================
    // Panels

    // One panel of the case: black gap, dark shoulder, a thin polished rim,
    // then the aged face (fine horizontal brushing, uneven light, darker
    // corners, a copper patina along the sides), and a screw in each corner.
    // Screws in the four corners, or only along the top (a panel with another one under it).
    enum class Screws { none, top, all };
    void paintPanel (juce::Graphics&, juce::Rectangle<int> bounds, int seed, Screws = Screws::all);

    // The tray that holds the fold-out keys: moulded taupe bronze, polished top edge.
    void paintTray (juce::Graphics&, juce::Rectangle<int> bounds);

    // A recessed group on a panel (the front's INPUT / PHONES block): darker
    // inside, a thin light frame.
    void paintInset (juce::Graphics&, juce::Rectangle<float>, float radius = 9.0f, bool openRight = false);

    void paintScrew (juce::Graphics&, juce::Point<float> centre, float radius, float angle);

    // A jack socket: black gap, convex champagne ring, inner bevel, deep hole.
    void paintJack (juce::Graphics&, juce::Point<float> centre, float radius);

    // A knob: ivory scale ticks, black fluted skirt, spun aluminium cap.
    // angle: 0 = up, clockwise. The mixer's knobs have long and short ticks
    // and a light slot as pointer; the front's a dark notch.
    enum class KnobStyle { front, mixer };
    void paintKnob (juce::Graphics&, juce::Point<float> centre, float capRadius, float angle, KnobStyle);

    //==========================================================================
    // LCD

    // The black bezel around an LCD glass (drawn outside `glass`).
    void paintLcdBezel (juce::Graphics&, juce::Rectangle<float> glass, float radius = 4.0f, bool onPlate = false);
    // The lit glass: yellow green, brighter in the middle, darker corners.
    void paintBacklight (juce::Graphics&, juce::Rectangle<float> glass, bool withGrid = true);
    // Over what is shown: inner shadow at the top, a faint reflection.
    void paintGlass (juce::Graphics&, juce::Rectangle<float> glass);

    //==========================================================================
    // Printing

    // Cream letters with a dark shadow under them, as printed on the metal.
    void paintPrint (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Justification,
                     juce::Colour = print, float shadowAlpha = 0.9f);

    // A section's big title: spaced capitals, light at the top, copper at the bottom.
    void paintTitle (juce::Graphics&, const juce::String&, juce::Point<float> baselineStart, float capHeight = 13.5f);

    // ⊖ / ⊕: a small ring with a minus or a plus (the fonts have no such sign).
    void paintCircledSign (juce::Graphics&, juce::Point<float> centre, float radius, bool plus, juce::Colour);

    // ▲ ▼ ◀ ▶
    enum class Direction { up, down, left, right };
    void paintTriangle (juce::Graphics&, juce::Point<float> centre, float size, Direction, juce::Colour, bool shadow = true);

    //==========================================================================
    // Controls

    // The black keys: glossy near-black, light top edge, thin dark outline, soft shadow.
    void paintKey (juce::Graphics&, juce::Rectangle<float>, bool over, bool down, float radius = 6.0f);

    // A round LED: lime with a halo when lit, dark olive when off.
    void paintLed (juce::Graphics&, juce::Point<float> centre, float radius, bool lit);

    // Black box for a number (value boxes under the sliders).
    void paintValueBox (juce::Graphics&, juce::Rectangle<float>);

    // A slider's slot, its lit part and the pearl ball.
    void paintSlot (juce::Graphics&, juce::Rectangle<float> slot, bool horizontal);
    void paintLitTrack (juce::Graphics&, juce::Rectangle<float> lit, bool horizontal, juce::Colour);
    void paintBall (juce::Graphics&, juce::Point<float> centre, float radius);
}
