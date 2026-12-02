#include "Skin.h"
#include "BinaryData.h"
#include <map>
#include <tuple>

//==============================================================================
// Text: the four weights of Nunito Sans, loaded once while an editor is open.
struct Skin::FontScope::Shared : public juce::LookAndFeel_V4
{
    Shared()
    {
        faces[0] = load (BinaryData::NunitoSansMedium_ttf,    BinaryData::NunitoSansMedium_ttfSize);
        faces[1] = load (BinaryData::NunitoSansSemiBold_ttf,  BinaryData::NunitoSansSemiBold_ttfSize);
        faces[2] = load (BinaryData::NunitoSansBold_ttf,      BinaryData::NunitoSansBold_ttfSize);
        faces[3] = load (BinaryData::NunitoSansExtraBold_ttf, BinaryData::NunitoSansExtraBold_ttfSize);
        instance = this;

        // The default look and feel is the one asked for the typeface of a
        // font that names none: from now on, the plugin's sans serif is ours.
        juce::LookAndFeel::setDefaultLookAndFeel (this);
        juce::Typeface::clearTypefaceCache();
    }

    ~Shared() override
    {
        instance = nullptr;

        if (&juce::LookAndFeel::getDefaultLookAndFeel() == this)
            juce::LookAndFeel::setDefaultLookAndFeel (nullptr);

        juce::Typeface::clearTypefaceCache();
    }

    juce::Typeface::Ptr getTypefaceForFont (const juce::Font& f) override
    {
        if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
            if (auto& typeface = faces[f.isBold() ? 2u : 0u]; typeface != nullptr)
                return typeface;

        return juce::LookAndFeel_V4::getTypefaceForFont (f);
    }

    static juce::Typeface::Ptr load (const char* data, int size)
    {
        return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    }

    std::array<juce::Typeface::Ptr, 4> faces;

    // The panels' faces, made once for each size (message thread only).
    std::map<std::tuple<int, int, int>, juce::Image> faceCache;

    static inline Shared* instance = nullptr;
};

Skin::FontScope::FontScope() = default;
Skin::FontScope::~FontScope() = default;

juce::Font Skin::font (float height, Weight weight)
{
    if (auto* s = FontScope::Shared::instance)
        if (auto& typeface = s->faces[(size_t) weight]; typeface != nullptr)
            return juce::Font (juce::FontOptions (typeface).withHeight (height));

    return juce::Font (juce::FontOptions (height, weight >= Weight::bold ? juce::Font::bold : juce::Font::plain));
}

//==============================================================================
namespace
{
    using juce::Colour;
    namespace Colours = juce::Colours;
    using juce::ColourGradient;
    using juce::Point;
    using juce::Rectangle;

    constexpr float pi = juce::MathConstants<float>::pi;
    constexpr float twoPi = juce::MathConstants<float>::twoPi;

    // Value noise: smooth random values on a grid, for the uneven wear of the metal.
    inline float hash (int x, int y, int seed)
    {
        auto h = (juce::uint32) x * 374761393u + (juce::uint32) y * 668265263u + (juce::uint32) seed * 2246822519u;
        h = (h ^ (h >> 13)) * 1274126177u;
        h ^= h >> 16;
        return (float) (h & 0xffffffu) / 16777216.0f;
    }

    float valueNoise (float x, float y, int seed)
    {
        const auto xf = std::floor (x), yf = std::floor (y);
        const int xi = (int) xf, yi = (int) yf;
        float fx = x - xf, fy = y - yf;
        fx = fx * fx * (3.0f - 2.0f * fx);
        fy = fy * fy * (3.0f - 2.0f * fy);
        const float a = hash (xi, yi, seed),     b = hash (xi + 1, yi, seed);
        const float c = hash (xi, yi + 1, seed), d = hash (xi + 1, yi + 1, seed);
        return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
    }

    float fbm (float x, float y, int seed)
    {
        return (valueNoise (x, y, seed) * 0.57f + valueNoise (x * 2.1f, y * 2.1f, seed + 31) * 0.29f
                 + valueNoise (x * 4.3f, y * 4.3f, seed + 77) * 0.14f) - 0.5f;
    }

