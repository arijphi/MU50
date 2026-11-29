#include "FrontPanel.h"

namespace
{
    // Colours taken from photos of the real unit.
    const juce::Colour bodyTop      { 0xff1d1d20 };
    const juce::Colour bodyBottom   { 0xff0b0b0c };
    const juce::Colour bodyText     { 0xffe8e8e8 };
    const juce::Colour plateLight   { 0xffd8d0b8 };
    const juce::Colour plateDark    { 0xffb3a98f };
    const juce::Colour plateText    { 0xff2a2620 };
    const juce::Colour lcdGlow      { 0xffc4ec5a };
    const juce::Colour lcdEdge      { 0xff86b32c };
    const juce::Colour ink          { 0xff15210a };

    juce::Font sans (float h, bool bold = true)
    {
        return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
    }

    juce::Font mono (float h)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h, juce::Font::bold));
    }

    // Segment icon columns along the bottom of the LCD (x offset, width), in LCD pixels.
    struct IconColumn { const char* key; const char* label; float x, w; };
    const IconColumn iconColumns[] = {
        { "PART", "PART",      0,  44 }, { "MIDI", "MIDI",     48, 44 }, { "BANK", "BANK/PGM#", 96, 46 },
        { "VOL",  "VOL",     150,  24 }, { "EXP",  "EXP",     178, 24 }, { "PAN",  "PAN",      206, 30 },
        { "REV",  "REV",     242,  28 }, { "CHO",  "CHO",     274, 28 }, { "VAR",  "VAR",      306, 28 },
        { "KEY",  "KEY",     340,  56 },
    };

    //==========================================================================
    // 7-segment characters for PART and MIDI numbers.
    // bit 0 = top, 1 = top right, 2 = bottom right, 3 = bottom, 4 = bottom left, 5 = top left, 6 = middle
    int segmentsFor (juce::juce_wchar c)
    {
        switch (c)
        {
            case '0': return 0b0111111; case '1': return 0b0000110; case '2': return 0b1011011;
            case '3': return 0b1001111; case '4': return 0b1100110; case '5': return 0b1101101;
            case '6': return 0b1111101; case '7': return 0b0000111; case '8': return 0b1111111;
            case '9': return 0b1101111; case 'A': return 0b1110111; case 'L': return 0b0111000;
            case 'o': return 0b1011100; case 'F': return 0b1110001; case '-': return 0b1000000;
            default:  return 0;
        }
    }

    void drawSevenSegment (juce::Graphics& g, juce::Rectangle<float> r, juce::juce_wchar c)
    {
        const int bits = segmentsFor (c);
        const float t = r.getWidth() * 0.18f;
        const float x0 = r.getX(), x1 = r.getRight(), y0 = r.getY(), y1 = r.getBottom(), ym = r.getCentreY();
        const float inset = t * 0.6f;

        const juce::Rectangle<float> segs[7] = {
            { x0 + inset, y0, x1 - x0 - 2 * inset, t },
            { x1 - t, y0 + inset, t, ym - y0 - inset },
            { x1 - t, ym, t, y1 - ym - inset },
            { x0 + inset, y1 - t, x1 - x0 - 2 * inset, t },
            { x0, ym, t, y1 - ym - inset },
            { x0, y0 + inset, t, ym - y0 - inset },
            { x0 + inset, ym - t * 0.5f, x1 - x0 - 2 * inset, t },
        };

        for (int i = 0; i < 7; ++i)
        {
            g.setColour ((bits >> i) & 1 ? ink.withAlpha (0.9f) : ink.withAlpha (0.06f));
            g.fillRoundedRectangle (segs[i].reduced (0.4f), t * 0.3f);
        }
    }

    void drawSevenSegmentText (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& text)
    {
        const float w = r.getWidth() / 2.0f;

        for (int i = 0; i < 2; ++i)
            drawSevenSegment (g, juce::Rectangle<float> (r.getX() + w * (float) i, r.getY(), w, r.getHeight()).reduced (2.5f, 0.0f),
                              i < text.length() ? text[i] : ' ');
    }
}

//==============================================================================
class FrontPanel::RoundButton : public juce::Button
{
public:
    RoundButton (const juce::String& name, bool isGrey) : juce::Button (name), grey (isGrey) {}

