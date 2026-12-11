#include "FrontPanel.h"
#include "BinaryData.h"
#include <limits>
#include "LcdFont.h"
#include "Skin.h"

namespace
{
    // Colours taken from photos of the real unit and from the design mock-up.
    const juce::Colour bodyText     { Skin::print };     // cream printing
    const juce::Colour plateBase    { 0xffe0c69e };      // champagne plate
    const juce::Colour bronzeHi     { 0xffe2c38a };
    const juce::Colour bronzeMid    { 0xffa67f4a };
    const juce::Colour bronzeLo     { 0xff4e3519 };
    const juce::Colour plateText    { Skin::plateText };
    const juce::Colour lcdGlow      { 0xffd2f54a };
    const juce::Colour ink          { 0xff15210a };

    // Nunito Sans; the sizes of the older code were for a font with bigger capitals.
    juce::Font sans (float h, bool bold = true)
    {
        return Skin::font (h * 1.3f, bold ? Skin::Weight::bold : Skin::Weight::semiBold);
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
        const int n = juce::jmax (1, text.length());
        const float w = r.getWidth() / (float) n;

        for (int i = 0; i < n; ++i)
            drawSevenSegment (g, juce::Rectangle<float> (r.getX() + w * (float) i, r.getY(), w, r.getHeight()).reduced (2.5f, 0.0f),
                              i < text.length() ? text[i] : ' ');
    }

    //==========================================================================
    // Brushed metal: fine horizontal streaks, made once and cached.
    juce::Image makeBrushed (int w, int h, juce::Colour base, float streakAmount, juce::int64 seed)
    {
        juce::Image img (juce::Image::ARGB, juce::jmax (1, w), juce::jmax (1, h), false);
        juce::Random rnd (seed);
        juce::Image::BitmapData data (img, juce::Image::BitmapData::writeOnly);

        std::vector<float> rowShade ((size_t) h);
        float walk = 0.0f;

        for (auto& r : rowShade)
        {
            walk = walk * 0.5f + (rnd.nextFloat() - 0.5f) * 0.6f;
            r = walk;
        }

        for (int y = 0; y < h; ++y)
        {
            float streak = 0.0f;

            for (int x = 0; x < w; ++x)
            {
                streak = streak * 0.995f + (rnd.nextFloat() - 0.5f) * 0.08f;
                const float n = (rowShade[(size_t) y] + streak + (rnd.nextFloat() - 0.5f) * 0.5f) * streakAmount;
                data.setPixelColour (x, y, n >= 0 ? base.brighter (n) : base.darker (-n));
            }
        }

        return img;
    }

    void softShadow (juce::Graphics& g, juce::Rectangle<float> r, float radius, float spread, float alpha, float dy)
    {
        for (int i = 6; i >= 1; --i)
        {
            const float k = (float) i / 6.0f;
            g.setColour (juce::Colours::black.withAlpha (alpha * (1.0f - k) * 0.35f));
            g.fillRoundedRectangle (r.translated (0.0f, dy).expanded (spread * k), radius + spread * k);
        }
    }

    // Concentric "machined" aluminium: brightness follows the angle around the
    // centre, like light on a turned metal surface (anisotropic reflection).
    void fillTurnedMetal (juce::Graphics& g, juce::Point<float> c, float r, float lightAngle,
                          juce::Colour dark, juce::Colour light)
    {
        constexpr int steps = 120;
        const float twoPi = juce::MathConstants<float>::twoPi;

        for (int i = 0; i < steps; ++i)
        {
            const float a0 = (float) i / (float) steps * twoPi;
            const float a1 = (float) (i + 1) / (float) steps * twoPi + 0.01f;
            const float mid = 0.5f * (a0 + a1);
            const float k = std::pow (std::abs (std::cos (mid - lightAngle)), 3.0f);
            juce::Path seg;
            seg.addPieSegment (c.x - r, c.y - r, 2 * r, 2 * r, a0, a1, 0.0f);
            g.setColour (dark.interpolatedWith (light, k));
            g.fillPath (seg);
        }

        // fine turning rings
        for (float rr = 1.5f; rr < r; rr += 1.3f)
        {
            g.setColour ((((int) (rr * 7.0f)) % 3 == 0 ? juce::Colours::white : juce::Colours::black).withAlpha (0.05f));
            g.drawEllipse (c.x - rr, c.y - rr, 2 * rr, 2 * rr, 0.5f);
        }
    }

    class PanelLook : public juce::LookAndFeel_V4
    {
    public:
        explicit PanelLook (Skin::KnobStyle style = Skin::KnobStyle::mixer) : knobStyle (style) {}