    // The face of a panel: dark warm grey metal, brushed sideways, lit
    // unevenly from above, worn, a little copper along the sides.
    juce::Image makeFace (int w, int h, int seed)
    {
        w = juce::jmax (1, w);
        h = juce::jmax (1, h);
        juce::Image img (juce::Image::ARGB, w, h, false);
        juce::Random rnd ((juce::int64) seed * 7919 + 17);

        // Light: a sheen under the top edge and a few broad, soft patches
        struct Spot { float x, y, rx, ry, a; };
        std::array<Spot, 3> spots;

        for (auto& s : spots)
        {
            s.x  = (float) w * (0.1f + 0.8f * rnd.nextFloat());
            s.y  = juce::jmin (60.0f, (float) h * 0.3f) * rnd.nextFloat();
            s.rx = (float) w * (0.14f + 0.16f * rnd.nextFloat());
            s.ry = juce::jmin (120.0f, (float) h * 0.55f);
            s.a  = 0.10f + 0.16f * rnd.nextFloat();
        }

        // The slow parts (light, wear, patina) on a coarse grid, interpolated
        constexpr int cell = 6;
        const int gw = w / cell + 2, gh = h / cell + 2;
        std::vector<float> lum ((size_t) (gw * gh)), cop ((size_t) (gw * gh));

        for (int gy = 0; gy < gh; ++gy)
        {
            for (int gx = 0; gx < gw; ++gx)
            {
                const float x = (float) (gx * cell), y = (float) (gy * cell);
                float l = 0.0f;

                l += 0.20f * std::exp (-y / 26.0f);                                   // sheen under the top edge
                l -= 0.26f * std::exp (-((float) h - y) / 34.0f);                     // shadow along the bottom
                l -= 0.20f * (std::exp (-x / 70.0f) + std::exp (-((float) w - x) / 70.0f));   // darker ends

                for (auto& s : spots)
                {
                    const float dx = (x - s.x) / s.rx, dy = (y - s.y) / s.ry;
                    l += s.a * std::exp (-(dx * dx + dy * dy));
                }

                l += 0.16f * fbm (x / 120.0f, y / 70.0f, seed);                       // wear
                l += 0.10f * fbm (x / 380.0f, y / 260.0f, seed + 5);

                const float side = juce::jmin (x, (float) w - x);
                const float mid = std::sin (pi * juce::jlimit (0.0f, 1.0f, y / (float) h));
                const auto i = (size_t) (gy * gw + gx);
                lum[i] = l;
                cop[i] = std::exp (-side / 22.0f) * (0.45f + 0.55f * mid) * (0.7f + 0.6f * (fbm (x / 40.0f, y / 40.0f, seed + 9) + 0.5f));
            }
        }

        auto sample = [gw, &lum, &cop] (float x, float y, float& l, float& c)
        {
            const float fx = x / (float) cell, fy = y / (float) cell;
            const int ix = (int) fx, iy = (int) fy;
            const float tx = fx - (float) ix, ty = fy - (float) iy;
            const auto i0 = (size_t) (iy * gw + ix), i1 = i0 + (size_t) gw;
            l = (lum[i0] * (1 - tx) + lum[i0 + 1] * tx) * (1 - ty) + (lum[i1] * (1 - tx) + lum[i1 + 1] * tx) * ty;
            c = (cop[i0] * (1 - tx) + cop[i0 + 1] * tx) * (1 - ty) + (cop[i1] * (1 - tx) + cop[i1 + 1] * tx) * ty;
        };

        juce::Image::BitmapData data (img, juce::Image::BitmapData::writeOnly);
        std::vector<float> previous ((size_t) w, 0.0f);

        for (int y = 0; y < h; ++y)
        {
            float walk = 0.0f;
            const float rowShade = (rnd.nextFloat() - 0.5f) * 0.05f;

            for (int x = 0; x < w; ++x)
            {
                // brushing: long streaks along each row, a little shared with the row above
                walk = walk * 0.993f + (rnd.nextFloat() - 0.5f) * 0.075f;
                auto& p = previous[(size_t) x];
                p = p * 0.45f + walk * 0.55f;
                const float brush = p * 0.75f + rowShade + (rnd.nextFloat() - 0.5f) * 0.045f;

                float l, c;
                sample ((float) x, (float) y, l, c);
                const float k = 1.0f + brush + l;

                const float r = 47.0f * k + 15.0f * c;
                const float g = 45.0f * k + 6.0f * c;
                const float b = 42.5f * k - 1.0f * c;

                auto* px = reinterpret_cast<juce::PixelARGB*> (data.getPixelPointer (x, y));
                px->setARGB (255, (juce::uint8) juce::jlimit (0.0f, 255.0f, r),
                                  (juce::uint8) juce::jlimit (0.0f, 255.0f, g),
                                  (juce::uint8) juce::jlimit (0.0f, 255.0f, b));
            }
        }

        return img;
    }

    juce::Image faceFor (int w, int h, int seed)
    {
        auto* shared = Skin::FontScope::Shared::instance;

        if (shared == nullptr)
            return makeFace (w, h, seed);

        auto& cache = shared->faceCache;
        const auto key = std::make_tuple (w, h, seed);

        if (auto it = cache.find (key); it != cache.end())
            return it->second;

        if (cache.size() > 16)
            cache.clear();

        return cache[key] = makeFace (w, h, seed);
    }

    void softShadow (juce::Graphics& g, Rectangle<float> r, float radius, float spread, float alpha, float dy)
    {
        for (int i = 5; i >= 1; --i)
        {
            const float k = (float) i / 5.0f;
            g.setColour (Colours::black.withAlpha (alpha * (1.0f - k) * 0.4f));
            g.fillRoundedRectangle (r.translated (0.0f, dy).expanded (spread * k), radius + spread * k);
        }
    }

    // A ring whose brightness follows the angle around the centre (light from
    // the top left): convex rings are lit on their upper left, bevels going
    // down into a hole on their lower right.
    void litRing (juce::Graphics& g, Point<float> c, float r0, float r1, Colour dark, Colour light,
                  float lightAngle, float sharpness, int steps = 96)
    {
        for (int i = 0; i < steps; ++i)
        {
            const float a0 = (float) i / (float) steps * twoPi;
            const float a1 = (float) (i + 1) / (float) steps * twoPi + 0.012f;
            const float k = std::pow (0.5f + 0.5f * std::cos (0.5f * (a0 + a1) - lightAngle), sharpness);
            juce::Path seg;
            seg.addPieSegment (c.x - r1, c.y - r1, 2 * r1, 2 * r1, a0, a1, r0 / r1);
            g.setColour (dark.interpolatedWith (light, k));
            g.fillPath (seg);
        }
    }

    // Spun metal: bright and dark sectors that turn with the light (two
    // opposite highlights), fine concentric rings.
    void spunMetal (juce::Graphics& g, Point<float> c, float r, Colour dark, Colour light, float angleOffset)
    {
        constexpr int steps = 120;

        for (int i = 0; i < steps; ++i)
        {
            const float a0 = (float) i / (float) steps * twoPi;
            const float a1 = (float) (i + 1) / (float) steps * twoPi + 0.012f;
            const float mid = 0.5f * (a0 + a1) + angleOffset;
            const float k = 0.62f * std::pow (std::abs (std::cos (mid - 0.75f)), 3.5f)
                          + 0.38f * std::pow (std::abs (std::cos (mid + 0.55f)), 8.0f) + 0.08f;
            juce::Path seg;
            seg.addPieSegment (c.x - r, c.y - r, 2 * r, 2 * r, a0, a1, 0.0f);
            g.setColour (dark.interpolatedWith (light, juce::jlimit (0.0f, 1.0f, k)));
            g.fillPath (seg);
        }

        for (float rr = 1.6f; rr < r; rr += 1.25f)
        {
            g.setColour ((((int) (rr * 5.0f)) % 3 == 0 ? Colours::white : Colours::black).withAlpha (0.045f));
            g.drawEllipse (c.x - rr, c.y - rr, 2 * rr, 2 * rr, 0.5f);
        }
    }
}