    bool lit = false;
    bool canLight = false;

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (3.0f);
        const auto d = juce::jmin (r.getWidth(), r.getHeight());
        r = r.withSizeKeepingCentre (d, d);

        if (canLight && lit)
        {
            g.setColour (juce::Colour (0x5592ff4a));
            g.fillEllipse (r.expanded (2.5f));
        }

        // Shadow and ring
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (r.translated (0.0f, 1.5f));
        g.setColour (grey ? juce::Colour (0xff7d7a72) : juce::Colour (0xff3a3a3e));
        g.fillEllipse (r);

        auto cap = r.reduced (d * 0.12f);
        juce::Colour top    = grey ? juce::Colour (0xffb9b6ae) : juce::Colour (0xff3d3d42);
        juce::Colour bottom = grey ? juce::Colour (0xff8f8c84) : juce::Colour (0xff111113);

        if (canLight && lit)
        {
            top = juce::Colour (0xffb8ff6a);
            bottom = juce::Colour (0xff4fb52a);
        }

        if (down)
            std::swap (top, bottom);
        else if (over)
            top = top.brighter (0.15f);

        g.setGradientFill (juce::ColourGradient (top, cap.getCentreX(), cap.getY(), bottom, cap.getCentreX(), cap.getBottom(), false));
        g.fillEllipse (cap);
    }

private:
    bool grey;
};

//==============================================================================
FrontPanel::FrontPanel (Mu50Panel& p, const Mu50Engine& e, std::atomic<float>& outputGain)
    : panel (p), engine (e), gain (outputGain)
{
    lookAndFeel = std::make_unique<juce::LookAndFeel_V4>();
    lookAndFeel->setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (0xff2a2a2d));
    lookAndFeel->setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff050505));
    lookAndFeel->setColour (juce::Slider::thumbColourId, juce::Colour (0xffd0d0d0));
    lookAndFeel->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2b2b2f));
    lookAndFeel->setColour (juce::TextButton::textColourOffId, bodyText);
    setLookAndFeel (lookAndFeel.get());

    auto refresh = [this] { repaint(); };

    playButton   = &addButton ("PLAY",      [this, refresh] { panel.pressPlay();     refresh(); }, false, true);
    editButton   = &addButton ("EDIT",      [this, refresh] { panel.pressEdit();     refresh(); }, false, true);
    utilButton   = &addButton ("UTIL",      [this, refresh] { panel.pressUtil();     refresh(); }, false, true);
    effectButton = &addButton ("EFFECT",    [this, refresh] { panel.pressEffect();   refresh(); }, false, true);
    modeButton   = &addButton ("MODE",      [this, refresh] { panel.pressMode();     refresh(); }, false, true);
    muteButton   = &addButton ("MUTE/SOLO", [this, refresh] { panel.pressMuteSolo(); refresh(); }, false, false);
    enterButton  = &addButton ("ENTER",     [this, refresh] { panel.pressEnter();    refresh(); }, false, false);
    exitButton   = &addButton ("EXIT",      [this, refresh] { panel.pressExit();     refresh(); }, false, false);

    playButton->canLight = true;

    // A mouse cannot press two buttons at once: Shift + click on a PART button
    // stands for "both PART buttons together" (ALL).
    auto partAction = [this, refresh] (int delta)
    {
        if (juce::ModifierKeys::currentModifiers.isShiftDown())
            panel.pressBothParts();
        else
            panel.pressPart (delta);

        refresh();
    };

    partDown   = &addButton ("PART -",   [partAction] { partAction (-1); }, true, false);
    partUp     = &addButton ("PART +",   [partAction] { partAction (+1); }, true, false);
    selectDown = &addButton ("SELECT -", [this, refresh] { panel.pressSelect (-1); refresh(); }, true, false);
    selectUp   = &addButton ("SELECT +", [this, refresh] { panel.pressSelect (+1); refresh(); }, true, false);
    valueDown  = &addButton ("VALUE -",  [this, refresh] { panel.pressValue (-1); refresh(); }, true, false);
    valueUp    = &addButton ("VALUE +",  [this, refresh] { panel.pressValue (+1); refresh(); }, true, false);

    partDown->setTooltip ("PART -   (Maj + clic : PART - et + ensemble = ALL)");
    partUp->setTooltip ("PART +   (Maj + clic : PART - et + ensemble = ALL)");
    enterButton->setTooltip ("ENTER   (double-clic : message MIDI du parametre)");

    copyButton.setTooltip ("Copier le message MIDI du parametre affiche");
    copyButton.onClick = [this]
    {
        const auto hex = panel.getCurrentMessageHex();

        if (hex.isNotEmpty())
            juce::SystemClipboard::copyTextToClipboard (hex);
    };
    addAndMakeVisible (copyButton);

    volumeKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    volumeKnob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    volumeKnob.setRange (0.0, 1.0);
    volumeKnob.setValue (gain.load(), juce::dontSendNotification);
    volumeKnob.onValueChange = [this] { gain = (float) volumeKnob.getValue(); };
    volumeKnob.setTooltip ("POWER/VOL : volume de sortie");
    addAndMakeVisible (volumeKnob);

    startTimerHz (30);
}

