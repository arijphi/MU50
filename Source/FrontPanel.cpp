#include "FrontPanel.h"
#include <limits>
#include "LcdFont.h"

namespace
{
    // Colours taken from photos of the real unit.
    const juce::Colour bodyText     { 0xffe9dfc8 };   // warm ivory printing
    const juce::Colour caseBase     { 0xff2a2a29 };   // near-black brushed metal
    const juce::Colour plateBase    { 0xffdcc086 };   // champagne gold plate
    const juce::Colour bronzeHi     { 0xffe2c38a };
    const juce::Colour bronzeMid    { 0xffa67f4a };
    const juce::Colour bronzeLo     { 0xff4e3519 };
    const juce::Colour plateText    { 0xff2a2620 };
    const juce::Colour lcdGlow      { 0xffd2f54a };
    const juce::Colour lcdEdge      { 0xff96c626 };
    const juce::Colour ink          { 0xff15210a };

    juce::Font sans (float h, bool bold = true)
    {
        return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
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

    void engravedText (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r,
                       juce::Justification j, juce::Colour colour, bool onDark)
    {
        // A one-pixel highlight or shadow under the letters, as if printed on metal.
        g.setColour (onDark ? juce::Colours::black.withAlpha (0.8f) : juce::Colours::white.withAlpha (0.45f));
        g.drawText (text, r.translated (0.0f, 1.0f), j, false);
        g.setColour (colour);
        g.drawText (text, r, j, false);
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

    void screw (juce::Graphics& g, float cx, float cy, float r, float angle)
    {
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillEllipse (cx - r - 1.0f, cy - r, 2 * r + 2.0f, 2 * r + 2.0f);
        g.setGradientFill (juce::ColourGradient (bronzeHi, cx - r * 0.5f, cy - r,
                                                 bronzeLo, cx + r * 0.5f, cy + r, false));
        g.fillEllipse (cx - r, cy - r, 2 * r, 2 * r);
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.drawEllipse (cx - r + 0.8f, cy - r + 0.8f, 2 * r - 1.6f, 2 * r - 1.6f, 0.6f);
        g.setColour (juce::Colour (0xff22180c));
        const auto t = juce::AffineTransform::rotation (angle, cx, cy);
        juce::Path slot;
        slot.addRectangle (cx - r * 0.7f, cy - 0.8f, r * 1.4f, 1.6f);
        slot.addRectangle (cx - 0.8f, cy - r * 0.7f, 1.6f, r * 1.4f);
        g.fillPath (slot, t);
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

    // A studio knob: soft shadow, black ribbed rubber skirt, aluminium cap with
    // a slightly concave top, and an engraved white pointer.
    void drawMetalKnob (juce::Graphics& g, juce::Point<float> c, float r, float angle, bool withTicks)
    {
        const float twoPi = juce::MathConstants<float>::twoPi;

        if (withTicks)
        {
            for (int i = 0; i <= 10; ++i)
            {
                const float a = juce::jmap ((float) i, 0.0f, 10.0f, -2.36f, 2.36f);
                const bool major = i % 5 == 0;
                const float r0 = r + 5.0f, r1 = r + (major ? 10.0f : 8.0f);
                g.setColour (juce::Colours::black.withAlpha (0.8f));
                g.drawLine (c.x + std::sin (a) * r0, c.y - std::cos (a) * r0 + 1.0f,
                            c.x + std::sin (a) * r1, c.y - std::cos (a) * r1 + 1.0f, major ? 1.6f : 1.1f);
                g.setColour (juce::Colour (0xffd8d8dc).withAlpha (major ? 0.9f : 0.6f));
                g.drawLine (c.x + std::sin (a) * r0, c.y - std::cos (a) * r0,
                            c.x + std::sin (a) * r1, c.y - std::cos (a) * r1, major ? 1.6f : 1.1f);
            }
        }

        // Soft drop shadow, cast down and to the right
        for (int i = 8; i >= 1; --i)
        {
            const float e = (float) i * 0.9f;
            g.setColour (juce::Colours::black.withAlpha (0.07f));
            g.fillEllipse (c.x - r - e + 1.5f, c.y - r - e + 3.5f, 2 * (r + e), 2 * (r + e));
        }

        // Ribbed skirt: alternating ridges, lit from the top left
        g.setColour (juce::Colour (0xff060607));
        g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);

        constexpr int ridges = 36;
        for (int i = 0; i < ridges; ++i)
        {
            const float a0 = (float) i / (float) ridges * twoPi + angle;
            const float a1 = a0 + twoPi / (float) ridges * 0.55f;
            const float light = 0.5f + 0.5f * std::cos (0.5f * (a0 + a1) + 0.8f); // brightest towards top left
            juce::Path ridge;
            ridge.addPieSegment (c.x - r, c.y - r, 2 * r, 2 * r, a0, a1, 0.80f);
            g.setColour (juce::Colour (0xff1c1c20).interpolatedWith (juce::Colour (0xff5a5a62), light * light));
            g.fillPath (ridge);
        }

        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.drawEllipse (c.x - r + 0.5f, c.y - r + 0.5f, 2 * r - 1.0f, 2 * r - 1.0f, 0.8f);

        // Collar between skirt and cap
        const float cr = r * 0.78f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2a2a2e), c.x, c.y - cr, juce::Colour (0xff000000), c.x, c.y + cr, false));
        g.fillEllipse (c.x - cr - 1.2f, c.y - cr - 1.2f, 2 * cr + 2.4f, 2 * cr + 2.4f);

        // Aluminium cap
        fillTurnedMetal (g, c, cr, -0.6f, juce::Colour (0xff6e6e74), juce::Colour (0xfff2f2f4));