//==============================================================================
void Skin::paintPanel (juce::Graphics& g, juce::Rectangle<int> bounds, int seed, Screws screws)
{
    const auto body = bounds.toFloat().reduced (1.0f);

    if (body.getWidth() < 30.0f || body.getHeight() < 20.0f)
        return;

    const float radius = 12.0f;
    const float top = body.getY(), bottom = body.getBottom(), height = body.getHeight();
    auto at = [height] (float px) { return (double) juce::jlimit (0.0f, 1.0f, px / height); };

    // Shoulder: dark, warmer and lighter along the top
    {
        ColourGradient shoulder (Colour (0xff4a3d32), 0, top, Colour (0xff1a1816), 0, bottom, false);
        shoulder.addColour (at (3.0f), Colour (0xff2c2723));
        shoulder.addColour (at (height - 4.0f), Colour (0xff24201d));
        g.setGradientFill (shoulder);
        g.fillRoundedRectangle (body, radius);
    }

    // The polished rim, close to the top and bottom edges, the shoulders
    // showing at the sides: silver along the top, copper down the sides,
    // lighter again along the bottom. A groove around it.
    const float sideIn = 7.5f, topIn = 3.2f, bottomIn = 3.8f, rimRadius = 9.0f;
    const Rectangle<float> rim (body.getX() + sideIn, top + topIn, body.getWidth() - 2.0f * sideIn, height - topIn - bottomIn);

    g.setColour (Colour (0xff0b0908));
    g.drawRoundedRectangle (rim.expanded (1.3f), rimRadius + 1.3f, 1.2f);

    {
        ColourGradient polish (Colour (0xfff2ece4), 0, rim.getY() - 1.0f, Colour (0xffc2b8ae), 0, rim.getBottom() + 1.0f, false);
        polish.addColour (at (9.0f), Colour (0xffb09482));
        polish.addColour (at (26.0f), Colour (0xff9a7c66));
        polish.addColour (juce::jmax (at (27.0f), at (height - 26.0f)), Colour (0xff846c5a));
        polish.addColour (juce::jmax (at (28.0f), at (height - 8.0f)), Colour (0xff9a8a7e));
        g.setGradientFill (polish);
        g.drawRoundedRectangle (rim, rimRadius, 1.8f);
    }

    // a polished chamfer under the top of the rim, catching the light
    {
        const Rectangle<float> chamfer (rim.getX() + rimRadius * 0.6f, rim.getY() + 0.9f, rim.getWidth() - rimRadius * 1.2f, 5.0f);
        ColourGradient band (Colour (0xb0c4b6a8), 0, chamfer.getY(), Colour (0x00574d45), 0, chamfer.getBottom(), false);
        band.addColour (0.45, Colour (0x70a09284));
        g.setGradientFill (band);
        g.fillRect (chamfer);
    }

    // The face
    const auto faceArea = rim.reduced (2.0f).withTrimmedTop (3.0f);
    const float faceRadius = rimRadius - 2.0f;
    {
        juce::Graphics::ScopedSaveState state (g);
        juce::Path shape;
        shape.addRoundedRectangle (faceArea, faceRadius);
        g.reduceClipRegion (shape);

        const auto img = faceFor ((int) std::ceil (faceArea.getWidth()), (int) std::ceil (faceArea.getHeight()), seed);
        g.setOpacity (1.0f);
        g.drawImageAt (img, (int) faceArea.getX(), (int) faceArea.getY());

        // inner shadow under the rim, along the left edge
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.4f), 0, faceArea.getY(),
                                           Colours::black.withAlpha (0.0f), 0, faceArea.getY() + 4.0f, false));
        g.fillRect (faceArea.withHeight (4.0f));
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.35f), faceArea.getX(), 0,
                                           Colours::black.withAlpha (0.0f), faceArea.getX() + 3.0f, 0, false));
        g.fillRect (faceArea.withWidth (3.0f));
    }

    g.setColour (Colour (0xff0a0807));
    g.drawRoundedRectangle (faceArea.expanded (0.4f), faceRadius + 0.4f, 1.1f);

    if (screws != Screws::none && body.getHeight() > 60.0f)
    {
        const float r = 8.6f, inX = 21.0f, inTop = 15.5f, inBottom = 14.5f;
        paintScrew (g, { body.getX() + inX, top + inTop }, r, 0.10f);
        paintScrew (g, { body.getRight() - inX, top + inTop }, r, 0.32f);

        if (screws == Screws::all)
        {
            paintScrew (g, { body.getX() + inX, bottom - inBottom }, r, 0.22f);
            paintScrew (g, { body.getRight() - inX, bottom - inBottom }, r, 0.04f);
        }
    }
}

void Skin::paintTray (juce::Graphics& g, juce::Rectangle<int> bounds)
{
    const auto b = bounds.toFloat().reduced (1.0f);
    const float radius = 9.0f;

    g.setColour (Colour (0xff070605));
    g.fillRoundedRectangle (b, radius);

    const auto t = b.reduced (1.5f);

    // Moulded bronze: brighter left of the middle, dark at the right end
    {
        ColourGradient across (Colour (0xff3d3129), t.getX(), 0, Colour (0xff2b2521), t.getRight(), 0, false);
        across.addColour (0.03, Colour (0xff5a4739));
        across.addColour (0.22, Colour (0xff806858));
        across.addColour (0.45, Colour (0xff917a69));
        across.addColour (0.62, Colour (0xff8d7564));
        across.addColour (0.80, Colour (0xff6a5749));
        across.addColour (0.95, Colour (0xff3b322c));
        g.setGradientFill (across);
        g.fillRoundedRectangle (t, radius - 1.0f);
    }

    // rounded: light at the top, shadow at the bottom
    {
        ColourGradient down (Colours::white.withAlpha (0.16f), 0, t.getY(), Colours::black.withAlpha (0.42f), 0, t.getBottom(), false);
        down.addColour (0.35, Colours::white.withAlpha (0.02f));
        g.setGradientFill (down);
        g.fillRoundedRectangle (t, radius - 1.0f);
    }

    // polished, rounded top edge, and a fine light line along the bottom
    {
        ColourGradient edge (Colour (0x90e8cfb4), t.getX(), 0, Colour (0x40d8c0a8), t.getRight(), 0, false);
        edge.addColour (0.4, Colour (0xfffbe6cc));
        g.setGradientFill (edge);
        g.drawLine (t.getX() + 6.0f, t.getY() + 1.3f, t.getRight() - 6.0f, t.getY() + 1.3f, 2.0f);
        ColourGradient sheen (Colour (0x60f8e4cc), 0, t.getY() + 2.0f, Colour (0x00f8e4cc), 0, t.getY() + 7.0f, false);
        g.setGradientFill (sheen);
        g.fillRect (t.getX() + 4.0f, t.getY() + 2.0f, t.getWidth() - 8.0f, 5.0f);
        g.setColour (Colour (0x55c8b4a0));
        g.drawLine (t.getX() + 8.0f, t.getBottom() - 1.0f, t.getRight() - 8.0f, t.getBottom() - 1.0f, 1.0f);
    }

    // fine brushing
    {
        juce::Random rnd (3);
        for (float y = t.getY() + 4.0f; y < t.getBottom() - 2.0f; y += 1.0f)
        {
            g.setColour ((rnd.nextBool() ? Colours::white : Colours::black).withAlpha (0.03f + 0.03f * rnd.nextFloat()));
            g.fillRect (t.getX() + 4.0f, y, t.getWidth() - 8.0f, 1.0f);
        }
    }
}