        void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                               float startAngle, float endAngle, juce::Slider&) override
        {
            const auto c = juce::Rectangle<int> (x, y, w, h).toFloat().getCentre();
            const bool mixer = knobStyle == Skin::KnobStyle::mixer;
            const float capR = (float) juce::jmin (w, h) * (mixer ? 0.5f / 1.69f : 0.5f / 1.72f);
            Skin::paintKnob (g, c, capR, startAngle + pos * (endAngle - startAngle), knobStyle);
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
        {
            // Glossy near-black key; toggles carry a round LED, lime when ON.
            const auto r = b.getLocalBounds().toFloat().reduced (1.5f).withTrimmedBottom (1.0f);
            Skin::paintKey (g, r, over && b.isEnabled(), down, juce::jmin (7.0f, r.getHeight() * 0.3f));

            if (! b.getClickingTogglesState())
                return;

            const float ledR = juce::jlimit (3.2f, 4.4f, r.getHeight() * 0.17f);

            if (b.getProperties().contains ("trayKey"))
            {
                // On the tray keys the LED sits in a small metal bezel
                const juce::Point<float> c (r.getX() + 14.0f, r.getCentreY() + 0.5f);
                const float ringR = ledR + 2.6f;
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3e3832), c.x, c.y - ringR,
                                                         juce::Colour (0xff6e665c), c.x, c.y + ringR, false));
                g.fillEllipse (c.x - ringR, c.y - ringR, ringR * 2.0f, ringR * 2.0f);
                g.setColour (juce::Colours::black.withAlpha (0.6f));
                g.drawEllipse (c.x - ringR, c.y - ringR, ringR * 2.0f, ringR * 2.0f, 0.8f);
                Skin::paintLed (g, c, ledR, b.getToggleState());
                return;
            }

            Skin::paintLed (g, { r.getX() + 12.5f, r.getCentreY() }, ledR, b.getToggleState());
        }

        void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                               juce::Slider::SliderStyle style, juce::Slider& s) override
        {
            if (style != juce::Slider::LinearHorizontal && style != juce::Slider::LinearVertical)
            {
                LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, minPos, maxPos, style, s);
                return;
            }

            // Black slot, glowing lime track, pearl ball
            const bool horizontal = style == juce::Slider::LinearHorizontal;
            const auto area = juce::Rectangle<int> (x, y, w, h).toFloat();
            const float thick = 7.0f;
            const auto slot = horizontal ? juce::Rectangle<float> (area.getX(), area.getCentreY() - thick * 0.5f, area.getWidth(), thick)
                                         : juce::Rectangle<float> (area.getCentreX() - thick * 0.5f, area.getY(), thick, area.getHeight());

            Skin::paintSlot (g, slot, horizontal);
            Skin::paintLitTrack (g, horizontal ? slot.withRight (pos) : slot.withTop (pos), horizontal,
                                 s.findColour (juce::Slider::trackColourId).withAlpha (1.0f));

            const auto c = horizontal ? juce::Point<float> (pos, slot.getCentreY()) : juce::Point<float> (slot.getCentreX(), pos);
            Skin::paintBall (g, c, 9.0f);
        }

        int getSliderThumbRadius (juce::Slider&) override { return 9; }

        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool down) override
        {
            auto text = b.getButtonText();
            auto area = b.getLocalBounds().toFloat().reduced (4.0f, 0.0f).translated (0.0f, down ? 0.5f : -0.5f);

            if (b.getClickingTogglesState())
                area = area.withTrimmedLeft (16.0f);   // after the LED

            // A fold-out key ends with an arrow: drawn, the fonts have none
            int arrow = 0;
            if (text.endsWith (juce::String::fromUTF8 ("\xe2\x96\xb4"))) arrow = 1;
            if (text.endsWith (juce::String::fromUTF8 ("\xe2\x96\xbe"))) arrow = -1;
            if (arrow != 0)
                text = text.dropLastCharacters (1).trimEnd();

            const auto font = getTextButtonFont (b, b.getHeight());
            const auto colour = b.findColour (b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId)
                                  .withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f);
            g.setFont (font);

            if (arrow != 0)
            {
                juce::GlyphArrangement ga;
                ga.addLineOfText (font, text, 0.0f, 0.0f);
                const float textW = ga.getBoundingBox (0, -1, true).getWidth();
                const float total = textW + 14.0f;
                const auto line = area.withSizeKeepingCentre (juce::jmin (total, area.getWidth()), area.getHeight());
                Skin::paintPrint (g, text, line.withWidth (textW + 1.0f), juce::Justification::centredLeft, colour);
                Skin::paintTriangle (g, { line.getX() + textW + 10.0f, line.getCentreY() }, 7.0f,
                                     arrow > 0 ? Skin::Direction::up : Skin::Direction::down, colour);
                return;
            }

            g.setColour (juce::Colours::black.withAlpha (0.85f));
            g.drawFittedText (text, area.translated (0.0f, 1.0f).toNearestInt(), juce::Justification::centred, 1, 0.75f);
            g.setColour (colour);
            g.drawFittedText (text, area.toNearestInt(), juce::Justification::centred, 1, 0.75f);
        }

        // The number under a slider: big white digits in a black box
        void drawLabel (juce::Graphics& g, juce::Label& label) override
        {
            if (dynamic_cast<juce::Slider*> (label.getParentComponent()) == nullptr)
            {
                LookAndFeel_V4::drawLabel (g, label);
                return;
            }

            Skin::paintValueBox (g, label.getLocalBounds().toFloat());

            if (! label.isBeingEdited())
            {
                g.setFont (Skin::font (juce::jmin (20.0f, (float) label.getHeight() * 1.0f), Skin::Weight::bold));
                g.setColour (label.findColour (juce::Label::textColourId));
                g.drawFittedText (label.getText(), label.getLocalBounds().reduced (2, 0), juce::Justification::centred, 1, 0.8f);
            }
        }

        juce::Font getLabelFont (juce::Label& label) override
        {
            if (dynamic_cast<juce::Slider*> (label.getParentComponent()) != nullptr)
                return Skin::font (juce::jmin (20.0f, (float) label.getHeight() * 1.0f), Skin::Weight::bold);

            return LookAndFeel_V4::getLabelFont (label);
        }

        juce::Font getPopupMenuFont() override
        {
            return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::bold));
        }

        juce::Font getTextButtonFont (juce::TextButton&, int height) override
        {
            return Skin::font (juce::jlimit (12.0f, 18.0f, (float) height * 0.7f), Skin::Weight::extraBold);
        }

    private:
        Skin::KnobStyle knobStyle;
    };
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
        // A round key sunk in a collar. On the plate: a cream cap in a golden
        // collar; on the black case: a dark glossy cap in a bronze one. The
        // cap stands above the panel: its side shows at the bottom right.
        const bool pearl = grey;
        const auto bounds = getLocalBounds().toFloat();
        const float D = juce::jmin (bounds.getWidth(), bounds.getHeight()) - 4.0f;
        const auto ring = bounds.withSizeKeepingCentre (D, D).translated (0.0f, -0.5f);
        const auto c = ring.getCentre();
        const float R = D * 0.5f;

        // shadow of the collar on the panel
        for (int i = 4; i >= 1; --i)
        {
            const float e = (float) i * 0.6f;
            g.setColour (juce::Colours::black.withAlpha (pearl ? 0.08f : 0.14f));
            g.fillEllipse (ring.expanded (e).translated (0.4f, 1.3f));
        }

        // the collar, lit from the top left
        {
            juce::ColourGradient collar (pearl ? juce::Colour (0xfffaf0d8) : juce::Colour (0xff6e6054), c.x - R * 0.7f, c.y - R * 0.7f,
                                         pearl ? juce::Colour (0xff94743e) : juce::Colour (0xff141210), c.x + R * 0.6f, c.y + R * 0.8f, false);
            collar.addColour (0.5, pearl ? juce::Colour (0xffdcc08c) : juce::Colour (0xff2c2622));
            g.setGradientFill (collar);
            g.fillEllipse (ring);
            g.setColour (juce::Colours::black.withAlpha (pearl ? 0.45f : 0.75f));
            g.drawEllipse (ring.reduced (0.25f), 0.7f);

            if (! pearl)
            {
                // a copper glint along the lower right of the dark collar
                juce::Path arc;
                arc.addCentredArc (c.x, c.y, R - 1.0f, R - 1.0f, 0.0f, 1.7f, 3.2f, true);
                g.setColour (juce::Colour (0xa0b4906c));
                g.strokePath (arc, juce::PathStrokeType (1.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
        }

        // the dark moat around the cap
        const float moatR = R - (pearl ? 2.4f : 2.6f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff040302), c.x, c.y - moatR,
                                                 pearl ? juce::Colour (0xff2c1e10) : juce::Colour (0xff100e0d), c.x, c.y + moatR, false));
        g.fillEllipse (c.x - moatR, c.y - moatR, 2 * moatR, 2 * moatR);

        // the cap: its side, then its domed top (pushed down when pressed)
        const float capR = moatR - (pearl ? 2.2f : 2.4f);
        const auto top  = c.translated (down ? 0.1f : -0.6f, down ? 0.3f : -0.8f);
        const auto side = c.translated (0.5f, 0.9f);

        if (! down)
        {
            g.setGradientFill (juce::ColourGradient (pearl ? juce::Colour (0xff7c705e) : juce::Colour (0xff2a2622), side.x - capR, side.y - capR,
                                                     pearl ? juce::Colour (0xffcabda6) : juce::Colour (0xff5e5650), side.x + capR * 0.7f, side.y + capR * 0.7f, false));
            g.fillEllipse (side.x - capR, side.y - capR, 2 * capR, 2 * capR);
        }

        juce::Colour hi  = pearl ? juce::Colour (0xfffefbf4) : juce::Colour (0xffded2c4);
        juce::Colour mid = pearl ? juce::Colour (0xffe4dccd) : juce::Colour (0xff4c4640);
        juce::Colour lo  = pearl ? juce::Colour (0xffa89c88) : juce::Colour (0xff161412);

        if (down)
        {
            hi = hi.darker (0.2f); mid = mid.darker (0.2f); lo = lo.darker (0.15f);
        }
        else if (over)
        {
            hi = hi.brighter (0.1f); mid = mid.brighter (0.08f);
        }

        juce::ColourGradient dome (hi, top.x - capR * 0.38f, top.y - capR * 0.48f, lo, top.x + capR * 0.75f, top.y + capR * 1.0f, true);
        dome.addColour (pearl ? 0.45 : 0.34, mid);
        g.setGradientFill (dome);
        g.fillEllipse (top.x - capR, top.y - capR, 2 * capR, 2 * capR);

        // PLAY, lit: the green light shines through the pearl cap
        if (canLight && lit)
        {
            g.setColour (juce::Colour (0x4a84ff3c));
            g.fillEllipse (top.x - capR, top.y - capR, 2 * capR, 2 * capR);
        }

        g.setColour (juce::Colours::black.withAlpha (pearl ? 0.3f : 0.55f));
        g.drawEllipse (top.x - capR, top.y - capR, 2 * capR, 2 * capR, 0.6f);

        // specular highlight
        const juce::Rectangle<float> spec (top.x - capR * 0.66f, top.y - capR * 0.8f, capR * 0.9f, capR * 0.6f);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (down ? 0.2f : (pearl ? 0.75f : 0.32f)), spec.getCentreX(), spec.getY(),
                                                 juce::Colours::white.withAlpha (0.0f), spec.getCentreX(), spec.getBottom(), false));
        g.fillEllipse (spec);

        // Status LED (PLAY), on the collar at the top left
        if (canLight)
        {
            const juce::Point<float> led (c.x - R * 0.72f, c.y - R * 0.72f);
            const float lr = 3.0f;

            if (lit)
            {
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xa060ff30), led.x, led.y, juce::Colour (0x0060ff30), led.x + lr * 3.5f, led.y, true));
                g.fillEllipse (led.x - lr * 3.5f, led.y - lr * 3.5f, lr * 7.0f, lr * 7.0f);
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff0ffe0), led.x - 0.8f, led.y - 1.0f,
                                                         juce::Colour (0xff3cd024), led.x, led.y + lr, true));
            }
            else
            {
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a5a3c), led.x - 0.8f, led.y - 1.0f,
                                                         juce::Colour (0xff1a2414), led.x, led.y + lr, true));
            }

            g.fillEllipse (led.x - lr, led.y - lr, 2 * lr, 2 * lr);
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.drawEllipse (led.x - lr, led.y - lr, 2 * lr, 2 * lr, 0.6f);
        }
    }

private:
    bool grey;
};