        // concave top: darker towards the top edge, lighter towards the bottom
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.22f), c.x, c.y - cr,
                                                 juce::Colours::white.withAlpha (0.10f), c.x, c.y + cr, false));
        g.fillEllipse (c.x - cr, c.y - cr, 2 * cr, 2 * cr);

        // chamfer
        g.setColour (juce::Colours::white.withAlpha (0.55f));
        juce::Path chamfer;
        chamfer.addCentredArc (c.x, c.y, cr - 0.6f, cr - 0.6f, 0.0f, -2.6f, 0.4f, true);
        g.strokePath (chamfer, juce::PathStrokeType (1.0f));
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.drawEllipse (c.x - cr, c.y - cr, 2 * cr, 2 * cr, 0.7f);

        // Engraved pointer: dark groove with a white fill
        const float s = std::sin (angle), co = std::cos (angle);
        const juce::Line<float> pointer (c.x + s * cr * 0.30f, c.y - co * cr * 0.30f, c.x + s * cr * 0.90f, c.y - co * cr * 0.90f);
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.drawLine (pointer, 3.0f);
        g.setColour (juce::Colours::white);
        g.drawLine (pointer.withShortenedStart (0.5f).withShortenedEnd (0.5f), 1.6f);

        // Pointer line on the skirt too, so the position reads from a distance
        g.setColour (juce::Colour (0xffe8e8e8));
        g.drawLine (c.x + s * r * 0.84f, c.y - co * r * 0.84f, c.x + s * r * 0.99f, c.y - co * r * 0.99f, 2.0f);
    }

    // A panel jack socket: knurled chrome nut, washer, and a deep dark hole.
    void drawJack (juce::Graphics& g, juce::Point<float> c, float holeR)
    {
        const float twoPi = juce::MathConstants<float>::twoPi;
        const float nutR = holeR * 2.05f;

        // shadow
        for (int i = 6; i >= 1; --i)
        {
            const float e = (float) i * 0.8f;
            g.setColour (juce::Colours::black.withAlpha (0.08f));
            g.fillEllipse (c.x - nutR - e + 1.0f, c.y - nutR - e + 2.5f, 2 * (nutR + e), 2 * (nutR + e));
        }

        // dark washer on the panel
        g.setColour (juce::Colour (0xff0c0c0e));
        g.fillEllipse (c.x - nutR - 2.0f, c.y - nutR - 2.0f, 2 * nutR + 4.0f, 2 * nutR + 4.0f);

        // knurled ring nut: fine teeth around the edge
        fillTurnedMetal (g, c, nutR, -0.7f, juce::Colour (0xff55555b), juce::Colour (0xffe6e6ea));

        constexpr int teeth = 40;
        for (int i = 0; i < teeth; ++i)
        {
            const float a = (float) i / (float) teeth * twoPi;
            const float light = 0.5f + 0.5f * std::cos (a + 0.8f);
            g.setColour (juce::Colours::black.withAlpha (0.35f - 0.2f * light));
            g.drawLine (c.x + std::sin (a) * nutR * 0.80f, c.y - std::cos (a) * nutR * 0.80f,
                        c.x + std::sin (a) * nutR * 0.99f, c.y - std::cos (a) * nutR * 0.99f, 1.0f);
        }

        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawEllipse (c.x - nutR, c.y - nutR, 2 * nutR, 2 * nutR, 0.8f);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawEllipse (c.x - nutR * 0.78f, c.y - nutR * 0.78f, 2 * nutR * 0.78f, 2 * nutR * 0.78f, 0.8f);

        // threaded sleeve
        const float sleeveR = holeR * 1.35f;
        juce::ColourGradient sleeve (juce::Colour (0xff2a2a2e), c.x, c.y - sleeveR, juce::Colour (0xffb8b8be), c.x, c.y + sleeveR, false);
        g.setGradientFill (sleeve);
        g.fillEllipse (c.x - sleeveR, c.y - sleeveR, 2 * sleeveR, 2 * sleeveR);

        for (float rr = holeR + 0.8f; rr < sleeveR; rr += 1.2f)
        {
            g.setColour (juce::Colours::black.withAlpha (0.25f));
            g.drawEllipse (c.x - rr, c.y - rr, 2 * rr, 2 * rr, 0.5f);
        }

        // the hole: black, with depth (lighter inner wall at the bottom)
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff000000), c.x, c.y - holeR * 0.3f,
                                                 juce::Colour (0xff3a3a40), c.x, c.y + holeR, false));
        g.fillEllipse (c.x - holeR, c.y - holeR, 2 * holeR, 2 * holeR);
        g.setColour (juce::Colour (0xff000000));
        g.fillEllipse (c.x - holeR * 0.72f, c.y - holeR * 0.85f, holeR * 1.44f, holeR * 1.44f);

        // a glint of the contact inside
        g.setColour (juce::Colour (0xffb89a5a).withAlpha (0.5f));
        g.fillEllipse (c.x + holeR * 0.15f, c.y + holeR * 0.25f, holeR * 0.35f, holeR * 0.22f);
    }

    class PanelLook : public juce::LookAndFeel_V4
    {
    public:
        void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                               float startAngle, float endAngle, juce::Slider&) override
        {
            const auto c = juce::Rectangle<int> (x, y, w, h).toFloat().getCentre();
            const float r = (float) juce::jmin (w, h) * 0.5f - 10.0f;
            drawMetalKnob (g, c, r, startAngle + pos * (endAngle - startAngle), true);
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
        {
            // Glossy black key with a thin bronze outline
            auto r = b.getLocalBounds().toFloat().reduced (1.5f);
            softShadow (g, r, 4.0f, 2.0f, 0.9f, 1.5f);
            const bool latched = b.getClickingTogglesState() && b.getToggleState();
            const bool in = down || latched;   // a latched toggle stays pushed in

            g.setGradientFill (juce::ColourGradient (in ? juce::Colour (0xff121212) : juce::Colour (over ? 0xff3a3936 : 0xff2e2d2a),
                                                     0, r.getY(), in ? juce::Colour (0xff1e1d1b) : juce::Colour (0xff080808),
                                                     0, r.getBottom(), false));
            g.fillRoundedRectangle (r, 5.0f);

            // gloss on the upper half
            if (! in)
            {
                auto gloss = r.reduced (2.0f, 1.5f).withHeight (r.getHeight() * 0.45f);
                g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.20f), 0, gloss.getY(),
                                                         juce::Colours::white.withAlpha (0.02f), 0, gloss.getBottom(), false));
                g.fillRoundedRectangle (gloss, 4.0f);
            }

            g.setColour (juce::Colours::black);
            g.drawRoundedRectangle (r.expanded (0.6f), 5.5f, 1.0f);
            g.setGradientFill (juce::ColourGradient (bronzeHi.withAlpha (in ? 0.5f : 0.85f), 0, r.getY(),
                                                     bronzeLo.withAlpha (0.9f), 0, r.getBottom(), false));
            g.drawRoundedRectangle (r.reduced (0.4f), 5.0f, 0.9f);

            // Toggles carry a round LED, lit lime with a halo when ON.
            if (b.getClickingTogglesState())
            {
                const juce::Rectangle<float> led (r.getX() + 7.0f, r.getCentreY() - 3.5f, 7.0f, 7.0f);
                g.setColour (juce::Colours::black.withAlpha (0.8f));
                g.fillEllipse (led.expanded (1.2f));

                if (latched)
                {
                    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffc8f040).withAlpha (0.55f), led.getCentreX(), led.getCentreY(),
                                                             juce::Colour (0x00c8f040), led.getCentreX() + 8.0f, led.getCentreY(), true));
                    g.fillEllipse (led.expanded (5.0f));
                    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff4ffc0), led.getCentreX() - 1.0f, led.getCentreY() - 1.5f,
                                                             juce::Colour (0xff8cc81e), led.getCentreX(), led.getBottom(), true));
                }
                else
                {
                    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a4628), led.getCentreX() - 1.0f, led.getCentreY() - 1.5f,
                                                             juce::Colour (0xff141a0c), led.getCentreX(), led.getBottom(), true));
                }
                g.fillEllipse (led);
                g.setColour (juce::Colours::white.withAlpha (latched ? 0.7f : 0.15f));
                g.fillEllipse (led.getX() + 1.8f, led.getY() + 1.2f, 2.2f, 1.6f);
            }
        }

        void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                               juce::Slider::SliderStyle style, juce::Slider& s) override
        {
            if (style != juce::Slider::LinearHorizontal && style != juce::Slider::LinearVertical)
            {
                LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, minPos, maxPos, style, s);
                return;
            }

            // Black slot, glowing lime track, small pearl ball
            const bool horizontal = style == juce::Slider::LinearHorizontal;
            const auto area = juce::Rectangle<int> (x, y, w, h).toFloat();
            const float thick = 5.0f;
            const auto slot = horizontal ? juce::Rectangle<float> (area.getX(), area.getCentreY() - thick * 0.5f, area.getWidth(), thick)
                                         : juce::Rectangle<float> (area.getCentreX() - thick * 0.5f, area.getY(), thick, area.getHeight());

            g.setColour (juce::Colours::black);
            g.fillRoundedRectangle (slot.expanded (1.0f), thick * 0.5f + 1.0f);
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.drawRoundedRectangle (slot.expanded (1.5f).translated (0.0f, 0.5f), thick * 0.5f + 1.5f, 0.6f);

            const auto fill = horizontal ? slot.withRight (pos) : slot.withTop (pos);
            const auto lime = s.findColour (juce::Slider::trackColourId).withAlpha (1.0f);

            if (fill.getWidth() > 0.5f && fill.getHeight() > 0.5f)
            {
                g.setColour (lime.withAlpha (0.18f));
                g.fillRoundedRectangle (fill.expanded (3.0f), thick);
                g.setGradientFill (horizontal ? juce::ColourGradient (lime.brighter (0.3f), 0, fill.getY(), lime.darker (0.3f), 0, fill.getBottom(), false)
                                              : juce::ColourGradient (lime.brighter (0.3f), fill.getX(), 0, lime.darker (0.3f), fill.getRight(), 0, false));
                g.fillRoundedRectangle (fill.reduced (0.5f), thick * 0.5f);
            }

            const float r = 7.0f;
            const auto c = horizontal ? juce::Point<float> (pos, slot.getCentreY()) : juce::Point<float> (slot.getCentreX(), pos);
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.fillEllipse (c.x - r + 0.5f, c.y - r + 1.8f, 2 * r, 2 * r);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffffffff), c.x - r * 0.35f, c.y - r * 0.45f,
                                                     juce::Colour (0xff9a968c), c.x + r * 0.6f, c.y + r, true));
            g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.drawEllipse (c.x - r, c.y - r, 2 * r, 2 * r, 0.7f);
        }

        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool over, bool down) override
        {
            // Toggles: the text starts after the LED
            if (! b.getClickingTogglesState())
            {
                LookAndFeel_V4::drawButtonText (g, b, over, down);
                return;
            }

            g.setFont (getTextButtonFont (b, b.getHeight()));
            g.setColour (b.findColour (b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId)
                          .withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
            g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft (18).withTrimmedRight (4),
                              juce::Justification::centred, 1, 0.75f);
        }

        juce::Font getPopupMenuFont() override
        {
            return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::bold));
        }

        juce::Font getTextButtonFont (juce::TextButton&, int) override
        {
            return juce::Font (juce::FontOptions (12.0f, juce::Font::bold));
        }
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
        auto r = getLocalBounds().toFloat().reduced (4.0f);
        const auto d = juce::jmin (r.getWidth(), r.getHeight());
        r = r.withSizeKeepingCentre (d, d);

        // Recess in the panel around the button
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.85f), r.getCentreX(), r.getY() - 2.0f,
                                                 juce::Colours::white.withAlpha (grey ? 0.35f : 0.10f), r.getCentreX(), r.getBottom() + 3.0f, false));
        g.fillEllipse (r.expanded (2.5f));

        // Soft drop shadow (smaller when pressed)
        const float lift = down ? 0.5f : 2.0f;
        for (int i = 4; i >= 1; --i)
        {
            g.setColour (juce::Colours::black.withAlpha (0.10f));
            g.fillEllipse (r.translated (0.0f, lift + (float) i * 0.5f).expanded ((float) i * 0.6f));
        }

        auto cap = r.translated (0.0f, down ? 1.0f : 0.0f);

        // Side of the cap
        g.setColour (grey ? juce::Colour (0xff6c6a64) : juce::Colour (0xff050506));
        g.fillEllipse (cap.translated (0.0f, 1.2f));

        // Top of the cap: soft rubber with a dome-shaped light
        // (plate buttons: pearl)
        juce::Colour hi  = grey ? juce::Colour (0xfff4f2ec) : juce::Colour (0xff4a4a50);
        juce::Colour mid = grey ? juce::Colour (0xffc8c4ba) : juce::Colour (0xff26262a);
        juce::Colour lo  = grey ? juce::Colour (0xff8a857a) : juce::Colour (0xff101012);

        if (down)
        {
            hi = hi.darker (0.25f); mid = mid.darker (0.25f); lo = lo.darker (0.2f);
        }
        else if (over)
        {
            hi = hi.brighter (0.12f); mid = mid.brighter (0.08f);
        }

        juce::ColourGradient dome (hi, cap.getCentreX() - d * 0.15f, cap.getY() + d * 0.2f,
                                   lo, cap.getCentreX() + d * 0.35f, cap.getBottom(), true);
        dome.addColour (0.5, mid);
        g.setGradientFill (dome);
        g.fillEllipse (cap);

        // Fine texture ring and edge
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.drawEllipse (cap, 0.9f);
        g.setColour (juce::Colours::white.withAlpha (grey ? 0.35f : 0.12f));
        g.drawEllipse (cap.reduced (1.2f).withTrimmedBottom (d * 0.4f), 0.7f);

        // Specular highlight
        auto spec = cap.reduced (d * 0.26f, d * 0.30f).translated (-d * 0.05f, -d * 0.16f);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (down ? 0.10f : 0.28f), spec.getCentreX(), spec.getY(),
                                                 juce::Colours::white.withAlpha (0.0f), spec.getCentreX(), spec.getBottom(), false));
        g.fillEllipse (spec);

        // Status LED (PLAY)
        if (canLight)
        {
            const auto led = juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ 3.5f, 3.5f });

            if (lit)
            {
                g.setColour (juce::Colour (0x5566ff44));
                g.fillEllipse (led.expanded (3.0f));
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xffeaffd0), led.getCentreX(), led.getY(),
                                                         juce::Colour (0xff3fcf2a), led.getCentreX(), led.getBottom(), false));
            }
            else
            {
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3d5236), led.getCentreX(), led.getY(),
                                                         juce::Colour (0xff1a2416), led.getCentreX(), led.getBottom(), false));
            }

            g.fillEllipse (led);
            g.setColour (juce::Colours::black.withAlpha (0.6f));
            g.drawEllipse (led, 0.6f);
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
    lookAndFeel = std::make_unique<PanelLook>();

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
    volumeKnob.setTooltip ("POWER/VOL : volume de sortie (Alt + clic : valeur par defaut)");
    volumeKnob.setDoubleClickReturnValue (true, 0.8, juce::ModifierKeys::altModifier);
    volumeKnob.setTooltip ("POWER/VOL : clic = allumer / eteindre, tourner = volume de sortie (Alt + clic : volume par defaut)");
    volumeKnob.addMouseListener (this, false);
    addAndMakeVisible (volumeKnob);

    inputKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    inputKnob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    inputKnob.setRange (0.0, 1.0);
    inputKnob.setValue (inGain.load(), juce::dontSendNotification);
    inputKnob.onValueChange = [this] { inGain = (float) inputKnob.getValue(); };
    inputKnob.setDoubleClickReturnValue (true, 0.7, juce::ModifierKeys::altModifier);
    inputKnob.setTooltip ("INPUT : volume de l'entree audio. Dans Logic, choisis la source dans le menu Side Chain "
                          "en haut de la fenetre du plugin (Alt + clic : valeur par defaut)");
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
        repaint (0, 70, 110, 70);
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
    plateBounds = { 228, 14, 560, 212 };

    if (bodyTexture.getWidth() != getWidth() || bodyTexture.getHeight() != getHeight())
    {
        bodyTexture  = makeBrushed (getWidth(), getHeight(), caseBase, 0.075f, 1);
        plateTexture = makeBrushed (plateBounds.getWidth(), plateBounds.getHeight(), plateBase, 0.07f, 2);
    }
    lcdBounds   = { 244, 42, 420, 150 };
    dotBounds   = { lcdBounds.getX() + 12, lcdBounds.getY() + 10, dotsWide * 3, dotsHigh * 3 };
    iconRow     = { (float) dotBounds.getX(), (float) dotBounds.getBottom() + 8.0f,
                    (float) dotBounds.getWidth(), (float) lcdBounds.getBottom() - (float) dotBounds.getBottom() - 16.0f };

    volumeKnob.setBounds (128, 138, 50, 50);
    inputKnob.setBounds  (127, 72, 50, 50);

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