void Skin::paintInset (juce::Graphics& g, juce::Rectangle<float> r, float radius, bool openRight)
{
    // The frame as a path: a closed rounded rectangle, or open on the right
    // (top and bottom lines ending in round caps).
    auto frame = [&] (juce::Rectangle<float> f, float rad)
    {
        juce::Path p;

        if (! openRight)
        {
            p.addRoundedRectangle (f, rad);
            return p;
        }

        rad = juce::jmin (rad, f.getHeight() * 0.5f);
        p.startNewSubPath (f.getRight(), f.getY());
        p.lineTo (f.getX() + rad, f.getY());
        p.quadraticTo (f.getX(), f.getY(), f.getX(), f.getY() + rad);
        p.lineTo (f.getX(), f.getBottom() - rad);
        p.quadraticTo (f.getX(), f.getBottom(), f.getX() + rad, f.getBottom());
        p.lineTo (f.getRight(), f.getBottom());
        return p;
    };

    auto stroke = [&] (juce::Rectangle<float> f, float rad, float width)
    {
        g.strokePath (frame (f, rad), juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };

    // slightly lighter inside, as a separate plate (fading out on the open side)
    if (openRight)
    {
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.035f), r.getRight() - 40.0f, 0,
                                           Colours::white.withAlpha (0.0f), r.getRight(), 0, false));
        g.fillPath (frame (r, radius));
    }
    else
    {
        g.setColour (Colours::white.withAlpha (0.035f));
        g.fillRoundedRectangle (r, radius);
    }

    // dark line, thin light frame, dark line
    g.setColour (Colours::black.withAlpha (0.75f));
    stroke (r.expanded (1.6f), radius + 1.6f, 1.0f);

    ColourGradient light (Colour (0xffa6a19a), 0, r.getY(), Colour (0xffb0aaa4), 0, r.getBottom(), false);
    light.addColour (0.15, Colour (0xff776a62));
    light.addColour (0.85, Colour (0xff6a5d55));
    g.setGradientFill (light);
    stroke (r, radius, 1.6f);

    g.setColour (Colours::black.withAlpha (0.8f));
    stroke (r.reduced (1.6f), radius - 1.6f, 1.2f);
    g.setColour (Colours::black.withAlpha (0.25f));
    stroke (r.reduced (2.8f), radius - 2.8f, 1.2f);
}

void Skin::paintScrew (juce::Graphics& g, juce::Point<float> c, float r, float angle)
{
    // countersink shadow
    g.setColour (Colours::black.withAlpha (0.7f));
    g.fillEllipse (c.x - r - 1.6f, c.y - r - 1.2f, 2 * r + 3.2f, 2 * r + 3.4f);
    g.setColour (Colour (0x30d8c8b8));
    g.drawEllipse (c.x - r - 1.2f, c.y - r - 0.6f, 2 * r + 2.4f, 2 * r + 2.6f, 0.6f);

    // domed head: taupe silver, light from the top left
    ColourGradient dome (Colour (0xfff4ece2), c.x - r * 0.45f, c.y - r * 0.55f, Colour (0xff4a4038), c.x + r * 0.7f, c.y + r * 0.9f, true);
    dome.addColour (0.45, Colour (0xffb2a494));
    g.setGradientFill (dome);
    g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
    g.setColour (Colour (0xff221c17).withAlpha (0.85f));
    g.drawEllipse (c.x - r + 0.3f, c.y - r + 0.3f, 2 * r - 0.6f, 2 * r - 0.6f, 0.8f);

    // Phillips recess: dark cross, lit on its lower edges
    const auto t = juce::AffineTransform::rotation (angle, c.x, c.y);
    juce::Path cross;
    const float len = r * 0.64f, wid = r * 0.30f;
    cross.addRoundedRectangle (c.x - len, c.y - wid * 0.5f, 2 * len, wid, wid * 0.4f);
    cross.addRoundedRectangle (c.x - wid * 0.5f, c.y - len, wid, 2 * len, wid * 0.4f);
    cross.addEllipse (c.x - r * 0.26f, c.y - r * 0.26f, r * 0.52f, r * 0.52f);
    cross.setUsingNonZeroWinding (true);
    g.setColour (Colour (0x70f0e6da));
    g.fillPath (cross, t.translated (0.4f, 0.7f));
    g.setColour (Colour (0xff120e0b));
    g.fillPath (cross, t);

    // a glint
    g.setColour (Colours::white.withAlpha (0.45f));
    g.fillEllipse (c.x - r * 0.62f, c.y - r * 0.66f, r * 0.42f, r * 0.3f);
}