FrontPanel::~FrontPanel()
{
    setLookAndFeel (nullptr);
}

FrontPanel::RoundButton& FrontPanel::addButton (const juce::String& label, std::function<void()> action, bool repeats, bool grey)
{
    auto* b = buttons.add (new RoundButton (label, grey));
    b->onClick = std::move (action);

    if (repeats)
        b->setRepeatSpeed (400, 90, 25); // held down: repeats, faster and faster

    addAndMakeVisible (b);
    return *b;
}

void FrontPanel::timerCallback()
{
    for (int p = 0; p < Mu50Engine::numParts; ++p)
    {
        const int v = engine.meterVelocity[(size_t) p].exchange (0);
        meters[(size_t) p] = v > 0 ? juce::jmax (meters[(size_t) p], (float) v / 127.0f)
                                   : meters[(size_t) p] * 0.86f;
    }

    const bool playLit = panel.getScreen().page == Mu50Panel::Page::play;

    if (playButton->lit != playLit)
    {
        playButton->lit = playLit;
        playButton->repaint();
    }

    repaint (lcdBounds);
}

//==============================================================================
void FrontPanel::resized()
{
    plateBounds = { 228, 14, 560, 212 };
    lcdBounds   = { 244, 42, 420, 150 };
    dotBounds   = { lcdBounds.getX() + 12, lcdBounds.getY() + 10, dotsWide * 3, dotsHigh * 3 };

    volumeKnob.setBounds (128, 138, 50, 50);

    const int small = 26;
    playButton->setBounds   (724, 56,  small, small);
    editButton->setBounds   (758, 56,  small, small);
    utilButton->setBounds   (724, 108, small, small);
    effectButton->setBounds (758, 108, small, small);
    modeButton->setBounds   (724, 160, small, small);

    const int big = 32;
    muteButton->setBounds  (872, 44,  big, big);
    enterButton->setBounds (872, 108, big, big);
    exitButton->setBounds  (872, 170, big, big);

    partDown->setBounds   (948, 44,  big, big);
    partUp->setBounds     (1000, 44, big, big);
    selectDown->setBounds (948, 108, big, big);
    selectUp->setBounds   (1000, 108, big, big);
    valueDown->setBounds  (948, 170, big, big);
    valueUp->setBounds    (1000, 170, big, big);

    copyButton.setBounds (1046, 173, 78, 26);
}

void FrontPanel::paint (juce::Graphics& g)
{
    paintBody (g);
    paintPlate (g);
    paintLcd (g);
}