//==============================================================================
FrontPanel::FrontPanel (Mu50Panel& p, const Mu50Engine& e, std::atomic<float>& outputGain,
                        std::atomic<float>& inputGain, const std::atomic<bool>& inputConnected,
                        std::atomic<bool>& powered)
    : panel (p), engine (e), gain (outputGain), inGain (inputGain), inConnected (inputConnected), power (powered)
{
    lookAndFeel = std::make_unique<PanelLook> (Skin::KnobStyle::front);

    // Lists opened from the LCD look like the LCD: green backlight, dark ink.
    lookAndFeel->setColour (juce::PopupMenu::backgroundColourId, lcdGlow);
    lookAndFeel->setColour (juce::PopupMenu::textColourId, ink);
    lookAndFeel->setColour (juce::PopupMenu::headerTextColourId, ink);
    lookAndFeel->setColour (juce::PopupMenu::highlightedBackgroundColourId, ink);
    lookAndFeel->setColour (juce::PopupMenu::highlightedTextColourId, lcdGlow);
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

    partDown->setTooltip ("PART -   (Shift + click: PART - and + together = ALL)");
    partUp->setTooltip ("PART +   (Shift + click: PART - and + together = ALL)");
    enterButton->setTooltip ("ENTER   (double-click: MIDI message of the parameter)");

    copyButton.setTooltip ("Copy the MIDI message of the parameter shown");
    copyButton.onClick = [this]
    {
        // Exactly what the screen shows after a double ENTER (the CC or the
        // Program Change when there is one, else the SysEx); otherwise the
        // message of the parameter shown.
        const auto screen = panel.getScreen();
        auto hex = screen.page == Mu50Panel::Page::sysex ? screen.message : panel.getCurrentMessageHex();

        if (hex.isEmpty() || hex.startsWith ("("))
        {
            copyButton.setButtonText ("None");
        }
        else
        {
            juce::SystemClipboard::copyTextToClipboard (hex.trim());
            copyButton.setButtonText ("Copied");
        }

        juce::Component::SafePointer<FrontPanel> safe (this);
        juce::Timer::callAfterDelay (1200, [safe] { if (safe != nullptr) safe->copyButton.setButtonText ("Copy"); });
    };
    addAndMakeVisible (copyButton);

    volumeKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    volumeKnob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    volumeKnob.setRange (0.0, 1.0);
    volumeKnob.setValue (gain.load(), juce::dontSendNotification);
    volumeKnob.onValueChange = [this] { gain = (float) volumeKnob.getValue(); };
    volumeKnob.setTooltip ("POWER/VOL: output volume (Alt + click: default value)");
    volumeKnob.setDoubleClickReturnValue (true, 0.8, juce::ModifierKeys::altModifier);
    volumeKnob.setTooltip ("POWER/VOL: click = power on / off, turn = output volume (Alt + click: default volume)");
    volumeKnob.addMouseListener (this, false);
    addAndMakeVisible (volumeKnob);

    inputKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    inputKnob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    inputKnob.setRange (0.0, 1.0);
    inputKnob.setValue (inGain.load(), juce::dontSendNotification);
    inputKnob.onValueChange = [this] { inGain = (float) inputKnob.getValue(); };
    inputKnob.setDoubleClickReturnValue (true, 0.7, juce::ModifierKeys::altModifier);
    inputKnob.setTooltip ("INPUT: level of the audio input. In Logic, pick the source in the Side Chain menu "
                          "at the top of the plugin window (Alt + click: default value)");
    addAndMakeVisible (inputKnob);

    startTimerHz (30);
}

FrontPanel::~FrontPanel()
{
    setLookAndFeel (nullptr);
}

FrontPanel::RoundButton& FrontPanel::addButton (const juce::String& label, std::function<void()> action, bool repeats, bool grey)
{
    auto* b = buttons.add (new RoundButton (label, grey));
    b->onClick = [this, action = std::move (action)]
    {
        closeValueEntry();   // a typed value belongs to the screen it was opened on

        if (power.load())
            action();
    };

    if (repeats)
        b->setRepeatSpeed (400, 90, 25); // held down: repeats, faster and faster

    addAndMakeVisible (b);
    return *b;
}

void FrontPanel::timerCallback()
{
    panel.followPlayedNotes(); // EDIT > DrumSetup: the note played becomes the note edited
    for (int p = 0; p < Mu50Engine::numParts; ++p)
    {
        const int v = engine.meterVelocity[(size_t) p].exchange (0);
        meters[(size_t) p] = v > 0 ? juce::jmax (meters[(size_t) p], (float) v / 127.0f)
                                   : meters[(size_t) p] * 0.86f;
    }

    const bool plugged = inConnected.load();
    const bool on = power.load();

    if (on != shownPowered)
    {
        shownPowered = on;

        if (on)
            bootUntil = juce::Time::getMillisecondCounter() + 1600;

        repaint();
    }

    if (plugged != inputPlugged)
    {
        inputPlugged = plugged;
        repaint (30, 60, 90, 80);
    }

    const bool playLit = on && panel.getScreen().page == Mu50Panel::Page::play;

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
    plateBounds = { 250, 13, 543, 212 };

    if (plateTexture.getWidth() != plateBounds.getWidth() || plateTexture.getHeight() != plateBounds.getHeight())
        plateTexture = makeBrushed (plateBounds.getWidth(), plateBounds.getHeight(), plateBase, 0.11f, 2);

    // The glass; its content is laid out 412 px wide (3 px per dot) and scaled in.
    lcdBounds   = { 268, 54, 362, 133 };
    lcdScale    = (float) lcdBounds.getWidth() / 412.0f;
    dotBounds   = { 8, 9, dotsWide * 3, dotsHigh * 3 };
    iconRow     = { 8.0f, (float) dotBounds.getBottom() + 10.0f, (float) dotBounds.getWidth(), 32.0f };

    inputKnob.setBounds  (139, 67, 64, 64);
    volumeKnob.setBounds (140, 136, 64, 64);

    const int pearl = 30;
    playButton->setBounds   (706, 59,  pearl, pearl);
    editButton->setBounds   (748, 59,  pearl, pearl);
    utilButton->setBounds   (706, 116, pearl, pearl);
    effectButton->setBounds (748, 116, pearl, pearl);
    modeButton->setBounds   (706, 170, pearl, pearl);

    const int big = 34;
    muteButton->setBounds  (877, 47,  big, big);
    enterButton->setBounds (877, 109, big, big);
    exitButton->setBounds  (877, 167, big, big);

    partDown->setBounds   (941, 47,  big, big);
    partUp->setBounds     (998, 47,  big, big);
    selectDown->setBounds (941, 109, big, big);
    selectUp->setBounds   (998, 109, big, big);
    valueDown->setBounds  (941, 167, big, big);
    valueUp->setBounds    (998, 167, big, big);

    copyButton.setBounds (1047, 172, 70, 28);
}

//==============================================================================
juce::String FrontPanel::iconAt (juce::Point<float> pos) const
{
    pos = toLcd (pos);

    if (! iconRow.expanded (0.0f, 6.0f).contains (pos))
        return {};

    for (const auto& c : iconColumns)
        if (pos.x >= iconRow.getX() + c.x - 2.0f && pos.x < iconRow.getX() + c.x + c.w + 2.0f)
            return c.key;

    return {};
}

void FrontPanel::togglePower()
{
    power = ! power.load();
    timerCallback();
}

void FrontPanel::mouseMove (const juce::MouseEvent& e)
{
    if (e.eventComponent != this)
        return;

    const bool overIcon = iconAt (e.position).isNotEmpty();
    setMouseCursor (overIcon ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}

void FrontPanel::mouseDown (const juce::MouseEvent& e)
{
    dragIcon.clear();
    draggingBars = false;
    lcdClickPending = draggingValue = false;

    closeValueEntry();

    if (e.eventComponent != this || ! power.load())
        return;

    dragIcon = iconAt (e.position);

    // Alt (Option) + click: back to the default value, like in Logic.
    if (dragIcon.isNotEmpty() && e.mods.isAltDown())
    {
        panel.resetIcon (dragIcon);
        dragIcon.clear();
        repaint();
        return;
    }

    dragAnchorY = e.position.y;

    if (dragIcon.isNotEmpty())
    {
        panel.nudgeIcon (dragIcon, 0);
        repaint();
        return;
    }

    // EDIT, per-part parameter: the 16 bars on the left of the LCD are
    // faders, pulled up or down with the mouse.
    if (overDots (e.position) && barPartAt (e.position) >= 0 && panel.getScreen().hasPartBars)
    {
        draggingBars = panel.setPartBarValue (barPartAt (e.position), barFractionAt (e.position));
        repaint();
        if (draggingBars)
            return;
    }

    // A click on the text of the LCD: list of everything that can be chosen
    // there, or for a long range of values, a field to type the value in.
    // On a parameter's value, wait for the mouse up: dragging up / down
    // changes the value instead, like the icons.
    if (overDots (e.position))
    {
        if (! e.mods.isPopupMenu() && panel.draggableValueSpan() > 0)
        {
            lcdClickPending = true;
            valueAnchorY = e.position.y;
            return;
        }

        openLcdClick (e);
    }
}

void FrontPanel::openLcdClick (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu() && panel.getClickKind() == Mu50Panel::ClickKind::values
        && (int) panel.getValueChoices().items.size() > typedEntryThreshold
        && valuesAreTypable (panel.getValueChoices()))
        showValueEntry();
    else
        showLcdMenu (e.getScreenPosition());
}