void Skin::paintJack (juce::Graphics& g, juce::Point<float> c, float R)
{
    const float light = -0.8f;   // top left (angles from 12 o'clock, clockwise)

    // shadow and the black gap around the socket
    for (int i = 4; i >= 1; --i)
    {
        const float e = (float) i;
        g.setColour (Colours::black.withAlpha (0.10f));
        g.fillEllipse (c.x - R - e + 0.5f, c.y - R - e + 1.5f, 2 * (R + e), 2 * (R + e));
    }

    g.setColour (Colour (0xff060504));
    g.fillEllipse (c.x - R, c.y - R, 2 * R, 2 * R);

    // convex champagne ring, polished: bright on the upper left and, less,
    // on the lower right, darker across
    const float ringOut = R - 1.3f, ringIn = R * 0.64f;
    litRing (g, c, ringIn, ringOut, Colour (0xff3e342c), Colour (0xffe2d2bc), light, 1.6f);
    litRing (g, c, ringIn, ringOut, Colour (0x00000000), Colour (0x58f6eadc), light + pi, 7.0f);

    const float mid = 0.5f * (ringIn + ringOut);
    g.setColour (Colour (0x38fff8ee));
    g.drawEllipse (c.x - mid, c.y - mid, 2 * mid, 2 * mid, 1.4f);
    {
        juce::Path glint;
        glint.addCentredArc (c.x, c.y, mid + 0.6f, mid + 0.6f, 0.0f, light - 0.7f, light + 0.5f, true);
        g.setColour (Colour (0xb0fffcf6));
        g.strokePath (glint, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour (Colours::black.withAlpha (0.5f));
    g.drawEllipse (c.x - ringOut, c.y - ringOut, 2 * ringOut, 2 * ringOut, 0.9f);
    g.setColour (Colours::black.withAlpha (0.75f));
    g.drawEllipse (c.x - ringIn, c.y - ringIn, 2 * ringIn, 2 * ringIn, 1.1f);

    // inner metal ring going down into the hole: lit on the lower right
    const float holeR = R * 0.45f;
    litRing (g, c, holeR, ringIn - 0.6f, Colour (0xff2e2620), Colour (0xffc4b098), light + pi, 1.4f);

    // the hole: black, the contact's copper glint at the bottom
    g.setGradientFill (ColourGradient (Colour (0xff000000), c.x, c.y - holeR * 0.4f, Colour (0xff262220), c.x, c.y + holeR, false));
    g.fillEllipse (c.x - holeR, c.y - holeR, 2 * holeR, 2 * holeR);
    g.setColour (Colour (0xff000000));
    g.fillEllipse (c.x - holeR * 0.8f, c.y - holeR * 0.92f, holeR * 1.6f, holeR * 1.55f);
    g.setGradientFill (ColourGradient (Colour (0xd0c8884c), c.x, c.y + holeR * 0.45f, Colour (0x00c8884c), c.x + holeR * 0.55f, c.y + holeR * 0.45f, true));
    g.fillEllipse (c.x - holeR * 0.5f, c.y + holeR * 0.2f, holeR * 1.0f, holeR * 0.5f);
}

void Skin::paintKnob (juce::Graphics& g, juce::Point<float> c, float capR, float angle, KnobStyle style)
{
    const bool mixer = style == KnobStyle::mixer;
    const float skirtR = capR * (mixer ? 1.28f : 1.17f);

    // scale: 11 ivory ticks from -135 to +135 degrees
    for (int i = 0; i <= 10; ++i)
    {
        const float a = juce::jmap ((float) i, 0.0f, 10.0f, -2.36f, 2.36f);
        const float r0 = skirtR + (mixer ? 3.0f : 3.8f);
        const float r1 = r0 + (mixer ? 7.0f : 4.6f);
        const float s = std::sin (a), co = std::cos (a);
        g.setColour (Colours::black.withAlpha (0.8f));
        g.drawLine (c.x + s * r0, c.y - co * r0 + 0.9f, c.x + s * r1, c.y - co * r1 + 0.9f, mixer ? 2.9f : 2.6f);
        g.setColour (Colour (0xffeee6d8).withAlpha (0.97f));
        g.drawLine (c.x + s * r0, c.y - co * r0, c.x + s * r1, c.y - co * r1, mixer ? 2.2f : 2.0f);
    }

    // drop shadow
    for (int i = 6; i >= 1; --i)
    {
        const float e = (float) i * 0.8f;
        g.setColour (Colours::black.withAlpha (0.09f));
        g.fillEllipse (c.x - skirtR - e + 1.0f, c.y - skirtR - e + 3.0f, 2 * (skirtR + e), 2 * (skirtR + e));
    }

    // the skirt's side, seen from above at the bottom
    g.setColour (Colour (0xff030303));
    g.fillEllipse (c.x - skirtR, c.y - skirtR + 2.2f, 2 * skirtR, 2 * skirtR);

    // black knurled skirt: fine teeth, lit at the top left
    g.setColour (Colour (0xff0d0c0b));
    g.fillEllipse (c.x - skirtR, c.y - skirtR, 2 * skirtR, 2 * skirtR);

    const int teeth = mixer ? 44 : 40;
    for (int i = 0; i < teeth; ++i)
    {
        const float a0 = (float) i / (float) teeth * twoPi;
        const float a1 = a0 + twoPi / (float) teeth * 0.42f;
        const float lit = 0.5f + 0.5f * std::cos (0.5f * (a0 + a1) + 0.8f);
        juce::Path tooth;
        tooth.addPieSegment (c.x - skirtR, c.y - skirtR, 2 * skirtR, 2 * skirtR, a0, a1, (capR + 0.5f) / skirtR);
        g.setColour (mixer ? Colour (0xff2a2826).interpolatedWith (Colour (0xffc4beb4), 0.3f + 0.55f * lit)
                           : Colour (0xff1e1d1b).interpolatedWith (Colour (0xff9a958c), lit * lit * 0.75f));
        g.fillPath (tooth);
    }

    g.setColour (Colours::white.withAlpha (0.12f));
    g.drawEllipse (c.x - skirtR + 0.5f, c.y - skirtR + 0.5f, 2 * skirtR - 1.0f, 2 * skirtR - 1.0f, 0.8f);

    // thin copper rim of the cap, darker at the bottom
    {
        const float rr = capR + 1.2f;
        ColourGradient rim (Colour (0xfff8eedc), c.x, c.y - rr, Colour (0xff5a321a), c.x, c.y + rr, false);
        rim.addColour (0.6, Colour (0xff9a7454));
        g.setGradientFill (rim);
        g.fillEllipse (c.x - rr, c.y - rr, 2 * rr, 2 * rr);
    }

    // spun aluminium cap, warm, with the bright and dark sectors of turned metal
    spunMetal (g, c, capR, Colour (0xff5a4c40), Colour (0xfffaf2e4), 0.0f);

    g.setGradientFill (ColourGradient (Colour (0x24000000), c.x, c.y - capR, Colour (0x10fff8ee), c.x, c.y + capR, false));
    g.fillEllipse (c.x - capR, c.y - capR, 2 * capR, 2 * capR);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.drawEllipse (c.x - capR, c.y - capR, 2 * capR, 2 * capR, 0.7f);
    {
        juce::Path chamfer;
        chamfer.addCentredArc (c.x, c.y, capR - 0.7f, capR - 0.7f, 0.0f, -2.3f, 0.6f, true);
        g.setColour (Colour (0xa0fffaf0));
        g.strokePath (chamfer, juce::PathStrokeType (1.0f));
    }

    // pointer
    const float s = std::sin (angle), co = std::cos (angle);

    if (mixer)
    {
        // a light slot with dark edges
        const juce::Line<float> slot (c.x + s * capR * 0.36f, c.y - co * capR * 0.36f, c.x + s * capR * 0.9f, c.y - co * capR * 0.9f);
        g.setColour (Colours::black.withAlpha (0.8f));
        g.drawLine (slot, 4.4f);
        g.setColour (Colour (0xfffbf6ec));
        g.drawLine (slot.withShortenedStart (0.6f).withShortenedEnd (0.6f), 2.2f);
    }
    else
    {
        // a small engraved notch near the edge
        const juce::Line<float> notch (c.x + s * capR * 0.6f, c.y - co * capR * 0.6f, c.x + s * capR * 0.93f, c.y - co * capR * 0.93f);
        g.setColour (Colour (0xff17110d));
        g.drawLine (notch, 2.2f);
        g.setColour (Colours::white.withAlpha (0.4f));
        g.drawLine (notch.getStartX() + co * 1.0f, notch.getStartY() + s * 1.0f, notch.getEndX() + co * 1.0f, notch.getEndY() + s * 1.0f, 0.6f);
    }
}

//==============================================================================
void Skin::paintLcdBezel (juce::Graphics& g, juce::Rectangle<float> glass, float radius, bool onPlate)
{
    if (onPlate)
    {
        // Sunk in the champagne plate: the chamfer of the opening catches the
        // light all around, a black frame with a bronze bevel inside it.
        const auto outer = glass.expanded (7.5f).withTrimmedTop (-0.5f);
        g.setColour (Colour (0xfff8ead2));
        g.drawRoundedRectangle (outer.expanded (0.9f), radius + 2.5f, 1.8f);
        g.setColour (Colour (0xff070503));
        g.fillRoundedRectangle (outer, radius + 2.0f);

        ColourGradient bevel (Colour (0xff5c4a22), 0, outer.getY(), Colour (0xff9a8f40), 0, outer.getBottom(), false);
        bevel.addColour (0.5, Colour (0xff4a3c1c));
        g.setGradientFill (bevel);
        g.drawRoundedRectangle (glass.expanded (3.6f), radius + 1.0f, 1.7f);
        return;
    }

    const auto outer = glass.expanded (7.0f);

    // thin taupe rim around a deep black frame, a gold line along the bottom inner edge
    softShadow (g, outer, radius + 4.0f, 3.0f, 0.8f, 1.5f);
    g.setGradientFill (ColourGradient (Colour (0xff6c6158), 0, outer.getY(), Colour (0xff8a7c6e), 0, outer.getBottom(), false));
    g.fillRoundedRectangle (outer, radius + 4.0f);
    g.setGradientFill (ColourGradient (Colour (0xff050504), 0, outer.getY(), Colour (0xff1a1815), 0, outer.getBottom(), false));
    g.fillRoundedRectangle (outer.reduced (1.2f), radius + 3.0f);

    g.setColour (Colours::black);
    g.fillRoundedRectangle (glass.expanded (2.0f), radius);
    g.setGradientFill (ColourGradient (Colour (0x00c8a060), glass.getX(), 0, Colour (0x00c8a060), glass.getRight(), 0, false));
    ColourGradient gold (Colour (0x00d8b070), glass.getX(), 0, Colour (0x00d8b070), glass.getRight(), 0, false);
    gold.addColour (0.2, Colour (0xb0d8b070));
    gold.addColour (0.8, Colour (0xb0d8b070));
    g.setGradientFill (gold);
    g.drawLine (glass.getX() + radius, glass.getBottom() + 2.6f, glass.getRight() - radius, glass.getBottom() + 2.6f, 0.9f);
}

void Skin::paintBacklight (juce::Graphics& g, juce::Rectangle<float> glass, bool withGrid)
{
    // Brightest in the middle, darker towards the left and right ends (the
    // lamps are behind the middle), a little darker along the top and bottom.
    {
        ColourGradient across (lcdCorner, glass.getX(), 0, lcdCorner, glass.getRight(), 0, false);
        across.addColour (0.08, Colour (0xff86a614));
        across.addColour (0.28, lcdSide);
        across.addColour (0.5,  lcdCentre);
        across.addColour (0.72, lcdSide);
        across.addColour (0.92, Colour (0xff86a614));
        g.setGradientFill (across);
        g.fillRect (glass);
    }

    // a soft glow over the middle
    {
        ColourGradient glow (Colour (0x38fbff9a), glass.getCentreX(), glass.getCentreY(), Colour (0x00fbff9a),
                             glass.getCentreX() + glass.getWidth() * 0.32f, glass.getCentreY(), true);
        const auto fill = juce::FillType (glow).transformed (juce::AffineTransform::scale (1.0f, juce::jmax (0.25f, glass.getHeight() / glass.getWidth()) * 1.6f,
                                                                                            glass.getCentreX(), glass.getCentreY()));
        g.setFillType (fill);
        g.fillRect (glass);
    }

    const float depth = juce::jmin (12.0f, glass.getHeight() * 0.12f);
    g.setGradientFill (ColourGradient (Colour (0x50304000), 0, glass.getY(), Colour (0x00304000), 0, glass.getY() + depth, false));
    g.fillRect (glass.withHeight (depth));
    g.setGradientFill (ColourGradient (Colour (0x40304000), 0, glass.getBottom(), Colour (0x00304000), 0, glass.getBottom() - depth, false));
    g.fillRect (glass.withTop (glass.getBottom() - depth));

    if (withGrid)
    {
        // faint dot-matrix grid
        g.setColour (lcdInk.withAlpha (0.04f));

        for (float y = glass.getY() + 1.0f; y < glass.getBottom(); y += 3.0f)
            g.fillRect (glass.getX(), y, glass.getWidth(), 0.6f);
        for (float x = glass.getX() + 1.0f; x < glass.getRight(); x += 3.0f)
            g.fillRect (x, glass.getY(), 0.6f, glass.getHeight());
    }
}

void Skin::paintGlass (juce::Graphics& g, juce::Rectangle<float> glass)
{
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.38f), 0, glass.getY(),
                                       Colours::black.withAlpha (0.0f), 0, glass.getY() + 9.0f, false));
    g.fillRect (glass.withHeight (9.0f));
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.25f), glass.getX(), 0,
                                       Colours::black.withAlpha (0.0f), glass.getX() + 6.0f, 0, false));
    g.fillRect (glass.withWidth (6.0f));

    juce::Path reflection;
    reflection.startNewSubPath (glass.getX(), glass.getY());
    reflection.lineTo (glass.getX() + glass.getWidth() * 0.55f, glass.getY());
    reflection.lineTo (glass.getX() + glass.getWidth() * 0.35f, glass.getBottom());
    reflection.lineTo (glass.getX(), glass.getBottom());
    reflection.closeSubPath();
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.07f), glass.getX(), glass.getY(),
                                       Colours::white.withAlpha (0.0f), glass.getCentreX(), glass.getBottom(), false));
    g.fillPath (reflection);
}