void FrontPanel::paintBody (juce::Graphics& g)
{
    auto body = getLocalBounds().toFloat().reduced (2.0f);
    g.setGradientFill (juce::ColourGradient (bodyTop, 0, body.getY(), bodyBottom, 0, body.getBottom(), false));
    g.fillRoundedRectangle (body, 5.0f);
    g.setColour (juce::Colour (0xff2e2e33));
    g.drawRoundedRectangle (body, 5.0f, 1.5f);

    // Brand
    g.setColour (bodyText);
    g.setFont (sans (17.0f));
    g.drawText ("VENUS AUDIO", 22, 16, 190, 22, juce::Justification::centredLeft);

    // Jacks and the INPUT knob (drawn only: the INPUT section is not emulated)
    auto jack = [&g] (float cx, float cy, float r)
    {
        g.setColour (juce::Colour (0xff4a4a50));
        g.fillEllipse (cx - r - 3, cy - r - 3, 2 * r + 6, 2 * r + 6);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff9a9aa0), cx, cy - r, juce::Colour (0xff3a3a40), cx, cy + r, false));
        g.fillEllipse (cx - r, cy - r, 2 * r, 2 * r);
        g.setColour (juce::Colours::black);
        g.fillEllipse (cx - r * 0.45f, cy - r * 0.45f, r * 0.9f, r * 0.9f);
    };

    auto knob = [&g] (float cx, float cy, float r)
    {
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillEllipse (cx - r, cy - r + 2, 2 * r, 2 * r);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3c3c41), cx, cy - r, juce::Colour (0xff0e0e10), cx, cy + r, false));
        g.fillEllipse (cx - r, cy - r, 2 * r, 2 * r);
        g.setColour (juce::Colour (0xffcfcfcf));
        g.drawLine (cx, cy, cx - r * 0.55f, cy - r * 0.55f, 2.0f);
    };

    jack (60, 92, 13);
    knob (152, 92, 17);
    jack (60, 163, 9);

    g.setColour (bodyText);
    g.setFont (sans (11.0f));
    g.drawText ("INPUT", 118, 56, 70, 14, juce::Justification::centred);

    g.setColour (bodyText.withAlpha (0.6f));
    for (float x = 82; x < 132; x += 4)
        g.fillRect (x, 92.0f, 2.0f, 1.0f);

    g.setColour (bodyText);
    g.drawText ("PHONES", 26, 128, 70, 14, juce::Justification::centred);
    g.drawText ("POWER/VOL", 113, 124, 80, 14, juce::Justification::centred);
    g.setFont (sans (9.0f));
    g.drawText ("PUSH ON/OFF", 113, 190, 80, 12, juce::Justification::centred);

    // Right section labels
    g.setFont (sans (11.0f));
    g.drawText ("MUTE/", 806, 46, 60, 14, juce::Justification::centredRight);
    g.drawText ("SOLO", 806, 59, 60, 14, juce::Justification::centredRight);
    g.drawText ("ENTER", 806, 117, 60, 14, juce::Justification::centredRight);
    g.drawText ("EXIT", 806, 179, 60, 14, juce::Justification::centredRight);

    auto pairLabel = [&g] (const juce::String& text, int y)
    {
        g.drawText (juce::String::fromUTF8 ("\xe2\x8a\x96 ") + text + juce::String::fromUTF8 (" \xe2\x8a\x95"),
                    939, y, 100, 14, juce::Justification::centred);
    };

    pairLabel ("PART", 26);
    pairLabel ("SELECT", 92);
    pairLabel ("VALUE", 154);

    // "ALL" bracket under PART: both PART buttons together
    g.setFont (sans (9.0f));
    g.drawText ("ALL", 974, 77, 30, 10, juce::Justification::centred);
    g.drawLine (962, 82, 972, 82, 1.0f);
    g.drawLine (1006, 82, 1016, 82, 1.0f);

    g.setColour (bodyText.withAlpha (0.55f));
    g.drawText ("Maj+clic PART = ALL", 1042, 54, 96, 12, juce::Justification::centredLeft);
    g.drawText ("2 x ENTER = SysEx", 1042, 118, 96, 12, juce::Justification::centredLeft);
}