//==============================================================================
juce::String FrontPanel::iconAt (juce::Point<float> pos) const
{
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
    if (dotBounds.contains (e.getPosition()) && barPartAt (e.position) >= 0 && panel.getScreen().hasPartBars)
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
    if (dotBounds.contains (e.getPosition()))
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

            hint.setText (hintText.isNotEmpty() ? hintText : title + " : tape la valeur, Entree = OK, Echap = annuler",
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
    const auto area = dotBounds.withTrimmedTop (dotBounds.getHeight() / 2).reduced (2, 2);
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
    const float dx = (pos.x - (float) dotBounds.getX()) / 3.0f;
    if (dx < 0.0f || dx >= 65.0f)
        return -1;

    return juce::jlimit (0, 15, (int) ((dx - 1.0f) / 4.0f));
}

float FrontPanel::barFractionAt (juce::Point<float> pos) const
{
    // Bars stand on dot row 25 and are up to 24 dots high.
    const float dy = (pos.y - (float) dotBounds.getY()) / 3.0f;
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
        const float dx = juce::jlimit ((float) dotBounds.getX(), (float) dotBounds.getX() + 64.0f * 3.0f - 1.0f, e.position.x);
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

    if (clicked && dotBounds.contains (e.getPosition()))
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
            menu.addSectionHeader ("Autres banques");
            menu.addSubMenu ("Choisir une banque", others);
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

        if (span > 0 && dotBounds.contains (e.getPosition()))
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
    paintCase (g, getLocalBounds(), bodyTexture);

    // Engraved grooves around the control groups
    auto groove = [&g] (juce::Rectangle<float> r)
    {
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.drawRoundedRectangle (r, 6.0f, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawRoundedRectangle (r.translated (0.0f, 1.0f), 6.0f, 1.0f);
    };

    groove ({ 22.0f, 50.0f, 190.0f, 168.0f });
    groove ({ 806.0f, 20.0f, 322.0f, 200.0f });

    // Brand
    g.setFont (sans (17.0f));
    engravedText (g, "VENUS AUDIO", { 24.0f, 16.0f, 190.0f, 22.0f }, juce::Justification::centredLeft, bodyText, true);
    g.setFont (sans (8.5f, false));
    engravedText (g, "TECHNOLOGY COLLEGE EDITION", { 25.0f, 34.0f, 190.0f, 12.0f }, juce::Justification::centredLeft,
                  bodyText.withAlpha (0.8f), true);

    // The MIDI port of this instance, under the left section
    if (warning.isNotEmpty())
        engravedText (g, warning, { 24.0f, 221.0f, 188.0f, 12.0f }, juce::Justification::centredLeft,
                      juce::Colour (0xffffb340), true);
    else if (portLabel.isNotEmpty())
        engravedText (g, portLabel, { 24.0f, 221.0f, 188.0f, 12.0f }, juce::Justification::centredLeft,
                      bodyText.withAlpha (0.7f), true);

    // The version, small, at the right of the brand: to see it at a glance
    engravedText (g, "v" JucePlugin_VersionString, { 24.0f, 22.0f, 188.0f, 14.0f }, juce::Justification::centredRight,
                  bodyText.withAlpha (0.7f), true);

    // Jacks (drawn only: the INPUT section is not emulated)
    drawJack (g, { 60.0f, 92.0f }, 7.0f);

    // A jack plug in the INPUT socket while audio arrives through it
    if (inputPlugged)
    {
        const float cx = 60.0f, cy = 92.0f;
        juce::Path cable;
        cable.startNewSubPath (cx, cy);
        cable.cubicTo (cx - 12.0f, cy + 6.0f, cx - 32.0f, cy + 22.0f, 0.0f, cy + 30.0f);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.strokePath (cable, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                      juce::AffineTransform::translation (1.5f, 2.5f));
        g.setColour (juce::Colour (0xff1a1a1c));
        g.strokePath (cable, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // plug seen from the front: black rubber boot around a chrome barrel
        const float r = 13.0f;
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (cx - r + 1.5f, cy - r + 3.0f, 2 * r, 2 * r);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3a3e), cx - r * 0.4f, cy - r,
                                                 juce::Colour (0xff050506), cx + r * 0.4f, cy + r, false));
        g.fillEllipse (cx - r, cy - r, 2 * r, 2 * r);
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.drawEllipse (cx - r + 1.0f, cy - r + 1.0f, 2 * r - 2.0f, 2 * r - 2.0f, 1.0f);

        const float b = 6.5f;
        fillTurnedMetal (g, { cx, cy }, b, -0.7f, juce::Colour (0xff4a4a50), juce::Colour (0xfff0f0f2));
        g.setColour (juce::Colour (0xffb08a40));
        g.fillEllipse (cx - 2.0f, cy - 2.0f, 4.0f, 4.0f); // gold-plated end of the plug
    }
    drawJack (g, { 60.0f, 163.0f }, 5.0f);

    g.setFont (sans (10.5f));
    engravedText (g, "INPUT", { 118.0f, 55.0f, 70.0f, 14.0f }, juce::Justification::centred, bodyText, true);

    g.setColour (bodyText.withAlpha (0.35f));
    for (float x = 80; x < 128; x += 4)
        g.fillRect (x, 92.0f, 2.0f, 1.0f);

    engravedText (g, "PHONES", { 26.0f, 128.0f, 70.0f, 14.0f }, juce::Justification::centred, bodyText, true);
    engravedText (g, "POWER/VOL", { 113.0f, 122.0f, 80.0f, 14.0f }, juce::Justification::centred, bodyText, true);
    g.setFont (sans (8.5f));
    engravedText (g, "PUSH ON/OFF", { 113.0f, 196.0f, 80.0f, 12.0f }, juce::Justification::centred, bodyText.withAlpha (0.7f), true);

    // Right section labels
    g.setFont (sans (10.5f));
    auto label = [&g] (const juce::String& t, juce::Rectangle<float> r, juce::Justification j)
    {
        engravedText (g, t, r, j, bodyText, true);
    };

    label ("MUTE/", { 806.0f, 46.0f, 60.0f, 14.0f }, juce::Justification::centredRight);
    label ("SOLO",  { 806.0f, 59.0f, 60.0f, 14.0f }, juce::Justification::centredRight);
    label ("ENTER", { 806.0f, 117.0f, 60.0f, 14.0f }, juce::Justification::centredRight);
    label ("EXIT",  { 806.0f, 179.0f, 60.0f, 14.0f }, juce::Justification::centredRight);

    auto pairLabel = [&label] (const juce::String& text, float y)
    {
        label (juce::String::fromUTF8 ("\xe2\x8a\x96 ") + text + juce::String::fromUTF8 (" \xe2\x8a\x95"),
               { 939.0f, y, 100.0f, 14.0f }, juce::Justification::centred);
    };

    pairLabel ("PART", 26);
    pairLabel ("SELECT", 92);
    pairLabel ("VALUE", 154);

    // "ALL" bracket under PART: both PART buttons together
    g.setFont (sans (8.5f));
    label ("ALL", { 974.0f, 78.0f, 30.0f, 10.0f }, juce::Justification::centred);
    g.setColour (bodyText.withAlpha (0.8f));
    g.drawLine (962, 83, 972, 83, 1.0f);
    g.drawLine (1006, 83, 1016, 83, 1.0f);

    // Help printed like "TECHNOLOGY COLLEGE EDITION"
    g.setFont (sans (8.5f, false));
    const auto help = bodyText.withAlpha (0.8f);
    engravedText (g, "MAJ + CLIC PART", { 1042.0f, 49.0f, 84.0f, 12.0f }, juce::Justification::centredLeft, help, true);
    engravedText (g, "= ALL",           { 1042.0f, 60.0f, 84.0f, 12.0f }, juce::Justification::centredLeft, help, true);
    engravedText (g, "2 x ENTER",       { 1042.0f, 113.0f, 84.0f, 12.0f }, juce::Justification::centredLeft, help, true);
    engravedText (g, "= SYSEX",         { 1042.0f, 124.0f, 84.0f, 12.0f }, juce::Justification::centredLeft, help, true);
}