//==============================================================================
void Skin::paintPrint (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r,
                       juce::Justification j, juce::Colour colour, float shadowAlpha)
{
    g.setColour (Colours::black.withAlpha (shadowAlpha));
    g.drawText (text, r.translated (0.0f, 1.0f), j, false);
    g.setColour (colour);
    g.drawText (text, r, j, false);
}

void Skin::paintTitle (juce::Graphics& g, const juce::String& title, juce::Point<float> baseline, float capHeight)
{
    juce::GlyphArrangement ga;
    const auto f = font (capHeight / 0.52f, Weight::extraBold).withExtraKerningFactor (0.025f);
    ga.addLineOfText (f, title, baseline.x, baseline.y);
    juce::Path p;
    ga.createPath (p);

    // heavy letters: the outline thickens them a little
    const juce::PathStrokeType thicken (capHeight * 0.045f, juce::PathStrokeType::mitered);
    g.setColour (Colours::black.withAlpha (0.9f));
    g.fillPath (p, juce::AffineTransform::translation (0.6f, 1.7f));
    g.strokePath (p, thicken, juce::AffineTransform::translation (0.6f, 1.7f));
    const auto b = p.getBounds();
    ColourGradient fill (Colour (0xfff8f2e8), 0, b.getY(), Colour (0xff9a7c60), 0, b.getBottom(), false);
    fill.addColour (0.45, Colour (0xffdfd2c0));
    g.setGradientFill (fill);
    g.fillPath (p);
    g.strokePath (p, thicken);
}