namespace
{
    // Pixels for one step when dragging the LCD value: short lists (on / off,
    // effect types, +/-24) move slowly enough to stop on each value.
    float pixelsPerValueStep (int span, bool fine)
    {
        const float base = span <= 4 ? 18.0f : span <= 16 ? 10.0f : span <= 60 ? 5.0f : 2.0f;
        return fine ? base * 3.0f : base;
    }
}

namespace
{
    // The field where a value is typed. It opens in a small window of its own
    // over the LCD: the plugin's window leaves the keyboard to Logic (so that
    // Return, Space... still drive Logic's transport), a separate window can
    // take it while the value is typed.
    class ValueEntryBox : public juce::Component
    {
    public:
        ValueEntryBox (const juce::String& current, const juce::String& title,
                       const juce::String& hintText = {}, int width = 300)
        {
            const auto font = juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 22.0f, juce::Font::bold));
            editor.setFont (font);
            editor.setJustification (juce::Justification::centredLeft);
            editor.setIndents (8, 4);
            editor.setColour (juce::TextEditor::backgroundColourId, lcdGlow);
            editor.setColour (juce::TextEditor::textColourId, ink);
            editor.setColour (juce::TextEditor::highlightColourId, ink.withAlpha (0.85f));
            editor.setColour (juce::TextEditor::highlightedTextColourId, lcdGlow);
            editor.setColour (juce::TextEditor::outlineColourId, ink);
            editor.setColour (juce::TextEditor::focusedOutlineColourId, ink);
            editor.setColour (juce::CaretComponent::caretColourId, ink);
            editor.setTextToShowWhenEmpty (title, ink.withAlpha (0.4f));
            editor.setText (current, false);

            editor.onReturnKey = [this]
            {
                const auto text = editor.getText();
                auto commit = onCommit;
                close();

                if (commit)
                    commit (text);
            };
            editor.onEscapeKey = [this] { close(); };

            hint.setText (hintText.isNotEmpty() ? hintText : title + ": type the value, Return = OK, Esc = cancel",
                          juce::dontSendNotification);
            hint.setFont (juce::Font (juce::FontOptions (11.0f)));
            hint.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.75f));

            addAndMakeVisible (editor);
            addAndMakeVisible (hint);
            setSize (width, 62);
        }

        std::function<void (const juce::String&)> onCommit;

        void resized() override
        {
            auto r = getLocalBounds();
            hint.setBounds (r.removeFromBottom (18));
            editor.setBounds (r);
        }

        void parentHierarchyChanged() override
        {
            // Once the little window is on screen, give it the keyboard.
            juce::Component::SafePointer<ValueEntryBox> safe (this);
            juce::MessageManager::callAsync ([safe]
            {
                if (safe == nullptr)
                    return;

                safe->editor.setWantsKeyboardFocus (true);
                if (auto* top = safe->getTopLevelComponent())
                    top->toFront (true);
                safe->editor.grabKeyboardFocus();
                safe->editor.selectAll();
            });
        }

    private:
        void close()
        {
            if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
                box->dismiss();
        }

        juce::TextEditor editor;
        juce::Label hint;
    };
}

juce::Component::SafePointer<juce::CallOutBox> FrontPanel::launchTextEntry (juce::Component& over, juce::Rectangle<int> area,
                                                                             const juce::String& current, const juce::String& title,
                                                                             const juce::String& hint, int width,
                                                                             std::function<void (const juce::String&)> commit)
{
    auto content = std::make_unique<ValueEntryBox> (current, title, hint, width);
    content->onCommit = std::move (commit);
    return &juce::CallOutBox::launchAsynchronously (std::move (content), over.localAreaToGlobal (area), nullptr);
}

// Values that are typed rather than picked: numbers (0..127, +12, 001 GrandPno),
// note names (C3, F#-1) and pans (L63, C, R12). Named lists, such as the
// effect types, open as a list to choose from.
bool FrontPanel::valuesAreTypable (const Mu50Panel::ChoiceList& choices)
{
    int typable = 0;

    for (const auto& c : choices.items)
    {
        const auto t = c.label.trim();
        const juce::juce_wchar a = t[0], b = t.length() > 1 ? t[1] : 0;
        const bool digit = juce::CharacterFunctions::isDigit (a) || ((a == '+' || a == '-') && juce::CharacterFunctions::isDigit (b));
        const bool note = a >= 'A' && a <= 'G' && (juce::CharacterFunctions::isDigit (b) || b == '#' || b == '-');
        const bool pan = t == "C" || ((a == 'L' || a == 'R') && juce::CharacterFunctions::isDigit (b));

        if (digit || note || pan)
            ++typable;
    }

    return typable * 2 >= (int) choices.items.size();
}

void FrontPanel::showValueEntry()
{
    closeValueEntry();
    entryList = panel.getValueChoices (100000);

    if (entryList.items.empty())
        return;

    juce::String currentLabel;
    for (const auto& c : entryList.items)
        if (c.value == entryList.current)
            currentLabel = c.label.upToFirstOccurrenceOf ("  ", false, false).trim();

    auto content = std::make_unique<ValueEntryBox> (currentLabel, entryList.title);
    juce::Component::SafePointer<FrontPanel> safe (this);
    content->onCommit = [safe] (const juce::String& text)
    {
        if (safe != nullptr)
            safe->commitValueEntry (text);
    };

    // Over the value, on the right of the LCD, in screen coordinates (the
    // editor may be scaled).
    const auto area = fromLcd (dotBounds.toFloat().withTrimmedTop ((float) dotBounds.getHeight() / 2.0f).reduced (2.0f)).toNearestInt();
    const auto target = localAreaToGlobal (area.withTrimmedLeft (juce::jmax (0, area.getWidth() - 220)));
    entryBox = &juce::CallOutBox::launchAsynchronously (std::move (content), target, nullptr);
}

void FrontPanel::commitValueEntry (const juce::String& text)
{
    // The screen changed since the field opened (MIDI, another control...):
    // the typed value no longer applies to it.
    const auto now = panel.getValueChoices (100000);
    if (panel.getClickKind() != Mu50Panel::ClickKind::values || now.title != entryList.title
        || now.items.size() != entryList.items.size())
        return;

    const auto typed = text.trim();
    auto norm = [] (const juce::String& t) { return t.removeCharacters (" ").toUpperCase(); };
    const auto key = norm (typed);
    int found = -1;

    // 1. The label as shown (C3, L63, +12, 100...), or its first word
    for (const auto& c : entryList.items)
        if (norm (c.label) == key || norm (c.label.upToFirstOccurrenceOf ("  ", false, false)) == key)
        {
            found = c.value;
            break;
        }

    // 2. A number: the entry whose label starts with that number (12 -> +12),
    //    otherwise the closest one.
    if (found < 0 && typed.containsOnly ("+-0123456789") && typed.containsAnyOf ("0123456789"))
    {
        const int n = typed.trimCharactersAtStart ("+").getIntValue();
        int bestDistance = std::numeric_limits<int>::max();

        for (const auto& c : entryList.items)
        {
            const auto label = c.label.trim();
            if (! label.substring (0, 1).containsAnyOf ("+-0123456789"))
                continue;

            const int distance = std::abs (label.trimCharactersAtStart ("+").getIntValue() - n);
            if (distance < bestDistance)
            {
                bestDistance = distance;
                found = c.value;
            }
        }
    }

    if (found >= 0)
    {
        panel.chooseValue (found);
        repaint();
    }
}

void FrontPanel::closeValueEntry()
{
    if (entryBox != nullptr)
        entryBox->dismiss();

    entryBox = nullptr;
}

int FrontPanel::barPartAt (juce::Point<float> pos) const
{
    // Bars: 3 dots wide every 4 dots, from dot column 1 (16 parts = 64 dots).
    const float dx = (toLcd (pos).x - (float) dotBounds.getX()) / 3.0f;
    if (dx < 0.0f || dx >= 65.0f)
        return -1;

    return juce::jlimit (0, 15, (int) ((dx - 1.0f) / 4.0f));
}