void FrontPanel::paintPlate (juce::Graphics& g)
{
    auto plate = plateBounds.toFloat();
    softShadow (g, plate, 3.0f, 5.0f, 0.9f, 2.0f);

    {
        juce::Graphics::ScopedSaveState state (g);
        juce::Path shape;
        shape.addRoundedRectangle (plate, 3.0f);
        g.reduceClipRegion (shape);

        g.setOpacity (1.0f); // drawImage uses the current colour's opacity

        if (plateTexture.isValid())
            g.drawImageAt (plateTexture, plateBounds.getX(), plateBounds.getY());

        juce::ColourGradient sheen (juce::Colours::white.withAlpha (0.30f), 0, plate.getY(),
                                    juce::Colour (0xff5a4220).withAlpha (0.28f), 0, plate.getBottom(), false);
        sheen.addColour (0.35, juce::Colours::white.withAlpha (0.06f));
        g.setGradientFill (sheen);
        g.fillRect (plate);

        // warm shading towards the ends
        g.setGradientFill (juce::ColourGradient (juce::Colours::transparentBlack, plate.getCentreX(), plate.getCentreY(),
                                                 juce::Colour (0xff3a2810).withAlpha (0.25f), plate.getX(), plate.getCentreY(), true));
        g.fillRect (plate);
    }

    // bevel
    g.setColour (juce::Colours::white.withAlpha (0.75f));
    g.drawLine (plate.getX() + 3, plate.getY() + 1.0f, plate.getRight() - 3, plate.getY() + 1.0f, 1.2f);
    g.setColour (juce::Colour (0xff7a5c30).withAlpha (0.8f));
    g.drawLine (plate.getX() + 3, plate.getBottom() - 1.0f, plate.getRight() - 3, plate.getBottom() - 1.0f, 1.2f);
    g.setColour (juce::Colour (0xff3a2a14));
    g.drawRoundedRectangle (plate, 3.0f, 1.0f);

    // "TONE GENERATOR  MU50" header, MU50 in slanted outline letters
    g.setColour (plateText);
    g.setFont (sans (11.0f));
    g.drawText ("TONE GENERATOR", lcdBounds.getX() + 4, 18, 120, 16, juce::Justification::centredLeft);

    // (baseline a few pixels above the LCD frame, so the letters don't touch it)
    juce::GlyphArrangement ga;
    ga.addLineOfText (sans (22.0f), "MU50", 0.0f, 0.0f);
    juce::Path title;
    ga.createPath (title);
    title.applyTransform (juce::AffineTransform::shear (-0.25f, 0.0f).translated ((float) lcdBounds.getX() + 128.0f, 31.5f));
    g.setColour (juce::Colour (0xff0c0b0a));   // solid black letters
    g.fillPath (title);

    // Labels under the LCD icons
    g.setFont (sans (9.5f));
    const float iconX = (float) dotBounds.getX();

    for (const auto& c : iconColumns)
        g.drawText (c.label, juce::Rectangle<float> (iconX + c.x - 8.0f, (float) lcdBounds.getBottom() + 7.0f, c.w + 16.0f, 12.0f),
                    juce::Justification::centred);

    // Mode list with the current mode marked
    const auto screen = panel.getScreen();
    const float mx = (float) lcdBounds.getRight() + 11.0f;

    // "GM" and "XG" badges (our own drawing, not the official logos)
    auto badge = [&g] (juce::Rectangle<float> r, const juce::String& big, const juce::String& small)
    {
        softShadow (g, r, 3.0f, 2.0f, 0.7f, 1.5f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff6ead0), 0, r.getY(), juce::Colour (0xffc9ad78), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (juce::Colours::white.withAlpha (0.8f));
        g.drawLine (r.getX() + 3, r.getY() + 1.0f, r.getRight() - 3, r.getY() + 1.0f, 1.0f);
        g.setColour (juce::Colour (0xff5a4224));
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
        g.setColour (plateText);
        g.setFont (sans (15.0f));
        g.drawText (big, r.withTrimmedBottom (small.isNotEmpty() ? 7.0f : 0.0f), juce::Justification::centred);

        if (small.isNotEmpty())
        {
            g.setFont (sans (5.8f));
            g.drawText (small, r.withTrimmedTop (r.getHeight() - 9.0f).withTrimmedBottom (1.5f), juce::Justification::centred);
        }
    };

    badge ({ mx, 46.0f, 40.0f, 28.0f }, "GM", "GENERAL MIDI");
    badge ({ mx, 80.0f, 40.0f, 28.0f }, "XG", "TONE GEN.");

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

    // Recessed black window frame
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff050504), 0, bezel.getY() - 6.0f,
                                             juce::Colour (0xff2a2a26), 0, bezel.getBottom() + 6.0f, false));
    g.fillRoundedRectangle (bezel.expanded (6.0f), 5.0f);
    g.setGradientFill (juce::ColourGradient (bronzeLo, 0, bezel.getY() - 7.0f, bronzeHi, 0, bezel.getBottom() + 7.0f, false));
    g.drawRoundedRectangle (bezel.expanded (6.5f), 5.5f, 1.2f);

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

    // Backlight: brighter in the middle
    g.setGradientFill (juce::ColourGradient (lcdGlow, bezel.getCentreX(), bezel.getCentreY(),
                                             lcdEdge, bezel.getX(), bezel.getY(), true));
    g.fillRect (bezel);

    auto screen = panel.getScreen();

    if (juce::Time::getMillisecondCounter() < bootUntil)
    {
        // Power-on message
        screen.page = Mu50Panel::Page::info;
        screen.messageTitle = "  VENUS AUDIO";
        screen.message = "  MU50   XG / GM";
    }

    renderDots (screen);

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

    // Glass: inner shadow along the top and a soft diagonal reflection
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.35f), 0, bezel.getY(),
                                             juce::Colours::black.withAlpha (0.0f), 0, bezel.getY() + 12.0f, false));
    g.fillRect (bezel.withHeight (12.0f));

    juce::Path reflection;
    reflection.startNewSubPath (bezel.getX(), bezel.getY());
    reflection.lineTo (bezel.getX() + bezel.getWidth() * 0.62f, bezel.getY());
    reflection.lineTo (bezel.getX() + bezel.getWidth() * 0.38f, bezel.getBottom());
    reflection.lineTo (bezel.getX(), bezel.getBottom());
    reflection.closeSubPath();
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.10f), bezel.getX(), bezel.getY(),
                                             juce::Colours::white.withAlpha (0.0f), bezel.getCentreX(), bezel.getBottom(), false));
    g.fillPath (reflection);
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
// The case: dark brushed metal, lit from above, bevelled edge, corner screws.
void FrontPanel::paintCase (juce::Graphics& g, juce::Rectangle<int> bounds, const juce::Image& texture)
{
    auto body = bounds.toFloat().reduced (1.0f);

    {
        juce::Graphics::ScopedSaveState state (g);
        juce::Path shape;
        shape.addRoundedRectangle (body, 6.0f);
        g.reduceClipRegion (shape);

        g.setOpacity (1.0f); // drawImage uses the current colour's opacity

        if (texture.isValid())
            g.drawImageAt (texture, bounds.getX(), bounds.getY());

        // light from above on a slightly rounded front: a soft sheen in the
        // upper third, darker towards the bottom edge
        {
            // The stops are placed in pixels from the front panel's own
            // height, so a taller box (the MIDI monitor) gets the same sheen
            // on top and the same shadow at the bottom, with the panel's
            // mid tone in between, instead of a stretched, lighter gradient.
            const double h = juce::jmax (1.0, (double) body.getHeight());
            const double ref = juce::jmin (h, (double) preferredHeight);
            auto top = [h, ref] (double f) { return juce::jlimit (0.0, 1.0, f * ref / h); };
            auto bot = [h, ref] (double f) { return juce::jlimit (0.0, 1.0, 1.0 - (1.0 - f) * ref / h); };

            juce::ColourGradient shade (juce::Colours::white.withAlpha (0.16f), 0, body.getY(),
                                        juce::Colours::black.withAlpha (0.34f), 0, body.getBottom(), false);
            shade.addColour (top (0.10), juce::Colours::white.withAlpha (0.10f));
            shade.addColour (top (0.30), juce::Colours::white.withAlpha (0.03f));
            shade.addColour (top (0.65), juce::Colours::black.withAlpha (0.08f));
            if (h > ref)
                shade.addColour (bot (0.65), juce::Colours::black.withAlpha (0.08f));
            shade.addColour (bot (0.90), juce::Colours::black.withAlpha (0.22f));
            g.setGradientFill (shade);
            g.fillRect (body);
        }

        // vignette at the ends
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.0f), body.getCentreX(), body.getCentreY(),
                                                 juce::Colours::black.withAlpha (0.22f), body.getX(), body.getCentreY(), true));
        g.fillRect (body);
    }

    // Bevelled edge: a chamfer lit on top and on the left, in shadow at the
    // bottom and on the right, so the box stands out like a metal case.
    {
        auto rim = body.reduced (3.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.30f), 0, rim.getY(),
                                                 juce::Colours::black.withAlpha (0.55f), 0, rim.getBottom(), false));
        g.drawRoundedRectangle (rim, 5.0f, 4.0f);

        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.10f), rim.getX(), 0,
                                                 juce::Colours::black.withAlpha (0.25f), rim.getRight(), 0, false));
        g.drawRoundedRectangle (rim, 5.0f, 4.0f);

        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawRoundedRectangle (body.reduced (5.5f), 4.0f, 0.8f);
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.drawLine (body.getX() + 8, body.getY() + 1.5f, body.getRight() - 8, body.getY() + 1.5f, 1.0f);
    }

    // thin warm bronze bevel around each section
    {
        auto rim = body.reduced (1.2f);
        juce::ColourGradient bronze (bronzeHi.withAlpha (0.95f), 0, rim.getY(), bronzeLo, 0, rim.getBottom(), false);
        bronze.addColour (0.08, bronzeMid);
        bronze.addColour (0.5, bronzeMid.darker (0.35f));
        g.setGradientFill (bronze);
        g.drawRoundedRectangle (rim, 6.0f, 2.2f);
    }

    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (body, 6.0f, 1.5f);

    // Corner screws (not on a thin strip)
    if (body.getHeight() > 60.0f)
    {
        screw (g, body.getX() + 11.0f, body.getY() + 11.0f, 4.5f, 0.3f);
        screw (g, body.getRight() - 11.0f, body.getY() + 11.0f, 4.5f, 1.1f);
        screw (g, body.getX() + 11.0f, body.getBottom() - 11.0f, 4.5f, 0.7f);
        screw (g, body.getRight() - 11.0f, body.getBottom() - 11.0f, 4.5f, 0.1f);
    }
}