void FrontPanel::paintPlate (juce::Graphics& g)
{
    auto plate = plateBounds.toFloat();
    g.setGradientFill (juce::ColourGradient (plateLight, 0, plate.getY(), plateDark, 0, plate.getBottom(), false));
    g.fillRoundedRectangle (plate, 3.0f);
    g.setColour (juce::Colour (0xff6e6655));
    g.drawRoundedRectangle (plate, 3.0f, 1.0f);

    // "TONE GENERATOR  MU50" header, MU50 in slanted outline letters
    g.setColour (plateText);
    g.setFont (sans (11.0f));
    g.drawText ("TONE GENERATOR", lcdBounds.getX() + 4, 20, 120, 16, juce::Justification::centredLeft);

    juce::GlyphArrangement ga;
    ga.addLineOfText (sans (24.0f), "MU50", 0.0f, 0.0f);
    juce::Path title;
    ga.createPath (title);
    title.applyTransform (juce::AffineTransform::shear (-0.25f, 0.0f).translated ((float) lcdBounds.getX() + 128.0f, 36.0f));
    g.strokePath (title, juce::PathStrokeType (1.3f));

    // Labels under the LCD icons
    g.setFont (sans (9.5f));
    const float iconX = (float) dotBounds.getX();

    for (const auto& c : iconColumns)
        g.drawText (c.label, juce::Rectangle<float> (iconX + c.x - 8.0f, (float) lcdBounds.getBottom() + 7.0f, c.w + 16.0f, 12.0f),
                    juce::Justification::centred);

    // Mode list with the current mode marked
    const auto screen = panel.getScreen();
    const float mx = (float) lcdBounds.getRight() + 8.0f;

    g.setFont (sans (16.0f));
    g.drawText ("XG", juce::Rectangle<float> (mx, 64.0f, 40.0f, 20.0f), juce::Justification::centredLeft);

    g.setFont (sans (8.5f));
    const char* modes[] = { "XG", "TG300B", "C/M", "DOC", "PERFORM" };
    float y = 128.0f;

    for (auto* m : modes)
    {
        const bool current = screen.mode == m;
        g.drawText ((current ? juce::String::fromUTF8 ("\xe2\x97\x80") : juce::String (" ")) + " " + juce::String (m),
                    juce::Rectangle<float> (mx, y, 48.0f, 11.0f), juce::Justification::centredLeft);
        y += 11.0f;
    }

    // Labels above the plate buttons
    g.setFont (sans (8.5f));
    auto labelAbove = [&g] (juce::Component* b, const juce::String& text)
    {
        g.drawText (text, b->getX() - 12, b->getY() - 12, b->getWidth() + 24, 12, juce::Justification::centred);
    };

    labelAbove (playButton, "PLAY");
    labelAbove (editButton, "EDIT");
    labelAbove (utilButton, "UTIL");
    labelAbove (effectButton, "EFFECT");
    labelAbove (modeButton, "MODE");
}

//==============================================================================
void FrontPanel::renderDots (const Mu50Panel::Screen& s)
{
    // Drawn in black on a transparent image; white marks "inverse" dots (off).
    dots.clear (dots.getBounds());
    juce::Graphics g (dots);

    auto text = [&g] (const juce::String& t, int x, int y, int w, int h, float size, juce::Colour c)
    {
        g.setColour (c);
        g.setFont (mono (size));
        g.drawText (t, x, y, w, h, juce::Justification::centredLeft, false);
    };

    const auto black = juce::Colours::black;

    using P = Mu50Panel::Page;

    if (s.page == P::menu || s.page == P::params || s.page == P::confirm || s.page == P::mode)
    {
        if (s.hasPartBars)
        {
            // Value of the parameter for each part, the selected part underlined.
            g.setColour (black);

            for (int p = 0; p < Mu50Engine::numParts; ++p)
            {
                const int x = 1 + p * 4;
                const int h = 1 + juce::roundToInt (s.partBars[(size_t) p] * 23.0f);
                g.fillRect (x, 25 - h, 3, h);

                if (p == s.part)
                    g.fillRect (x, 27, 3, 2);
                else
                    g.fillRect (x + 1, 28, 1, 1);
            }
        }
        else
        {
            text (s.leftTitle, 1, 0, 64, 14, 11.0f, black);
            text (s.leftSub, 1, 15, 64, 14, 9.5f, black);
        }

        text (s.line1, 68, 0, 64, 14, 11.5f, black);
        text (s.line2, 68, 15, 64, 14, 11.5f, black);
        return;
    }

    if (s.page != P::play)
    {
        // Message pages use the whole dot matrix.
        text (s.messageTitle, 1, 0, dotsWide - 2, 13, 11.0f, black);
        text (s.message, 1, 16, dotsWide - 2, 12, s.page == P::sysex ? 8.5f : 9.0f, black);
        return;
    }

    // 16 level meters on the left
    g.setColour (black);

    for (int p = 0; p < Mu50Engine::numParts; ++p)
    {
        const int x = 1 + p * 4;
        const int h = juce::roundToInt (meters[(size_t) p] * 24.0f);

        if (h > 0)
            g.fillRect (x, 25 - h, 3, h);

        // dotted base line, solid under the selected part
        if (p == s.part && ! s.allPart)
            g.fillRect (x, 27, 3, 2);
        else
            g.fillRect (x + 1, 28, 1, 1);
    }

    // Two text lines on the right
    const juce::String arrow = juce::String::fromUTF8 ("\xe2\x96\xb6");
    juce::String line1, line2;

    if (s.cursorOnBank || s.cursorOnProgram)
    {
        line1 = arrow + (s.cursorOnBank ? "BANK" + s.bank : "PGM#" + s.program);
        line2 = s.voiceName;
    }
    else
    {
        line1 = arrow + s.paramName;
        line2 = "=" + s.paramValue;
    }

    text (line1, 68, 0, 64, 14, 11.5f, black);
    text (line2, 68, 15, 64, 14, 11.5f, black);

    if (s.muteState.isNotEmpty())
    {
        g.setColour (black);
        g.fillRect (106, 16, 26, 11);
        text (s.muteState, 107, 16, 25, 11, 8.0f, juce::Colours::white);
    }
}