float FrontPanel::barFractionAt (juce::Point<float> pos) const
{
    // Bars stand on dot row 25 and are up to 24 dots high.
    const float dy = (toLcd (pos).y - (float) dotBounds.getY()) / 3.0f;
    return juce::jlimit (0.0f, 1.0f, (24.5f - dy) / 24.0f);
}

void FrontPanel::mouseDrag (const juce::MouseEvent& e)
{
    if ((lcdClickPending || draggingValue) && e.eventComponent == this)
    {
        const int span = panel.draggableValueSpan();

        if (! power.load() || span <= 0)
        {
            lcdClickPending = draggingValue = false;   // the page changed under the mouse
            return;
        }

        if (lcdClickPending)
        {
            if (std::abs (e.getDistanceFromDragStartY()) < 4)
                return;

            lcdClickPending = false;
            draggingValue = true;
            valueAnchorY = e.position.y;
        }

        // Up = more (Shift = finer)
        const float pixels = pixelsPerValueStep (span, e.mods.isShiftDown());
        const int steps = (int) ((valueAnchorY - e.position.y) / pixels);

        if (steps != 0)
        {
            valueAnchorY -= (float) steps * pixels;   // keep the remainder for slow moves
            panel.pressValue (steps);
            repaint();
        }
        return;
    }

    if (draggingBars && e.eventComponent == this)
    {
        // Sweep across the bars like a row of faders.
        const auto firstBar = fromLcd (dotBounds.toFloat().withWidth (64.0f * 3.0f - 1.0f));
        const float dx = juce::jlimit (firstBar.getX(), firstBar.getRight(), e.position.x);
        const int partIndex = barPartAt ({ dx, e.position.y });
        if (partIndex >= 0 && panel.setPartBarValue (partIndex, barFractionAt (e.position)))
            repaint();
        return;
    }

    if (dragIcon.isEmpty() || e.eventComponent != this)
        return;

    // Up = more. One step per pixel, and faster when the mouse moves fast:
    // the whole 0-127 range fits in a short gesture. Shift = fine (4 pixels per step).
    const float moved = dragAnchorY - e.position.y;
    const bool fine = e.mods.isShiftDown();
    const float pixelsPerStep = fine ? 4.0f : 1.0f;
    int steps = (int) (moved / pixelsPerStep);

    if (steps == 0)
        return;

    dragAnchorY -= (float) steps * pixelsPerStep; // keep the remainder for slow moves

    if (! fine && std::abs (steps) > 2)
        steps *= 2; // quick flick: double speed

    panel.nudgeIcon (dragIcon, steps);
    repaint();
}

void FrontPanel::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.eventComponent != this || ! power.load())
        return;

    const auto icon = iconAt (e.position);

    if (icon.isNotEmpty())
    {
        panel.resetIcon (icon);
        repaint();
    }
}

void FrontPanel::mouseUp (const juce::MouseEvent& e)
{
    dragIcon.clear();
    draggingBars = false;

    // A click (no drag) on the LCD value: the list or the field, as before.
    const bool clicked = lcdClickPending && e.eventComponent == this && power.load();
    lcdClickPending = draggingValue = false;

    if (clicked && overDots (e.position))
        openLcdClick (e);

    // POWER/VOL: a click (without turning it) switches the unit on or off.
    if (e.eventComponent == &volumeKnob && ! e.mouseWasDraggedSinceMouseDown() && ! e.mods.isAltDown())
        togglePower();
}

void FrontPanel::showLcdMenu (juce::Point<int> screenPosition)
{
    const auto kind = panel.getClickKind();

    if (kind == Mu50Panel::ClickKind::none)
        return;

    juce::PopupMenu menu;
    auto options = juce::PopupMenu::Options().withTargetComponent (this)
                                             .withTargetScreenArea (juce::Rectangle<int> (screenPosition, screenPosition).expanded (1))
                                             .withStandardItemHeight (18);
    juce::Component::SafePointer<FrontPanel> safe (this);

    if (kind == Mu50Panel::ClickKind::voices)
    {
        // Voices of the current bank in a grid, the other banks in submenus.
        const auto groups = panel.getVoiceGroups();
        const int currentBank = panel.getCurrentVoiceBank();
        const int currentProgram = panel.getCurrentProgram();
        auto idFor = [] (int bank, int program) { return bank * 256 + program + 1; };

        const Mu50Panel::VoiceGroup* current = nullptr;

        for (const auto& g : groups)
            if (g.bank == currentBank)
                current = &g;

        if (current == nullptr && ! groups.empty())
            current = &groups.front();

        juce::PopupMenu others;

        for (const auto& g : groups)
        {
            if (&g == current)
                continue;

            juce::PopupMenu sub;

            for (const auto& c : g.programs)
                sub.addItem (idFor (g.bank, c.value), c.label);

            others.addSubMenu (g.title + "  (" + juce::String ((int) g.programs.size()) + ")", sub);
        }

        if (current != nullptr)
        {
            menu.addSectionHeader (current->title);

            for (const auto& c : current->programs)
                menu.addItem (idFor (current->bank, c.value), c.label, true,
                              current->bank == currentBank && c.value == currentProgram);
        }

        if (others.getNumItems() > 0)
        {
            menu.addColumnBreak();
            menu.addSectionHeader ("Other banks");
            menu.addSubMenu ("Choose a bank", others);
        }

        const int count = current != nullptr ? (int) current->programs.size() : 0;
        options = options.withMinimumNumColumns (count > 64 ? 5 : count > 24 ? 3 : 2);

        menu.showMenuAsync (options, [safe] (int id)
        {
            if (safe == nullptr || id <= 0)
                return;

            safe->panel.chooseVoice ((id - 1) / 256, (id - 1) % 256);
            safe->repaint();
        });
        return;
    }

    const auto list = panel.getValueChoices();

    if (list.items.empty())
        return;

    menu.addSectionHeader (list.title);

    for (size_t i = 0; i < list.items.size(); ++i)
        menu.addItem ((int) i + 1, list.items[i].label, true, list.items[i].value == list.current);

    const int n = (int) list.items.size();
    options = options.withMinimumNumColumns (n > 64 ? 8 : n > 24 ? 4 : 1);

    menu.showMenuAsync (options, [safe, list] (int id)
    {
        if (safe == nullptr || id <= 0 || id > (int) list.items.size())
            return;

        safe->panel.chooseValue (list.items[(size_t) id - 1].value);
        safe->repaint();
    });
}

void FrontPanel::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.eventComponent != this || ! power.load())
        return;

    const auto icon = iconAt (e.position);

    if (icon.isEmpty())
    {
        // The wheel over the LCD value changes it too.
        const int span = panel.draggableValueSpan();

        if (span > 0 && overDots (e.position))
        {
            wheelAccumulator += (w.isReversed ? -w.deltaY : w.deltaY) * (span <= 16 ? 8.0f : span <= 60 ? 20.0f : 60.0f);
            const int steps = (int) wheelAccumulator;

            if (steps != 0)
            {
                wheelAccumulator -= (float) steps;
                panel.pressValue (steps);
                repaint();
            }
        }
        return;
    }

    wheelAccumulator += (w.isReversed ? -w.deltaY : w.deltaY) * 60.0f;
    const int steps = (int) wheelAccumulator;

    if (steps != 0)
    {
        wheelAccumulator -= (float) steps;
        panel.nudgeIcon (icon, steps);
        repaint();
    }
}

void FrontPanel::paint (juce::Graphics& g)
{
    paintBody (g);
    paintPlate (g);
    paintLcd (g);
}