std::unique_ptr<juce::LookAndFeel_V4> FrontPanel::makeLook()
{
    auto look = std::make_unique<PanelLook>();
    look->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2b2b2f));
    look->setColour (juce::TextButton::textColourOffId, bodyText);
    look->setColour (juce::TextButton::textColourOnId, bodyText);
    return look;
}

juce::Font FrontPanel::panelFont (float height, bool bold) { return sans (height, bold); }

//==============================================================================
juce::Image FrontPanel::makeCaseTexture (int width, int height)
{
    return makeBrushed (width, height, caseBase, 0.075f, 1);
}

void FrontPanel::paintCaseShading (juce::Graphics& g, juce::Rectangle<float> area)
{
    juce::ColourGradient shade (juce::Colours::white.withAlpha (0.10f), 0, area.getY(),
                                juce::Colours::black.withAlpha (0.30f), 0, area.getBottom(), false);
    shade.addColour (0.25, juce::Colours::white.withAlpha (0.02f));
    shade.addColour (0.75, juce::Colours::black.withAlpha (0.12f));
    g.setGradientFill (shade);
    g.fillRect (area);

    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.0f), area.getCentreX(), area.getCentreY(),
                                             juce::Colours::black.withAlpha (0.22f), area.getX(), area.getCentreY(), true));
    g.fillRect (area);
}