void Skin::paintCircledSign (juce::Graphics& g, juce::Point<float> c, float r, bool plus, juce::Colour colour)
{
    for (int pass = 0; pass < 2; ++pass)
    {
        const float dy = pass == 0 ? 1.0f : 0.0f;
        g.setColour (pass == 0 ? Colours::black.withAlpha (0.8f) : colour);
        g.drawEllipse (c.x - r, c.y - r + dy, 2 * r, 2 * r, 1.1f);
        g.drawLine (c.x - r * 0.5f, c.y + dy, c.x + r * 0.5f, c.y + dy, 1.2f);

        if (plus)
            g.drawLine (c.x, c.y - r * 0.5f + dy, c.x, c.y + r * 0.5f + dy, 1.2f);
    }
}

void Skin::paintTriangle (juce::Graphics& g, juce::Point<float> c, float size, Direction d, juce::Colour colour, bool shadow)
{
    juce::Path t;
    const float h = size * 0.8f;
    t.addTriangle (c.x - size * 0.5f, c.y + h * 0.5f, c.x + size * 0.5f, c.y + h * 0.5f, c.x, c.y - h * 0.5f);   // up

    const float turn = d == Direction::up ? 0.0f : d == Direction::right ? 0.5f * pi : d == Direction::down ? pi : -0.5f * pi;
    t.applyTransform (juce::AffineTransform::rotation (turn, c.x, c.y));

    if (shadow)
    {
        g.setColour (Colours::black.withAlpha (0.7f));
        g.fillPath (t, juce::AffineTransform::translation (0.0f, 1.0f));
    }

    g.setColour (colour);
    g.fillPath (t);
}

//==============================================================================
void Skin::paintKey (juce::Graphics& g, juce::Rectangle<float> r, bool over, bool down, float radius)
{
    softShadow (g, r, radius, 4.0f, down ? 0.5f : 0.9f, down ? 1.0f : 2.5f);

    // thin black outline
    g.setColour (Colour (0xff020202));
    g.fillRoundedRectangle (r, radius);

    const auto body = r.reduced (1.0f);
    const float br = radius - 1.0f;

    // body: dark warm grey at the top to near black
    {
        Colour top (down ? 0xff181614 : (over ? 0xff34302d : 0xff2b2826));
        Colour bottom (down ? 0xff1d1b19 : 0xff0f0e0d);
        g.setGradientFill (ColourGradient (top, 0, body.getY(), bottom, 0, body.getBottom(), false));
        g.fillRoundedRectangle (body, br);
    }

    // light top edge (a bevel catching the light), fading down the sides
    {
        juce::Path edge;
        edge.addRoundedRectangle (body.reduced (0.6f), br - 0.6f);
        ColourGradient light (Colour (down ? 0x50b4aa9c : 0xd0aca294), 0, body.getY(), Colour (0x00aca294), 0, body.getY() + juce::jmin (12.0f, body.getHeight() * 0.6f), false);
        g.setGradientFill (light);
        g.strokePath (edge, juce::PathStrokeType (1.3f));
    }

    // the lower lip, a fine lighter line
    g.setColour (Colour (down ? 0x18ffffff : 0x26ffffff));
    g.drawLine (body.getX() + br, body.getBottom() - 1.4f, body.getRight() - br, body.getBottom() - 1.4f, 1.0f);

    // soft gloss over the upper part
    if (! down)
    {
        auto gloss = body.reduced (2.0f, 1.5f).withHeight (body.getHeight() * 0.42f);
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.10f), 0, gloss.getY(),
                                           Colours::white.withAlpha (0.0f), 0, gloss.getBottom(), false));
        g.fillRoundedRectangle (gloss, br - 1.0f);
    }
}