void FrontPanel::paintBody (juce::Graphics& g)
{
    Skin::paintPanel (g, getLocalBounds(), 1);

    // The two control groups, each in a recessed frame
    Skin::paintInset (g, { 30.0f, 46.0f, 198.0f, 168.0f });
    Skin::paintInset (g, { 812.0f, 20.0f, 290.0f, 201.0f }, 7.0f, true);   // open on the right, under the screws

    auto print = [&g] (const juce::String& t, juce::Rectangle<float> r, juce::Justification j,
                       juce::Colour colour = Skin::print)
    {
        Skin::paintPrint (g, t, r, j, colour);
    };

    // Brand: the Venus Audio logo (Resources/logo), the edition under it
    {
        static const auto logo = juce::ImageCache::getFromMemory (BinaryData::VenusAudiologo_png, BinaryData::VenusAudiologo_pngSize);
        g.setOpacity (1.0f);   // drawImage uses the current colour's alpha
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (logo, { 36.0f, 3.0f, 144.0f, 32.0f }, juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yMid);
    }
    g.setFont (Skin::font (9.6f, Skin::Weight::bold));
    print ("TECHNOLOGY COLLEGE EDITION", { 50.0f, 34.0f, 180.0f, 10.0f }, juce::Justification::centredLeft, Skin::printDim);

    // The version, at the right of the brand: to see it at a glance
    g.setFont (Skin::font (14.5f, Skin::Weight::extraBold));
    print ("v" JucePlugin_VersionString, { 176.0f, 12.0f, 52.0f, 16.0f }, juce::Justification::centredRight);

    // The MIDI port of this instance, under the left group
    g.setFont (Skin::font (13.5f, Skin::Weight::bold));
    if (warning.isNotEmpty())
        print (warning, { 46.0f, 216.0f, 186.0f, 14.0f }, juce::Justification::centredLeft, juce::Colour (0xffffb340));
    else if (portLabel.isNotEmpty())
        print (portLabel, { 46.0f, 216.0f, 186.0f, 14.0f }, juce::Justification::centredLeft, Skin::printDim);

    // Jacks (drawn only: the INPUT section is not emulated), a dotted line to the INPUT knob
    const juce::Point<float> inJack { 73.0f, 97.0f }, phonesJack { 73.0f, 167.0f };

    for (float x = 98.0f; x < 146.0f; x += 4.5f)
    {
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.fillRect (x, inJack.y + 0.5f, 2.2f, 1.6f);
        g.setColour (Skin::print.withAlpha (0.75f));
        g.fillRect (x, inJack.y - 0.5f, 2.2f, 1.4f);
    }

    Skin::paintJack (g, inJack, 19.5f);

    // A jack plug in the INPUT socket while audio arrives through it
    if (inputPlugged)
    {
        const float cx = inJack.x, cy = inJack.y;
        juce::Path cable;
        cable.startNewSubPath (cx, cy);
        cable.cubicTo (cx - 14.0f, cy + 8.0f, cx - 36.0f, cy + 26.0f, 8.0f, cy + 36.0f);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.strokePath (cable, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                      juce::AffineTransform::translation (1.5f, 2.5f));
        g.setColour (juce::Colour (0xff1a1a1c));
        g.strokePath (cable, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // plug seen from the front: black rubber boot around a chrome barrel
        const float r = 15.0f;
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (cx - r + 1.5f, cy - r + 3.0f, 2 * r, 2 * r);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3a3e), cx - r * 0.4f, cy - r,
                                                 juce::Colour (0xff050506), cx + r * 0.4f, cy + r, false));
        g.fillEllipse (cx - r, cy - r, 2 * r, 2 * r);
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.drawEllipse (cx - r + 1.0f, cy - r + 1.0f, 2 * r - 2.0f, 2 * r - 2.0f, 1.0f);

        const float b = 7.5f;
        fillTurnedMetal (g, { cx, cy }, b, -0.7f, juce::Colour (0xff4a4a50), juce::Colour (0xfff0f0f2));
        g.setColour (juce::Colour (0xffb08a40));
        g.fillEllipse (cx - 2.2f, cy - 2.2f, 4.4f, 4.4f); // gold-plated end of the plug
    }

    Skin::paintJack (g, phonesJack, 19.5f);

    // a short engraved line over PHONES
    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.drawLine (47.0f, 125.0f, 99.0f, 125.0f, 1.0f);
    g.setColour (Skin::print.withAlpha (0.45f));
    g.drawLine (47.0f, 124.0f, 99.0f, 124.0f, 1.0f);

    g.setFont (Skin::font (15.0f, Skin::Weight::extraBold));
    print ("INPUT",  { 131.0f, 52.0f, 80.0f, 16.0f }, juce::Justification::centred);
    print ("PHONES", { 33.0f, 129.0f, 80.0f, 16.0f }, juce::Justification::centred);
    g.setFont (Skin::font (14.0f, Skin::Weight::extraBold));
    print ("POWER/VOL",   { 127.0f, 124.0f, 90.0f, 15.0f }, juce::Justification::centred);
    print ("PUSH ON/OFF", { 127.0f, 194.0f, 90.0f, 15.0f }, juce::Justification::centred);

    // Right group
    g.setFont (Skin::font (15.0f, Skin::Weight::extraBold));
    print ("MUTE/", { 800.0f, 49.0f, 68.0f, 16.0f }, juce::Justification::centredRight);
    print ("SOLO",  { 800.0f, 63.0f, 68.0f, 16.0f }, juce::Justification::centredRight);
    print ("ENTER", { 800.0f, 118.0f, 68.0f, 16.0f }, juce::Justification::centredRight);
    print ("EXIT",  { 800.0f, 176.0f, 68.0f, 16.0f }, juce::Justification::centredRight);

    // "(-) PART (+)": the signs drawn, the fonts have none
    auto pairLabel = [&g, &print] (const juce::String& text, float y)
    {
        const auto f = Skin::font (15.0f, Skin::Weight::extraBold);
        g.setFont (f);
        juce::GlyphArrangement ga;
        ga.addLineOfText (f, text, 0.0f, 0.0f);
        const float w = ga.getBoundingBox (0, -1, true).getWidth();
        const float cx = 986.0f;
        print (text, { cx - w * 0.5f - 2.0f, y, w + 4.0f, 16.0f }, juce::Justification::centred);
        Skin::paintCircledSign (g, { cx - w * 0.5f - 12.0f, y + 8.0f }, 5.5f, false, Skin::print);
        Skin::paintCircledSign (g, { cx + w * 0.5f + 12.0f, y + 8.0f }, 5.5f, true, Skin::print);
    };

    pairLabel ("PART", 27.0f);
    pairLabel ("SELECT", 92.0f);
    pairLabel ("VALUE", 148.0f);

    // "ALL" under PART: both PART buttons together
    g.setFont (Skin::font (14.0f, Skin::Weight::extraBold));
    print ("ALL", { 971.0f, 78.0f, 30.0f, 15.0f }, juce::Justification::centred);
    for (auto x : { 952.0f, 1007.0f })
    {
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.drawLine (x, 86.5f, x + 12.0f, 86.5f, 1.4f);
        g.setColour (Skin::print);
        g.drawLine (x, 85.5f, x + 12.0f, 85.5f, 1.4f);
    }

    // Help, printed like "TECHNOLOGY COLLEGE EDITION"
    g.setFont (Skin::font (11.8f, Skin::Weight::bold));
    print ("SHIFT + CLICK", { 1048.0f, 50.0f, 80.0f, 12.0f }, juce::Justification::centredLeft, Skin::printDim);
    print ("PART = ALL",           { 1048.0f, 63.0f, 80.0f, 12.0f }, juce::Justification::centredLeft, Skin::printDim);
    print (juce::String::fromUTF8 ("2 \xc3\x97 ENTER"), { 1048.0f, 116.0f, 80.0f, 12.0f }, juce::Justification::centredLeft, Skin::printDim);
    print ("= SYSEX",         { 1048.0f, 129.0f, 80.0f, 12.0f }, juce::Justification::centredLeft, Skin::printDim);
}