void FrontPanel::paintLcd (juce::Graphics& g)
{
    auto bezel = lcdBounds.toFloat();
    g.setColour (juce::Colour (0xff141410));
    g.fillRoundedRectangle (bezel.expanded (4.0f), 4.0f);

    // Backlight: brighter in the middle
    g.setGradientFill (juce::ColourGradient (lcdGlow, bezel.getCentreX(), bezel.getCentreY(),
                                             lcdEdge, bezel.getX(), bezel.getY(), true));
    g.fillRect (bezel);

    const auto screen = panel.getScreen();
    renderDots (screen);

    // Dot matrix: every dot drawn, "off" dots faintly visible
    const juce::Image::BitmapData data (dots, juce::Image::BitmapData::readOnly);
    const float pitch = 3.0f;

    for (int y = 0; y < dotsHigh; ++y)
    {
        for (int x = 0; x < dotsWide; ++x)
        {
            const auto px = data.getPixelColour (x, y);
            const bool drawn = px.getAlpha() > 110;
            const bool on = drawn && px.getBrightness() < 0.5f;

            g.setColour (ink.withAlpha (on ? 0.88f : (drawn ? 0.0f : 0.06f)));
            g.fillRect ((float) dotBounds.getX() + (float) x * pitch, (float) dotBounds.getY() + (float) y * pitch,
                        pitch - 0.6f, pitch - 0.6f);
        }
    }

    // Segment icon row
    auto row = juce::Rectangle<float> ((float) dotBounds.getX(), (float) dotBounds.getBottom() + 8.0f,
                                       (float) dotBounds.getWidth(), (float) lcdBounds.getBottom() - (float) dotBounds.getBottom() - 16.0f);
    paintSegmentRow (g, row, screen);
}