void FrontPanel::paintLcdWindow (juce::Graphics& g, juce::Rectangle<float> glass)
{
    // Recessed black frame, then the green backlight, brighter in the middle
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff050504), 0, glass.getY() - 6.0f,
                                             juce::Colour (0xff2a2a26), 0, glass.getBottom() + 6.0f, false));
    g.fillRoundedRectangle (glass.expanded (6.0f), 5.0f);
    g.setGradientFill (juce::ColourGradient (bronzeLo, 0, glass.getY() - 7.0f, bronzeHi, 0, glass.getBottom() + 7.0f, false));
    g.drawRoundedRectangle (glass.expanded (6.5f), 5.5f, 1.2f);

    g.setGradientFill (juce::ColourGradient (lcdGlow, glass.getCentreX(), glass.getCentreY(),
                                             lcdEdge, glass.getX(), glass.getY(), true));
    g.fillRect (glass);

    // faint dot-matrix grid
    g.setColour (ink.withAlpha (0.045f));

    for (float y = glass.getY() + 1.0f; y < glass.getBottom(); y += 3.0f)
        g.fillRect (glass.getX(), y, glass.getWidth(), 0.6f);
    for (float x = glass.getX() + 1.0f; x < glass.getRight(); x += 3.0f)
        g.fillRect (x, glass.getY(), 0.6f, glass.getHeight());

    // inner shadow along the top edge of the glass
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.3f), 0, glass.getY(),
                                             juce::Colours::transparentBlack, 0, glass.getY() + 10.0f, false));
    g.fillRect (glass.withHeight (10.0f));
}