void FrontPanel::paintPlate (juce::Graphics& g)
{
    auto plate = plateBounds.toFloat();
    softShadow (g, plate, 4.0f, 5.0f, 0.9f, 2.0f);

    {
        juce::Graphics::ScopedSaveState state (g);
        juce::Path shape;
        shape.addRoundedRectangle (plate, 4.0f);
        g.reduceClipRegion (shape);

        g.setOpacity (1.0f); // drawImage uses the current colour's opacity

        if (plateTexture.isValid())
            g.drawImageAt (plateTexture, plateBounds.getX(), plateBounds.getY());

        // light from above: a bright band along the top, warmer and darker below
        juce::ColourGradient sheen (juce::Colour (0xfff4f2ee).withAlpha (0.62f), 0, plate.getY(),
                                    juce::Colour (0xff4a3018).withAlpha (0.14f), 0, plate.getBottom(), false);
        sheen.addColour (0.06, juce::Colour (0xfff0eeea).withAlpha (0.40f));
        sheen.addColour (0.22, juce::Colour (0xfff0eeea).withAlpha (0.14f));
        sheen.addColour (0.40, juce::Colours::white.withAlpha (0.0f));
        sheen.addColour (0.75, juce::Colours::white.withAlpha (0.0f));
        g.setGradientFill (sheen);
        g.fillRect (plate);

        // the lower right corner in the shade
        g.setGradientFill (juce::ColourGradient (juce::Colour (0x46402810), plate.getRight(), plate.getBottom(),
                                                 juce::Colour (0x00402810), plate.getRight() - 230.0f, plate.getBottom(), true));
        g.fillRect (plate);

        // a broad diagonal light
        juce::Path band;
        band.startNewSubPath (plate.getX() + plate.getWidth() * 0.16f, plate.getY());
        band.lineTo (plate.getX() + plate.getWidth() * 0.40f, plate.getY());
        band.lineTo (plate.getX() + plate.getWidth() * 0.28f, plate.getBottom());
        band.lineTo (plate.getX() + plate.getWidth() * 0.04f, plate.getBottom());
        band.closeSubPath();
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.fillPath (band);

        // darker ends
        g.setGradientFill (juce::ColourGradient (juce::Colours::transparentBlack, plate.getCentreX(), plate.getCentreY(),
                                                 juce::Colour (0xff3a2810).withAlpha (0.10f), plate.getX(), plate.getCentreY(), true));
        g.fillRect (plate);
    }

    // bevel: dark outline, polished light edge, shade at the bottom
    g.setColour (juce::Colour (0xff1c1208));
    g.drawRoundedRectangle (plate.expanded (0.5f), 4.5f, 1.3f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffff8ec), 0, plate.getY(), juce::Colour (0xff86664a), 0, plate.getBottom(), false));
    g.drawRoundedRectangle (plate.reduced (1.0f), 3.5f, 1.4f);

    // "TONE GENERATOR  MU50" header, MU50 in slanted heavy letters
    g.setColour (plateText);
    g.setFont (Skin::font (18.0f, Skin::Weight::extraBold));
    g.drawText ("TONE GENERATOR", lcdBounds.getX() + 4, 21, 160, 19, juce::Justification::centredLeft);

    {
        juce::GlyphArrangement ga;
        ga.addLineOfText (Skin::font (35.5f, Skin::Weight::extraBold), "MU50", 0.0f, 0.0f);
        juce::Path title;
        ga.createPath (title);
        title.applyTransform (juce::AffineTransform::scale (0.93f, 1.0f).sheared (-0.22f, 0.0f)
                                                    .translated ((float) lcdBounds.getX() + 137.0f, 39.5f));
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.fillPath (title, juce::AffineTransform::translation (0.0f, 1.0f));
        g.setColour (juce::Colour (0xff0c0b0a));
        g.fillPath (title);
    }

    // Labels under the LCD icons
    g.setColour (plateText);
    g.setFont (Skin::font (12.4f, Skin::Weight::extraBold).withHorizontalScale (0.88f));
    for (const auto& c : iconColumns)
    {
        const auto column = fromLcd ({ iconRow.getX() + c.x, iconRow.getY(), c.w, iconRow.getHeight() });
        g.drawText (c.label, juce::Rectangle<float> (column.getX() - 10.0f, (float) lcdBounds.getBottom() + 11.5f, column.getWidth() + 20.0f, 14.0f),
                    juce::Justification::centred);
    }

    // Mode list with the current mode marked
    const auto screen = panel.getScreen();
    const float mx = (float) lcdBounds.getRight() + 15.0f;

    // "GM", "XG" and "GS" printed on the plate: marks, not keys (our own
    // lettering, not the official logos). GS: the TG300B mode.
    auto badge = [&g] (juce::Rectangle<float> r, const juce::String& big, const juce::String& small)
    {
        g.setColour (plateText);
        g.setFont (Skin::font (19.5f, Skin::Weight::extraBold));
        g.drawText (big, r.withTrimmedBottom (9.0f).translated (0.0f, 1.0f), juce::Justification::centred);
        g.setFont (Skin::font (7.6f, Skin::Weight::extraBold));
        g.drawText (small, r.withTrimmedTop (r.getHeight() - 11.0f).withTrimmedBottom (1.0f), juce::Justification::centred);
    };

    badge ({ mx, 46.0f, 50.0f, 31.0f }, "GM", "GENERAL MIDI");
    badge ({ mx, 79.0f, 50.0f, 31.0f }, "XG", "TONE GEN.");
    badge ({ mx, 112.0f, 50.0f, 31.0f }, "GS", "TG300B");

    g.setFont (Skin::font (12.4f, Skin::Weight::extraBold));
    const char* modes[] = { "XG", "TG300B", "C/M", "DOC", "PERFORM" };
    float y = 149.0f;

    for (auto* m : modes)
    {
        if (screen.mode == m)
            Skin::paintTriangle (g, { mx + 3.5f, y + 6.0f }, 6.5f, Skin::Direction::left, plateText, false);

        g.setColour (plateText);
        g.drawText (m, juce::Rectangle<float> (mx + 10.0f, y, 60.0f, 12.0f), juce::Justification::centredLeft);
        y += 12.0f;
    }

    // Labels above the plate buttons
    g.setFont (Skin::font (13.0f, Skin::Weight::extraBold));
    auto labelAbove = [&g] (juce::Component* b, const juce::String& text)
    {
        g.drawText (text, b->getX() - 14, b->getY() - 15, b->getWidth() + 28, 13, juce::Justification::centred);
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
    // One pixel per LCD dot: opaque black = dot on, opaque white = dot forced off
    // (inverse text), transparent = dot off.
    dots.clear (dots.getBounds());

    const auto black = juce::Colours::black;
    const auto white = juce::Colours::white;

    auto dot = [this] (int x, int y, juce::Colour c)
    {
        if (x >= 0 && y >= 0 && x < dotsWide && y < dotsHigh)
            dots.setPixelAt (x, y, c);
    };

    auto box = [&dot] (int x, int y, int w, int h, juce::Colour c)
    {
        for (int yy = y; yy < y + h; ++yy)
            for (int xx = x; xx < x + w; ++xx)
                dot (xx, yy, c);
    };

    // Characters drawn dot by dot from the 5 x 7 character set.
    auto text = [&dot] (const juce::String& t, int x, int y, int maxChars, juce::Colour c)
    {
        int n = 0;

        for (auto ch : t)
        {
            if (n++ >= maxChars)
                break;

            const char code = ch == 0x25B6 ? (char) 0x7F : (ch >= 0x20 && ch < 0x7F ? (char) ch : '?');
            const auto* columns = LcdFont::glyph (code);

            for (int cx = 0; cx < LcdFont::width; ++cx)
                for (int cy = 0; cy < LcdFont::height; ++cy)
                    if ((columns[cx] >> cy) & 1)
                        dot (x + cx, y + cy, c);

            x += LcdFont::advance;
        }
    };


    using P = Mu50Panel::Page;

    auto partBars = [&] (auto valueOf, bool fromBase)
    {
        for (int p = 0; p < Mu50Engine::numParts; ++p)
        {
            const int x = 1 + p * 4;
            const int h = juce::jlimit (0, 24, juce::roundToInt (valueOf (p) * 24.0f) + (fromBase ? 1 : 0));

            if (h > 0)
                box (x, 25 - h, 3, h, black);

            if (p == s.part && ! s.allPart)
                box (x, 27, 3, 2, black);
            else
                dot (x + 1, 28, black);
        }
    };

    // Right-hand block: two lines of 10 characters.
    constexpr int rx = 70, line1y = 4, line2y = 17, rchars = 10;

    if (s.page == P::menu || s.page == P::params || s.page == P::confirm || s.page == P::mode)
    {
        if (s.hasPartBars)
        {
            partBars ([&s] (int p) { return s.partBars[(size_t) p]; }, true);
        }
        else
        {
            text (s.leftTitle, 1, line1y, 10, black);
            text (s.leftSub, 1, line2y, 10, black);
        }

        text (s.line1, rx, line1y, rchars, black);
        text (s.line2, rx, line2y, rchars, black);
        return;
    }

    if (s.page != P::play)
    {
        // Message pages use the whole width: a title, then the message
        // on up to two lines of 21 characters, broken between bytes.
        text (s.messageTitle, 1, 1, 21, black);

        juce::StringArray lines;
        juce::String current;

        for (auto word : juce::StringArray::fromTokens (s.message, " ", ""))
        {
            const auto candidate = current.isEmpty() ? word : current + " " + word;

            if (candidate.length() > 21 && current.isNotEmpty())
            {
                lines.add (current);
                current = word;
            }
            else
            {
                current = candidate;
            }
        }

        lines.add (current);

        for (int i = 0; i < juce::jmin (2, lines.size()); ++i)
            text (lines[i], 1, 12 + i * 9, 21, black);

        if (s.messageNote.isNotEmpty())   // right-aligned on the first message line
            text (s.messageNote, 1 + (21 - s.messageNote.length()) * LcdFont::advance, 12, 21, black);

        return;
    }

    // XG Display Letter / Bitmap sent by a song: a 16 x 16 picture on the
    // left and/or two lines of 16 characters.
    if (s.showLetters || s.showBitmap)
    {
        int textX = 1;

        if (s.showBitmap)
        {
            for (int block = 0; block < 3; ++block)
                for (int row = 0; row < 16; ++row)
                    for (int bit = 0; bit < 7; ++bit)
                    {
                        const int x = block * 7 + bit;

                        if (x < 16 && ((s.bitmap[(size_t) (block * 16 + row)] >> (6 - bit)) & 1))
                            dot (1 + x, 7 + row, black);
                    }

            textX = 22;
        }

        if (s.showLetters)
        {
            text (s.letters.substring (0, 16), textX, line1y, 16, black);
            text (s.letters.substring (16, 32), textX, line2y, 16, black);
        }

        return;
    }

    // Play page: 16 level meters on the left
    partBars ([this] (int p) { return meters[(size_t) p]; }, false);

    const juce::String arrow = juce::String::charToString ((juce::juce_wchar) 0x25B6);
    juce::String line1, line2;

    if (s.playLine1.isNotEmpty())
    {
        line1 = s.playLine1;
        line2 = s.playLine2;
    }
    else if (s.cursorOnBank || s.cursorOnProgram)
    {
        line1 = arrow + (s.cursorOnBank ? "BANK" + s.bank : "PGM#" + s.program);
        line2 = s.voiceName;
    }
    else
    {
        line1 = arrow + s.paramName;
        line2 = "=" + s.paramValue;
    }

    text (line1, rx, line1y, rchars, black);
    text (line2, rx, line2y, rchars, black);

    if (s.muteState.isNotEmpty())
    {
        // Inverse tag, bottom right
        box (rx + 34, line2y - 2, 28, 11, black);
        text (s.muteState, rx + 36, line2y, 4, white);
    }
}