void FrontPanel::paintSegmentRow (juce::Graphics& g, juce::Rectangle<float> row, const Mu50Panel::Screen& s)
{
    auto column = [&row] (const juce::String& key)
    {
        for (const auto& c : iconColumns)
            if (key == c.key)
                return juce::Rectangle<float> (row.getX() + c.x, row.getY(), c.w, row.getHeight());

        return juce::Rectangle<float>();
    };

    const auto on  = ink.withAlpha (0.9f);
    const auto off = ink.withAlpha (0.06f);

    // PART and MIDI: 7-segment numbers
    drawSevenSegmentText (g, column ("PART").reduced (2.0f, 3.0f),
                          s.allPart ? juce::String ("AL") : juce::String (s.part + 1).paddedLeft (' ', 2));
    drawSevenSegmentText (g, column ("MIDI").reduced (2.0f, 3.0f),
                          s.allPart ? juce::String ("  ") : s.receiveChannel > 15 ? juce::String ("oF")
                                                                                  : juce::String (s.receiveChannel + 1).paddedLeft (' ', 2));

    // BANK/PGM#: a small keyboard (or drum) symbol
    {
        auto r = column ("BANK").reduced (6.0f, 7.0f);
        g.setColour (on);

        if (s.isDrum)
        {
            auto drum = r.withSizeKeepingCentre (r.getHeight() * 1.4f, r.getHeight() * 0.8f);
            g.drawEllipse (drum.withHeight (drum.getHeight() * 0.4f), 1.5f);
            g.drawLine (drum.getX(), drum.getY() + drum.getHeight() * 0.2f, drum.getX(), drum.getBottom(), 1.5f);
            g.drawLine (drum.getRight(), drum.getY() + drum.getHeight() * 0.2f, drum.getRight(), drum.getBottom(), 1.5f);
            g.drawLine (drum.getX(), drum.getBottom(), drum.getRight(), drum.getBottom(), 1.5f);
        }
        else
        {
            g.fillRect (r.withWidth (r.getWidth() * 0.25f));
            auto keys = r.withTrimmedLeft (r.getWidth() * 0.3f);
            g.drawRect (keys, 1.2f);

            for (int k = 1; k < 4; ++k)
                g.fillRect (keys.getX() + keys.getWidth() * (float) k / 4.0f - 1.5f, keys.getY(), 3.0f, keys.getHeight() * 0.55f);
        }
    }

    // VOL / EXP: stacked bars
    auto stack = [&] (const juce::String& key, int value)
    {
        auto r = column (key).reduced (6.0f, 2.0f);
        const int segments = 6;
        const int lit = juce::roundToInt ((float) value / 127.0f * (float) segments);
        const float h = r.getHeight() / (float) segments;

        for (int i = 0; i < segments; ++i)
        {
            g.setColour (i < lit ? on : off);
            g.fillRect (r.getX(), r.getBottom() - h * (float) (i + 1) + 1.0f, r.getWidth(), h - 1.5f);
        }
    };

    stack ("VOL", s.volume);
    stack ("EXP", s.expression);

    // PAN: a knob with its pointer ("?" for random)
    {
        auto r = column ("PAN");
        const float d = juce::jmin (r.getWidth(), r.getHeight()) - 4.0f;
        auto circle = r.withSizeKeepingCentre (d, d);
        g.setColour (on);
        g.drawEllipse (circle, 1.4f);

        if (s.pan != 0)
        {
            const float angle = juce::jmap ((float) s.pan, 1.0f, 127.0f, -2.36f, 2.36f);
            const auto c = circle.getCentre();
            g.drawLine (c.x, c.y, c.x + std::sin (angle) * d * 0.5f, c.y - std::cos (angle) * d * 0.5f, 2.0f);
        }
        else
        {
            g.setFont (mono (9.0f));
            g.drawText ("?", circle, juce::Justification::centred);
        }
    }

    // REV / CHO / VAR: wedges filling from the bottom
    auto wedge = [&] (const juce::String& key, int value)
    {
        auto r = column (key).reduced (3.0f, 2.0f);
        const int segments = 5;
        const int lit = juce::roundToInt ((float) value / 127.0f * (float) segments);
        const float h = r.getHeight() / (float) segments;

        for (int i = 0; i < segments; ++i)
        {
            const float w = r.getWidth() * (0.3f + 0.7f * (float) (i + 1) / (float) segments);
            g.setColour (i < lit ? on : off);
            g.fillRect (r.getCentreX() - w * 0.5f, r.getBottom() - h * (float) (i + 1) + 1.0f, w, h - 1.5f);
        }
    };

    wedge ("REV", s.reverb);
    wedge ("CHO", s.chorus);
    wedge ("VAR", s.variation);

    // KEY: note shift
    {
        g.setColour (on);
        g.setFont (mono (17.0f));
        g.drawText (s.noteShift > 0 ? "+" + juce::String (s.noteShift) : juce::String (s.noteShift),
                    column ("KEY"), juce::Justification::centred);
    }

    // Marker under the icon of the selected parameter
    if (s.selectedIcon.isNotEmpty() && s.page == Mu50Panel::Page::play)
    {
        auto r = column (s.selectedIcon);
        const float cx = r.getCentreX(), y = r.getBottom() + 1.0f;
        juce::Path tri;
        tri.addTriangle (cx - 4.0f, y, cx + 4.0f, y, cx, y + 4.0f);
        g.setColour (on);
        g.fillPath (tri);
    }
}