juce::Colour FrontPanel::lcdInk()   { return ink; }
juce::Colour FrontPanel::bronze()   { return bronzeMid; }

void FrontPanel::paintSectionTitle (juce::Graphics& g, const juce::String& title, juce::Rectangle<int>& area)
{
    // Italic title, embossed: a dark shadow, then a silver-to-bronze fill.
    auto row = area.removeFromTop (24).toFloat();
    juce::GlyphArrangement ga;
    ga.addLineOfText (juce::Font (juce::FontOptions (19.0f, juce::Font::bold | juce::Font::italic)), title,
                      row.getX() + 2.0f, row.getCentreY() + 7.0f);
    juce::Path p;
    ga.createPath (p);

    g.setColour (juce::Colours::black.withAlpha (0.85f));
    g.fillPath (p, juce::AffineTransform::translation (0.0f, 1.5f));
    const auto b = p.getBounds();
    juce::ColourGradient fill (juce::Colour (0xfff6f2ea), 0, b.getY(), juce::Colour (0xffb08a58), 0, b.getBottom(), false);
    fill.addColour (0.55, juce::Colour (0xffd8ccb8));
    g.setGradientFill (fill);
    g.fillPath (p);
    g.setColour (juce::Colours::white.withAlpha (0.25f));
    g.strokePath (p, juce::PathStrokeType (0.4f));

    g.setFont (sans (8.5f, false));
    engravedText (g, "VENUS AUDIO  -  TECHNOLOGY COLLEGE EDITION", area.removeFromTop (12).toFloat().withTrimmedLeft (2.0f),
                  juce::Justification::centredLeft, bodyText.withAlpha (0.85f), true);
}
juce::Colour FrontPanel::caseText() { return bodyText; }

void FrontPanel::paintEngraved (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r,
                                juce::Justification j, juce::Colour colour)
{
    engravedText (g, text, r, j, colour, true);
}