void Skin::paintLed (juce::Graphics& g, juce::Point<float> c, float r, bool lit)
{
    g.setColour (Colours::black.withAlpha (0.85f));
    g.fillEllipse (c.x - r - 1.2f, c.y - r - 1.2f, 2 * r + 2.4f, 2 * r + 2.4f);

    if (lit)
    {
        g.setGradientFill (ColourGradient (Colour (0x90c8e830), c.x, c.y, Colour (0x00a0c020), c.x + r * 3.2f, c.y, true));
        g.fillEllipse (c.x - r * 3.2f, c.y - r * 3.2f, r * 6.4f, r * 6.4f);
        g.setGradientFill (ColourGradient (Colour (0xfffcffd0), c.x - r * 0.25f, c.y - r * 0.35f, Colour (0xffa8c418), c.x, c.y + r, true));
    }
    else
    {
        g.setGradientFill (ColourGradient (Colour (0xff4a5228), c.x - r * 0.25f, c.y - r * 0.35f, Colour (0xff1a1e0c), c.x, c.y + r, true));
    }

    g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
    g.setColour (Colours::white.withAlpha (lit ? 0.75f : 0.18f));
    g.fillEllipse (c.x - r * 0.5f, c.y - r * 0.62f, r * 0.62f, r * 0.45f);
}

void Skin::paintValueBox (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (Colour (0xff070707));
    g.fillRoundedRectangle (r, 2.0f);
    g.setGradientFill (ColourGradient (Colour (0xff5e5852), 0, r.getY(), Colour (0xff8a827a), 0, r.getBottom(), false));
    g.drawRoundedRectangle (r.reduced (0.5f), 2.0f, 1.0f);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.drawLine (r.getX() + 2.0f, r.getY() + 1.5f, r.getRight() - 2.0f, r.getY() + 1.5f, 1.0f);
}

void Skin::paintSlot (juce::Graphics& g, juce::Rectangle<float> slot, bool horizontal)
{
    const float rr = juce::jmin (slot.getWidth(), slot.getHeight()) * 0.5f;
    g.setColour (Colour (0xff010101));
    g.fillRoundedRectangle (slot.expanded (1.0f), rr + 1.0f);
    g.setGradientFill (horizontal ? ColourGradient (Colour (0xff050505), 0, slot.getY(), Colour (0xff1c1a18), 0, slot.getBottom(), false)
                                  : ColourGradient (Colour (0xff050505), slot.getX(), 0, Colour (0xff1c1a18), slot.getRight(), 0, false));
    g.fillRoundedRectangle (slot, rr);
    g.setColour (Colours::white.withAlpha (0.09f));
    g.drawRoundedRectangle (slot.expanded (1.6f).translated (0.0f, 0.6f), rr + 1.6f, 0.7f);
}

void Skin::paintLitTrack (juce::Graphics& g, juce::Rectangle<float> lit, bool horizontal, juce::Colour colour)
{
    if (lit.getWidth() < 0.5f || lit.getHeight() < 0.5f)
        return;

    const float rr = juce::jmin (lit.getWidth(), lit.getHeight()) * 0.5f;
    g.setColour (colour.withAlpha (0.16f));
    g.fillRoundedRectangle (lit.expanded (3.5f), rr + 3.5f);
    g.setColour (colour.withAlpha (0.22f));
    g.fillRoundedRectangle (lit.expanded (1.6f), rr + 1.6f);
    g.setGradientFill (horizontal ? ColourGradient (colour.brighter (0.4f), 0, lit.getY(), colour.darker (0.08f), 0, lit.getBottom(), false)
                                  : ColourGradient (colour.brighter (0.4f), lit.getX(), 0, colour.darker (0.08f), lit.getRight(), 0, false));
    g.fillRoundedRectangle (lit, rr);
    g.setColour (Colour (0x90fbffd8));
    if (horizontal) g.drawLine (lit.getX() + rr, lit.getY() + lit.getHeight() * 0.35f, lit.getRight() - rr, lit.getY() + lit.getHeight() * 0.35f, 0.8f);
    else            g.drawLine (lit.getX() + lit.getWidth() * 0.35f, lit.getY() + rr, lit.getX() + lit.getWidth() * 0.35f, lit.getBottom() - rr, 0.8f);
}

void Skin::paintBall (juce::Graphics& g, juce::Point<float> c, float r)
{
    g.setColour (Colours::black.withAlpha (0.55f));
    g.fillEllipse (c.x - r + 0.5f, c.y - r + 2.0f, 2 * r, 2 * r);
    g.setColour (Colours::black.withAlpha (0.25f));
    g.fillEllipse (c.x - r - 0.5f, c.y - r + 2.5f, 2 * r + 1.0f, 2 * r + 1.5f);

    ColourGradient pearl (Colour (0xfffbf8f2), c.x - r * 0.35f, c.y - r * 0.45f, Colour (0xff6a6058), c.x + r * 0.55f, c.y + r * 1.05f, true);
    pearl.addColour (0.45, Colour (0xffc9bdb2));
    g.setGradientFill (pearl);
    g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
    g.setColour (Colours::black.withAlpha (0.6f));
    g.drawEllipse (c.x - r, c.y - r, 2 * r, 2 * r, 0.7f);
    g.setColour (Colours::white.withAlpha (0.7f));
    g.fillEllipse (c.x - r * 0.55f, c.y - r * 0.62f, r * 0.55f, r * 0.4f);
}