void FrontPanel::paintLcd (juce::Graphics& g)
{
    auto bezel = lcdBounds.toFloat();

    // Black frame sunk in the plate
    Skin::paintLcdBezel (g, bezel, 3.0f, true);

    if (! shownPowered)
    {
        // Switched off: unlit, grey-green glass, nothing displayed
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a4030), bezel.getCentreX(), bezel.getCentreY(),
                                                 juce::Colour (0xff23281c), bezel.getX(), bezel.getY(), true));
        g.fillRect (bezel);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.08f), bezel.getX(), bezel.getY(),
                                                 juce::Colours::white.withAlpha (0.0f), bezel.getCentreX(), bezel.getBottom(), false));
        g.fillRect (bezel);
        return;
    }

    // Backlight: brighter in the middle, the corners darker
    Skin::paintBacklight (g, bezel, false);

    auto screen = panel.getScreen();

    if (juce::Time::getMillisecondCounter() < bootUntil)
    {
        // Power-on message
        screen.page = Mu50Panel::Page::info;
        screen.messageTitle = "  VENUS AUDIO";
        screen.message = "  MU50   XG / GM";
    }

    renderDots (screen);

    {
        // What the LCD shows is laid out in its own coordinates, scaled into the glass
        juce::Graphics::ScopedSaveState lcdState (g);
        g.addTransform (juce::AffineTransform::scale (lcdScale).translated (bezel.getX(), bezel.getY()));

        // Dot matrix: every dot drawn, "off" dots faintly visible. "On" dots
        // cast a faint shadow on the backlight behind them, like a real LCD.
        const juce::Image::BitmapData data (dots, juce::Image::BitmapData::readOnly);
        const float pitch = 3.0f, size = 2.5f;
        const float ox = (float) dotBounds.getX(), oy = (float) dotBounds.getY();

        auto isOn = [&data] (int x, int y)
        {
            const auto px = data.getPixelColour (x, y);
            return px.getAlpha() > 110 && px.getBrightness() < 0.5f;
        };

        g.setColour (ink.withAlpha (0.13f));

        for (int y = 0; y < dotsHigh; ++y)
            for (int x = 0; x < dotsWide; ++x)
                if (isOn (x, y))
                    g.fillRect (ox + (float) x * pitch + 0.9f, oy + (float) y * pitch + 0.9f, size, size);

        for (int y = 0; y < dotsHigh; ++y)
        {
            for (int x = 0; x < dotsWide; ++x)
            {
                const auto px = data.getPixelColour (x, y);
                const bool drawn = px.getAlpha() > 110;
                const bool on = drawn && px.getBrightness() < 0.5f;

                if (drawn && ! on)
                    continue;

                // UTIL > System > Contrast (1-8, 2 = normal): darker dots, and
                // "off" dots more visible, as on a real LCD.
                const float c = (float) (screen.contrast - 2);
                g.setColour (ink.withAlpha (on ? juce::jlimit (0.5f, 1.0f, 0.86f + c * 0.05f)
                                               : juce::jlimit (0.0f, 0.25f, 0.055f + c * 0.02f)));
                g.fillRoundedRectangle (ox + (float) x * pitch, oy + (float) y * pitch, size, size, 0.5f);
            }
        }

        // Segment icon row
        paintSegmentRow (g, iconRow, screen);
    }

    // Glass: inner shadow along the top, a faint reflection, its edges catching the light
    Skin::paintGlass (g, bezel);
    g.setColour (juce::Colour (0xc0d8e060));
    g.fillRect (bezel.getX() + 2.0f, bezel.getY(), bezel.getWidth() - 4.0f, 1.0f);
    g.setColour (juce::Colour (0xe0fbfaa0));
    g.fillRect (bezel.getX() + 2.0f, bezel.getBottom() - 1.0f, bezel.getWidth() - 4.0f, 1.0f);
    g.setColour (juce::Colour (0x80c8e040));
    g.fillRect (bezel.getX(), bezel.getY() + 2.0f, 1.0f, bezel.getHeight() - 4.0f);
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
                          s.allPart ? juce::String ("  ") : s.receiveChannel > 16 ? juce::String ("AL") : s.receiveChannel > 15 ? juce::String ("oF")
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
            g.setFont (sans (10.0f));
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
        const juce::String digits = juce::String (std::abs (s.noteShift)).paddedLeft (' ', 2);
        drawSevenSegmentText (g, column ("KEY").reduced (4.0f, 3.0f), (s.noteShift < 0 ? "-" : " ") + digits);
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

//==============================================================================
// The case: one aged metal panel per section (see Skin).
void FrontPanel::paintCase (juce::Graphics& g, juce::Rectangle<int> bounds, bool bottomScrews)
{
    Skin::paintPanel (g, bounds, bounds.getHeight(), bottomScrews ? Skin::Screws::all : Skin::Screws::top);
}

std::unique_ptr<juce::LookAndFeel_V4> FrontPanel::makeLook()
{
    auto look = std::make_unique<PanelLook>();
    look->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2b2b2f));
    look->setColour (juce::TextButton::textColourOffId, Skin::keyText);
    look->setColour (juce::TextButton::textColourOnId, Skin::keyText);
    look->setColour (juce::Slider::trackColourId, Skin::lime);
    return look;
}

juce::Font FrontPanel::panelFont (float height, bool bold) { return sans (height, bold); }

void FrontPanel::paintLcdWindow (juce::Graphics& g, juce::Rectangle<float> glass)
{
    // Black frame, then the green backlight, brighter in the middle
    Skin::paintLcdBezel (g, glass, 3.0f);
    Skin::paintBacklight (g, glass, true);

    // inner shadow along the top edge of the glass
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.3f), 0, glass.getY(),
                                             juce::Colours::transparentBlack, 0, glass.getY() + 9.0f, false));
    g.fillRect (glass.withHeight (9.0f));
}

juce::Colour FrontPanel::lcdInk()   { return ink; }
juce::Colour FrontPanel::bronze()   { return Skin::rimCopper; }

void FrontPanel::paintSectionTitle (juce::Graphics& g, const juce::String& title, juce::Rectangle<int>& area)
{
    // Spaced capitals, light at the top and copper at the bottom, then the "VENUS AUDIO" line.
    auto row = area.removeFromTop (titleHeight - 14).toFloat();
    Skin::paintTitle (g, title, { row.getX() + 16.0f, row.getY() + 22.0f }, 13.5f);

    g.setFont (Skin::font (12.4f, Skin::Weight::extraBold).withHorizontalScale (0.925f));
    Skin::paintPrint (g, "VENUS AUDIO - TECHNOLOGY COLLEGE EDITION", area.removeFromTop (14).toFloat().withTrimmedLeft (15.0f).translated (0.0f, -5.0f),
                      juce::Justification::centredLeft, Skin::printDim);
}

juce::Colour FrontPanel::caseText() { return Skin::print; }

void FrontPanel::paintEngraved (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r,
                                juce::Justification j, juce::Colour colour)
{
    Skin::paintPrint (g, text, r, j, colour);
}
