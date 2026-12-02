#include "MasterKeyboard.h"
#include "FrontPanel.h"
#include "Skin.h"

namespace
{
    bool isBlack (int note) noexcept
    {
        const int n = note % 12;
        return n == 1 || n == 3 || n == 6 || n == 8 || n == 10;
    }

    juce::String noteName (int n)   // Yamaha: C3 = 60
    {
        static const char* const names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return juce::String (names[n % 12]) + juce::String (n / 12 - 2);
    }

    const juce::Colour lcdGreen { Skin::lime };
}

//==============================================================================
// The keys themselves: ivory and ebony, lit in the LCD's green while they sound.
class MasterKeyboard::Keys : public juce::Component
{
public:
    explicit Keys (MasterKeyboard& o) : owner (o) {}

    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat();
        const float w = area.getWidth() / (float) numWhiteKeys;

        // shadow of the case under the keys, and the dark keybed between them
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (area.expanded (3.0f, 2.0f).translated (0.0f, 2.0f), 4.0f);
        g.setColour (juce::Colour (0xff20150c));
        g.fillRect (area);

        int white = 0;
        for (int note = owner.lowestNote; white < numWhiteKeys; ++note)
        {
            if (isBlack (note))
                continue;

            auto r = juce::Rectangle<float> (area.getX() + (float) white * w, area.getY(), w, area.getHeight()).reduced (0.75f, 0.0f);
            const bool on = owner.held[(size_t) note] || owner.externalHeld[(size_t) note] || owner.chordCount[(size_t) note] > 0;

            // warm ivory, a little darker towards the front, and a front lip
            g.setGradientFill (juce::ColourGradient (on ? lcdGreen.brighter (0.2f) : juce::Colour (0xfff3e8d4), 0, r.getY(),
                                                     on ? lcdGreen.darker (0.2f) : juce::Colour (0xffdcc5a0), 0, r.getBottom() - 8.0f, false));
            g.fillRoundedRectangle (r, 2.5f);

            auto lip = r.withTop (r.getBottom() - 8.0f);
            g.setGradientFill (juce::ColourGradient (juce::Colour (on ? 0x60000000 : 0x5a3a2410), 0, lip.getY(),
                                                     juce::Colour (on ? 0x10000000 : 0x10fff4e0), 0, lip.getBottom(), false));
            g.fillRect (lip.withTrimmedBottom (2.0f));
            g.setColour (on ? lcdGreen.brighter (0.3f) : juce::Colour (0xfff2e2c8));
            g.drawLine (lip.getX() + 1.0f, lip.getY() + 0.5f, lip.getRight() - 1.0f, lip.getY() + 0.5f, 1.0f);

            // shade under the black keys' edge, along the top
            g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.28f), 0, r.getY(),
                                                     juce::Colours::black.withAlpha (0.0f), 0, r.getY() + 10.0f, false));
            g.fillRect (r.withHeight (10.0f));

            if (note % 12 == 0)
            {
                g.setColour (juce::Colour (0xff2a2016));
                g.setFont (Skin::font (13.5f, Skin::Weight::extraBold));
                g.drawText (noteName (note), r.withTrimmedBottom (9.0f).removeFromBottom (16.0f).withTrimmedLeft (2.0f),
                            juce::Justification::centredLeft);
            }

            ++white;
        }

        white = 0;
        for (int note = owner.lowestNote; white < numWhiteKeys; ++note)
        {
            if (! isBlack (note))
            {
                ++white;
                continue;
            }

            const float bw = w * 0.6f;
            auto r = juce::Rectangle<float> (area.getX() + (float) white * w - bw * 0.5f, area.getY(), bw, area.getHeight() * 0.56f);
            const bool on = owner.held[(size_t) note] || owner.externalHeld[(size_t) note] || owner.chordCount[(size_t) note] > 0;

            // shadow on the white keys
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.fillRoundedRectangle (r.translated (1.6f, 1.6f), 2.5f);

            // glossy black body, its front face a little brown, lighter sides
            g.setColour (juce::Colour (0xff050404));
            g.fillRoundedRectangle (r, 2.5f);
            const auto top = r.reduced (1.6f, 0.0f).withTrimmedBottom (r.getHeight() * 0.14f);
            g.setGradientFill (juce::ColourGradient (on ? lcdGreen.darker (0.2f) : juce::Colour (0xff383533), 0, top.getY(),
                                                     on ? lcdGreen.darker (0.55f) : juce::Colour (0xff121110), 0, top.getBottom(), false));
            g.fillRoundedRectangle (top, 2.0f);
            const auto front = r.reduced (1.0f, 0.0f).withTop (top.getBottom());
            g.setGradientFill (juce::ColourGradient (on ? lcdGreen.darker (0.7f) : juce::Colour (0xff2a2016), 0, front.getY(),
                                                     juce::Colour (0xff0c0806), 0, front.getBottom(), false));
            g.fillRoundedRectangle (front.withTrimmedBottom (1.0f), 2.0f);
            g.setColour (juce::Colours::white.withAlpha (on ? 0.1f : 0.16f));
            g.drawLine (top.getX() + 1.5f, top.getY() + 2.0f, top.getX() + 1.5f, top.getBottom() - 3.0f, 1.0f);
            g.setColour (juce::Colour (0x40a09080));
            g.drawRoundedRectangle (r.reduced (0.5f), 2.5f, 0.8f);
        }
    }

    int noteAt (juce::Point<float> p) const
    {
        const auto area = getLocalBounds().toFloat();
        const float w = area.getWidth() / (float) numWhiteKeys;

        if (! area.contains (p))
            return -1;

        // black keys first: they sit on top
        if (p.y < area.getY() + area.getHeight() * 0.6f)
        {
            int white = 0;
            for (int note = owner.lowestNote; white < numWhiteKeys; ++note)
            {
                if (! isBlack (note)) { ++white; continue; }

                const float bw = w * 0.62f;
                const float x = area.getX() + (float) white * w - bw * 0.5f;
                if (p.x >= x && p.x < x + bw)
                    return note;
            }
        }

        const int index = juce::jlimit (0, numWhiteKeys - 1, (int) ((p.x - area.getX()) / w));
        int white = 0;
        for (int note = owner.lowestNote; note < 128; ++note)
        {
            if (isBlack (note))
                continue;
            if (white++ == index)
                return note;
        }
        return -1;
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int note = noteAt (e.position);
        if (note < 0)
            return;

        if (owner.holdButton.getToggleState())
        {
            // HOLD: a click latches the note, a second click releases it,
            // so you can hold a chord and play with the aftertouch.
            if (owner.held[(size_t) note]) owner.noteOff (note);
            else                           owner.noteOn (note);
            current = -1;
            return;
        }

        current = note;
        owner.noteOn (note);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (current < 0)
            return;

        const int note = noteAt (e.position);
        if (note >= 0 && note != current)
        {
            owner.noteOff (current);   // glissando
            current = note;
            owner.noteOn (note);
        }
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (current >= 0)
            owner.noteOff (current);
        current = -1;
    }

private:
    MasterKeyboard& owner;
    int current = -1;
};

//==============================================================================
namespace
{
    // The scales, as semitones from the tonic.
    const int modeSteps[MasterKeyboard::numModes][7] = {
        { 0, 2, 4, 5, 7, 9, 11 },   // ionian (major)
        { 0, 2, 3, 5, 7, 9, 10 },   // dorian
        { 0, 1, 3, 5, 7, 8, 10 },   // phrygian
        { 0, 2, 4, 6, 7, 9, 11 },   // lydian
        { 0, 2, 4, 5, 7, 9, 10 },   // mixolydian
        { 0, 2, 3, 5, 7, 8, 10 },   // aeolian (natural minor)
        { 0, 1, 3, 5, 6, 8, 10 },   // locrian
        { 0, 2, 3, 5, 7, 8, 11 },   // harmonic minor
        { 0, 2, 3, 5, 7, 9, 11 } }; // melodic minor (ascending)

    const char* const modeNames[MasterKeyboard::numModes] = {
        "Ionien (majeur)", "Dorien", "Phrygien", "Lydien", "Mixolydien",
        "Eolien (mineur)", "Locrien", "Mineur harmonique", "Mineur melodique" };

    const char* const modeShort[MasterKeyboard::numModes] = {
        "Ionien", "Dorien", "Phrygien", "Lydien", "Mixolyd.", "Eolien", "Locrien", "Min. harm.", "Min. mel." };

    const char* const letters = "CDEFGAB";
    const int naturalPc[7] = { 0, 2, 4, 5, 7, 9, 11 };
    const char* const solfege[7] = { "Do", "Re", "Mi", "Fa", "Sol", "La", "Si" };
    const char* const romans[7] = { "I", "II", "III", "IV", "V", "VI", "VII" };

    // Accidental of a pitch class written with a letter: -2..+2
    int accidental (int pc, int letter)
    {
        int a = ((pc - naturalPc[letter]) % 12 + 12) % 12;
        return a > 6 ? a - 12 : a;
    }

    juce::String accidentalText (int a)
    {
        juce::String t;
        for (int i = 0; i < std::abs (a); ++i)
            t << (a > 0 ? "#" : "b");
        return t;
    }

    // Chord suffix from the intervals above the root ("m7", "maj7"...).
    juce::String chordSuffix (int mask)
    {
        auto m = [] (std::initializer_list<int> iv) { int r = 0; for (int i : iv) r |= 1 << i; return r; };
        struct Shape { int mask; const char* suffix; };
        static const Shape shapes[] = {
            { m ({ 0, 4, 7 }), "" },         { m ({ 0, 3, 7 }), "m" },         { m ({ 0, 3, 6 }), "dim" },
            { m ({ 0, 4, 8 }), "aug" },      { m ({ 0, 4, 7, 10 }), "7" },     { m ({ 0, 4, 7, 11 }), "maj7" },
            { m ({ 0, 3, 7, 10 }), "m7" },   { m ({ 0, 3, 7, 11 }), "mMaj7" }, { m ({ 0, 3, 6, 10 }), "m7b5" },
            { m ({ 0, 3, 6, 9 }), "dim7" },  { m ({ 0, 4, 8, 11 }), "maj7#5" } };

        for (const auto& sh : shapes)
            if (sh.mask == mask)
                return sh.suffix;
        return "?";
    }
}

//==============================================================================
// Over the keys: the tonic, the mode, 3 or 4 notes, then the 7 degree pads.
class MasterKeyboard::ChordPads : public juce::Component,
                                  public juce::SettableTooltipClient
{
public:
    explicit ChordPads (MasterKeyboard& o) : owner (o) {}

    enum { tonicBox = -2, modeBox = -3, typeBox = -4 };

    juce::Rectangle<float> boxBounds (int which) const
    {
        const auto r = getLocalBounds().toFloat();
        const auto t = r.withX (0.0f).withWidth (48.0f);
        const auto m = r.withX (52.0f).withWidth (60.0f);
        const auto k = r.withX (113.0f).withWidth (52.0f);
        return (which == tonicBox ? t : which == modeBox ? m : k).reduced (2.0f, 0.0f);
    }

    juce::Rectangle<float> padBounds (int pad) const
    {
        auto r = getLocalBounds().withTrimmedLeft (166).toFloat();
        const float w = r.getWidth() / (float) numDegrees;
        return { r.getX() + w * (float) pad, r.getY(), w, r.getHeight() };
    }

    int padAt (juce::Point<float> p) const
    {
        for (int i = 0; i < numDegrees; ++i)
            if (padBounds (i).contains (p))
                return i;
        for (int b : { tonicBox, modeBox, typeBox })
            if (boxBounds (b).contains (p))
                return b;
        return -1;
    }

    void paint (juce::Graphics& g) override
    {
        auto button = [&g] (juce::Rectangle<float> r, const juce::String& text, bool lit, bool lcd)
        {
            // Black keys; the tonic and the mode written in lime, like on an LCD;
            // the chord sounding: a green key.
            r = r.reduced (lcd ? 0.0f : 2.0f, 0.0f);
            Skin::paintKey (g, r, false, lit, 6.0f);

            if (lit)
            {
                g.setColour (lcdGreen.withAlpha (0.55f));
                g.fillRoundedRectangle (r.reduced (1.5f), 5.0f);
            }
            else if (lcd)
            {
                const auto face = r.reduced (1.5f);
                g.setGradientFill (juce::ColourGradient (juce::Colour (0x5a2e7a0a), 0, face.getY(), juce::Colour (0x102e7a0a), 0, face.getBottom(), false));
                g.fillRoundedRectangle (face, 5.0f);
            }

            // A long chord name (sevenths in harmonic minor) is written the
            // short way (maj7 -> M7) and smaller, rather than cut with "..."
            auto font = Skin::font (16.5f, Skin::Weight::extraBold);
            const auto box = r.toNearestInt().reduced (3, 0);
            const float room = (float) box.getWidth() / 0.8f;
            auto label = text;

            if (juce::GlyphArrangement::getStringWidth (font, label) > room * 1.3f)
                label = label.replace ("maj7", "M7").replace ("Maj7", "M7");

            const float needed = juce::GlyphArrangement::getStringWidth (font, label);

            if (needed > room)
                font = font.withHeight (juce::jmax (10.0f, font.getHeight() * room / needed));

            g.setFont (font);
            g.setColour (juce::Colours::black.withAlpha (0.8f));
            g.drawFittedText (label, box.translated (0, 1), juce::Justification::centred, 1, 0.75f);
            g.setColour (lit ? FrontPanel::lcdInk() : lcd ? lcdGreen : Skin::keyText);
            g.drawFittedText (label, box, juce::Justification::centred, 1, 0.75f);
        };

        button (boxBounds (tonicBox), tonicLabel(), false, true);
        button (boxBounds (modeBox), modeShort[owner.mode], false, true);
        button (boxBounds (typeBox), owner.sevenths ? "4 sons" : "3 sons", owner.sevenths, false);

        for (int i = 0; i < numDegrees; ++i)
            button (padBounds (i), juce::String (romans[i]) + " " + owner.degreeChordName (i), owner.playingPad == i, false);
    }

    // "Mib", "Fa#": the tonic in French, spelled like the scale
    juce::String tonicLabel() const
    {
        const int l = owner.tonicLetter();
        return juce::String (solfege[l]) + accidentalText (accidental (owner.tonic, l));
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int pad = padAt (e.position);
        juce::String tip;

        if (pad == tonicBox)
            tip = "Tonalite : la tonique de la gamme";
        else if (pad == modeBox)
            tip = "Mode : la gamme sur laquelle les accords sont construits (" + juce::String (modeNames[owner.mode]) + ")";
        else if (pad == typeBox)
            tip = "3 sons : accords parfaits (triades). 4 sons : accords de septieme.";
        else if (pad >= 0)
        {
            juce::StringArray names;
            for (int k = 0; k < (owner.sevenths ? 4 : 3); ++k)
                names.add (owner.noteSpelling ((pad + 2 * k) % 7));
            tip = "Degre " + juce::String (romans[pad]) + " de " + tonicLabel() + " " + juce::String (modeNames[owner.mode]).toLowerCase()
                + " : " + owner.degreeChordName (pad) + " (" + names.joinIntoString (" ") + ")";
        }

        if (tip != getTooltip())
            setTooltip (tip);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int pad = padAt (e.position);
        juce::Component::SafePointer<ChordPads> safe (this);

        if (pad == tonicBox)
        {
            juce::PopupMenu menu;
            static const char* const names[12] = { "Do", "Do# / Reb", "Re", "Mib / Re#", "Mi", "Fa", "Fa# / Solb", "Sol", "Lab / Sol#", "La", "Sib / La#", "Si" };
            for (int i = 0; i < 12; ++i)
                menu.addItem (i + 1, names[i], true, owner.tonic == i);
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (boxBounds (tonicBox).toNearestInt())),
                                [safe] (int r) { if (safe != nullptr && r > 0) safe->owner.setScale (r - 1, safe->owner.mode, safe->owner.sevenths); });
        }
        else if (pad == modeBox)
        {
            juce::PopupMenu menu;
            for (int i = 0; i < numModes; ++i)
            {
                if (i == 7)
                    menu.addSeparator();
                menu.addItem (i + 1, modeNames[i], true, owner.mode == i);
            }
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (boxBounds (modeBox).toNearestInt())),
                                [safe] (int r) { if (safe != nullptr && r > 0) safe->owner.setScale (safe->owner.tonic, r - 1, safe->owner.sevenths); });
        }
        else if (pad == typeBox)
        {
            owner.setScale (owner.tonic, owner.mode, ! owner.sevenths);
        }
        else if (pad >= 0)
        {
            owner.padDown (pad);
        }
    }

    void mouseUp (const juce::MouseEvent&) override { owner.padUp(); }

private:
    MasterKeyboard& owner;
};
//==============================================================================
MasterKeyboard::MasterKeyboard (std::function<void (const juce::uint8*, int)> s)
    : send (std::move (s))
{
    setOpaque (false);
    look = FrontPanel::makeLook();

    // Sliders in the panel's colours: a dark slot, a green bar like the LCD.
    look->setColour (juce::Slider::backgroundColourId, juce::Colour (0xff101012));
    look->setColour (juce::Slider::trackColourId, lcdGreen);
    look->setColour (juce::Slider::thumbColourId, juce::Colour (0xffd8d8dc));
    look->setColour (juce::Slider::textBoxTextColourId, Skin::keyText);
    look->setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff0a0a0a));
    look->setColour (juce::Slider::textBoxOutlineColourId, FrontPanel::bronze().withAlpha (0.8f));

    keys = std::make_unique<Keys> (*this);
    addAndMakeVisible (*keys);

    pads = std::make_unique<ChordPads> (*this);
    addAndMakeVisible (*pads);

    auto setupSlider = [this] (juce::Slider& sl, int lo, int value, const juce::String& tip)
    {
        sl.setSliderStyle (juce::Slider::LinearHorizontal);
        sl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 36, 20);
        sl.setRange (lo, 127, 1);
        sl.setValue (value, juce::dontSendNotification);
        sl.setDoubleClickReturnValue (true, value);
        sl.setTooltip (tip);
        sl.setLookAndFeel (look.get());
        addAndMakeVisible (sl);
    };

    setupSlider (velocity, 1, 100, "Velocite des notes jouees (double-clic : 100)");
    setupSlider (aftertouch, 0, 0, "Aftertouch : pression sur les touches tenues (double-clic : 0)");
    aftertouch.onValueChange = [this] { sendAftertouch(); };


    channelButton.setTooltip ("Canal MIDI du clavier");
    channelButton.onClick = [this] { showChannelMenu(); };

    octaveDown.setTooltip ("Une octave plus bas");
    octaveUp.setTooltip ("Une octave plus haut");
    octaveDown.onClick = [this] { releaseAll(); lowestNote = juce::jmax (0, lowestNote - 12);  updateLabels(); };
    octaveUp.onClick   = [this] { releaseAll(); lowestNote = juce::jmin (84, lowestNote + 12); updateLabels(); };

    for (auto* b : { &holdButton, &polyButton })
    {
        b->setClickingTogglesState (true);
        b->setColour (juce::TextButton::textColourOffId, Skin::keyText.withAlpha (0.8f));
    }

    holdButton.setTooltip ("HOLD : un clic tient la note, un second clic la relache (pour jouer avec l'aftertouch)");
    holdButton.onClick = [this] { if (! holdButton.getToggleState()) releaseAll(); };
    polyButton.setTooltip ("Eteint : aftertouch de canal (Dn). Allume : aftertouch polyphonique (An), envoye pour chaque note tenue.");

    for (auto* b : { &channelButton, &octaveDown, &octaveUp, &holdButton, &polyButton })
    {
        b->setLookAndFeel (look.get());
        addAndMakeVisible (b);
    }

    updateLabels();
}

MasterKeyboard::~MasterKeyboard()
{
    stopTimer();
    releaseAll();   // no chord or HOLD note left hanging when the window closes

    for (auto* c : std::initializer_list<juce::Component*> { &channelButton, &octaveDown, &octaveUp, &holdButton, &polyButton, &velocity, &aftertouch })
        c->setLookAndFeel (nullptr);
}

void MasterKeyboard::updateLabels()
{
    channelButton.setButtonText ("CANAL " + juce::String (channel + 1));

    repaint();
}

void MasterKeyboard::sendMessage (std::initializer_list<int> bytes)
{
    juce::uint8 data[3] {};
    int n = 0;

    for (int b : bytes)
        if (n < 3)
            data[n++] = (juce::uint8) b;

    if (send)
        send (data, n);

    // The little monitor
    SysExMonitor::Entry e;
    std::copy (data, data + n, e.data.begin());
    e.size = e.originalSize = n;
    addLine ("CLAV", e);
}

void MasterKeyboard::addLine (const juce::String& source, const SysExMonitor::Entry& e)
{
    juce::String line;
    line << source.paddedRight (' ', 5) << SysExMonitor::typeName (e).paddedRight (' ', 10) << ' '
         << SysExMonitor::details (e).paddedRight (' ', 14) << SysExMonitor::toHex (e);

    sent.push_front (line);
    while ((int) sent.size() > maxSent)
        sent.pop_back();

    repaint (lcdArea);
}

void MasterKeyboard::showIncoming (const SysExMonitor::Entry& e)
{
    if (e.size < 1 || e.data[0] == 0xF8 || e.data[0] == 0xFE)   // clock, active sensing: too many
        return;

    const auto source = e.source == SysExMonitor::Source::host ? "LOG" : "PORT";
    const int status = e.data[0] & 0xF0;
    const int d1 = e.size > 1 ? e.data[1] & 0x7F : 0, d2 = e.size > 2 ? e.data[2] & 0x7F : 0;
    const double now = juce::Time::getMillisecondCounterHiRes();
    constexpr double minLitMs = 120.0;   // a very short note still shows

    if (status == 0x90 && d2 > 0)
    {
        externalHeld.set ((size_t) d1);
        externalOnAt[(size_t) d1] = now;
        externalOffAt[(size_t) d1] = 0.0;
        keys->repaint();
    }
    else if (status == 0x80 || (status == 0x90 && d2 == 0))
    {
        if (now - externalOnAt[(size_t) d1] < minLitMs)
        {
            externalOffAt[(size_t) d1] = externalOnAt[(size_t) d1] + minLitMs;
            startTimer (30);
        }
        else
        {
            externalHeld.reset ((size_t) d1);
            keys->repaint();
        }
    }
    else if (status == 0xB0 && (d1 == 120 || d1 == 123))   // all sound / notes off
    {
        externalHeld.reset();
        keys->repaint();
    }
    else if (status == 0xD0)
    {
        aftertouch.setValue (d1, juce::dontSendNotification);   // the slider follows the pressure
    }
    else if (status == 0xA0)
    {
        aftertouch.setValue (d2, juce::dontSendNotification);
    }

    addLine (source, e);
}

void MasterKeyboard::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    bool pending = false;

    for (size_t n = 0; n < 128; ++n)
    {
        if (externalOffAt[n] <= 0.0)
            continue;

        if (now >= externalOffAt[n])
        {
            externalOffAt[n] = 0.0;
            externalHeld.reset (n);
            keys->repaint();
        }
        else
        {
            pending = true;
        }
    }

    if (! pending)
        stopTimer();
}

void MasterKeyboard::noteOn (int note)
{
    if (note < 0 || note > 127)
        return;

    if (held[(size_t) note])
        noteOff (note);

    held.set ((size_t) note);

    if (chordCount[(size_t) note] > 0)   // already sounding from a chord pad: no second voice
    {
        keys->repaint();
        return;
    }

    sendMessage ({ 0x90 | channel, note, (int) velocity.getValue() });

    // poly aftertouch already pressed: the new note gets it too
    if (polyButton.getToggleState() && aftertouch.getValue() > 0)
        sendMessage ({ 0xA0 | channel, note, (int) aftertouch.getValue() });

    keys->repaint();
}

void MasterKeyboard::noteOff (int note)
{
    if (note < 0 || note > 127 || ! held[(size_t) note])
        return;

    held.reset ((size_t) note);

    if (chordCount[(size_t) note] == 0)   // a chord pad still holds it: it goes on sounding
        sendMessage ({ 0x80 | channel, note, 64 });
    keys->repaint();
}

void MasterKeyboard::releaseAll()
{
    stopPad();

    for (int n = 0; n < 128; ++n)
        noteOff (n);
}

//==============================================================================
// Degree chords
int MasterKeyboard::tonicLetter() const
{
    // A white key: its own letter. A black key: the sharp or flat spelling
    // that gives the scale the fewest accidentals (Eb dorian, not D# dorian).
    for (int l = 0; l < 7; ++l)
        if (naturalPc[l] == tonic)
            return l;

    int best = 0, bestCount = 1000;
    for (int l : { (tonic + 11) % 12, (tonic + 1) % 12 })   // the white keys around it
    {
        int letter = 0;
        while (naturalPc[letter] != l) ++letter;

        int count = 0;
        for (int d = 0; d < 7; ++d)
            count += std::abs (accidental ((tonic + modeSteps[mode][d]) % 12, (letter + d) % 7));

        if (count < bestCount) { bestCount = count; best = letter; }
    }
    return best;
}

juce::String MasterKeyboard::noteSpelling (int degree) const
{
    const int letter = (tonicLetter() + degree) % 7;
    const int pc = (tonic + modeSteps[mode][degree]) % 12;
    return juce::String::charToString (letters[letter]) + accidentalText (accidental (pc, letter));
}

std::vector<int> MasterKeyboard::degreeNotes (int degree) const
{
    // Root position, from the scale: degree, +2, +4 (and +6), an octave up past the 7th degree.
    std::vector<int> notes;
    const int base = lowestNote + tonic;

    for (int k = 0; k < (sevenths ? 4 : 3); ++k)
    {
        const int d = degree + 2 * k;
        const int n = base + modeSteps[mode][d % 7] + 12 * (d / 7);
        if (n >= 0 && n < 128)
            notes.push_back (n);
    }
    return notes;
}

juce::String MasterKeyboard::degreeChordName (int degree) const
{
    int mask = 0;
    const int root = modeSteps[mode][degree];

    for (int k = 0; k < (sevenths ? 4 : 3); ++k)
    {
        const int d = degree + 2 * k;
        mask |= 1 << (((modeSteps[mode][d % 7] + 12 * (d / 7)) - root) % 12);
    }

    return noteSpelling (degree) + chordSuffix (mask);
}

void MasterKeyboard::setScale (int newTonic, int newMode, bool newSevenths)
{
    newTonic = juce::jlimit (0, 11, newTonic);
    newMode = juce::jlimit (0, numModes - 1, newMode);

    if (newTonic == tonic && newMode == mode && newSevenths == sevenths)
        return;

    stopPad();   // the sounding chord was built on the old scale
    tonic = newTonic;
    mode = newMode;
    sevenths = newSevenths;
    scaleChanged();
}

void MasterKeyboard::scaleChanged()
{
    pads->repaint();
    if (onChordsChanged) onChordsChanged();
}

void MasterKeyboard::padDown (int pad)
{
    // HOLD: a click latches the chord, a second click (or another pad) releases it.
    const bool wasThis = playingPad == pad;
    stopPad();

    if (holdButton.getToggleState() && wasThis)
        return;

    const auto chord = degreeNotes (pad);
    if (chord.empty())
        return;

    playingPad = pad;
    playingNotes = chord;

    for (int n : playingNotes)
        if (chordCount[(size_t) n]++ == 0 && ! held[(size_t) n])
        {
            sendMessage ({ 0x90 | channel, n, (int) velocity.getValue() });

            if (polyButton.getToggleState() && aftertouch.getValue() > 0)
                sendMessage ({ 0xA0 | channel, n, (int) aftertouch.getValue() });
        }

    // The little LCD: the degree and the chord, over its notes
    static const char* const romansText[7] = { "I", "II", "III", "IV", "V", "VI", "VII" };
    sent.push_front ("Degre " + juce::String (romansText[pad]) + " : " + degreeChordName (pad));
    while ((int) sent.size() > maxSent)
        sent.pop_back();

    repaint();
    keys->repaint();
    pads->repaint();
}

void MasterKeyboard::padUp()
{
    if (! holdButton.getToggleState())
        stopPad();
}

void MasterKeyboard::stopPad()
{
    if (playingPad < 0)
        return;

    for (int n : playingNotes)
        if (chordCount[(size_t) n] > 0 && --chordCount[(size_t) n] == 0 && ! held[(size_t) n])
            sendMessage ({ 0x80 | channel, n, 64 });

    playingPad = -1;
    playingNotes.clear();
    keys->repaint();
    pads->repaint();
}

juce::String MasterKeyboard::getUiState() const
{
    // "channel,velocity,lowestNote,poly"
    return juce::String (channel) + "," + juce::String ((int) velocity.getValue()) + "," + juce::String (lowestNote)
         + "," + (polyButton.getToggleState() ? "1" : "0");
}

void MasterKeyboard::setUiState (const juce::String& text)
{
    const auto t = juce::StringArray::fromTokens (text, ",", "");
    if (t.size() != 4)
        return;

    const int newChannel = juce::jlimit (0, 15, t[0].getIntValue());
    const int newLowest = juce::jlimit (0, 84, t[2].getIntValue() / 12 * 12);

    if (newChannel != channel || newLowest != lowestNote)
        releaseAll();   // the notes held end on their own channel and keys

    channel = newChannel;
    lowestNote = newLowest;
    velocity.setValue (juce::jlimit (1, 127, t[1].getIntValue()), juce::dontSendNotification);
    polyButton.setToggleState (t[3].getIntValue() != 0, juce::dontSendNotification);
    updateLabels();
    keys->repaint();
}

juce::String MasterKeyboard::getChordsState() const
{
    return juce::String (tonic) + "," + juce::String (mode) + "," + (sevenths ? "1" : "0");
}

void MasterKeyboard::setChordsState (const juce::String& text)
{
    stopPad();
    const auto t = juce::StringArray::fromTokens (text, ",", "");

    // empty (a new or older project): C ionian, triads
    tonic = t.size() == 3 ? juce::jlimit (0, 11, t[0].getIntValue()) : 0;
    mode = t.size() == 3 ? juce::jlimit (0, numModes - 1, t[1].getIntValue()) : 0;
    sevenths = t.size() == 3 && t[2].getIntValue() != 0;
    pads->repaint();
}
void MasterKeyboard::sendAftertouch()
{
    const int value = (int) aftertouch.getValue();

    if (polyButton.getToggleState())
    {
        for (int n = 0; n < 128; ++n)
            if (held[(size_t) n] || chordCount[(size_t) n] > 0)
                sendMessage ({ 0xA0 | channel, n, value });
    }
    else
    {
        sendMessage ({ 0xD0 | channel, value });
    }
}

void MasterKeyboard::showChannelMenu()
{
    juce::PopupMenu menu;
    menu.setLookAndFeel (look.get());

    for (int ch = 0; ch < 16; ++ch)
        menu.addItem (ch + 1, "Canal " + juce::String (ch + 1), true, ch == channel);

    juce::Component::SafePointer<MasterKeyboard> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&channelButton), [safe] (int result)
    {
        if (safe == nullptr || result <= 0)
            return;

        safe->releaseAll();
        safe->channel = result - 1;
        safe->updateLabels();
    });
}

void MasterKeyboard::paint (juce::Graphics& g)
{
    // The case is painted by the editor; here only the printing and the LCD.
    auto area = getLocalBounds().reduced (margin, 8).withTrimmedTop (4);

    FrontPanel::paintSectionTitle (g, "CLAVIER MAITRE", area);

    if (localOff)
    {
        // A red warning light: the keys no longer play the MU50
        const auto badge = juce::Rectangle<float> (300.0f, 21.0f, 230.0f, 18.0f);
        const juce::Point<float> led { badge.getX() + 6.0f, badge.getCentreY() };
        const float r = 4.2f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0x90ff5030), led.x, led.y,
                                                 juce::Colour (0x00ff5030), led.x + r * 3.2f, led.y, true));
        g.fillEllipse (led.x - r * 3.2f, led.y - r * 3.2f, r * 6.4f, r * 6.4f);
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.fillEllipse (led.x - r - 1.2f, led.y - r - 0.8f, 2.0f * r + 2.4f, 2.0f * r + 2.6f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffffd8c8), led.x - r * 0.35f, led.y - r * 0.45f,
                                                 juce::Colour (0xffb42814), led.x + r * 0.6f, led.y + r, true));
        g.fillEllipse (led.x - r, led.y - r, 2.0f * r, 2.0f * r);
        g.setFont (Skin::font (14.0f, Skin::Weight::extraBold));
        Skin::paintPrint (g, "LOCAL OFF (CC122)", badge.withTrimmedLeft (17.0f), juce::Justification::centredLeft);
    }

    // Labels over the controls
    g.setFont (Skin::font (15.0f, Skin::Weight::extraBold));
    auto label = [&g] (const juce::String& t, juce::Rectangle<int> over)
    {
        Skin::paintPrint (g, t, over.withHeight (13).translated (0, -15).toFloat(), juce::Justification::centredLeft);
    };

    label ("CANAL", channelButton.getBounds().translated (8, 0));
    label ("OCTAVE", octaveDown.getBounds().getUnion (octaveUp.getBounds()).translated (4, 0));
    label ("VELOCITE", velocity.getBounds().translated (0, 8));
    label ("AFTERTOUCH", aftertouch.getBounds().translated (0, 4));

    g.setFont (Skin::font (14.0f, Skin::Weight::extraBold));
    Skin::paintPrint (g, noteName (lowestNote) + " - " + noteName (lowestNote + 36),
                      octaveUp.getBounds().translated (octaveUp.getWidth() + 12, 0).withWidth (80).toFloat(),
                      juce::Justification::centredLeft);

    // The little monitor
    FrontPanel::paintLcdWindow (g, lcdArea.toFloat().reduced (4.0f));
    auto lcd = lcdArea.reduced (14, 10);
    g.setColour (FrontPanel::lcdInk());
    g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.5f, juce::Font::bold)));

    if (sent.empty())
    {
        g.drawText ("Joue une note...", lcd, juce::Justification::centred);
        return;
    }

    const int rowHeight = lcd.getHeight() / maxSent;
    for (const auto& line : sent)
        g.drawText (line, lcd.removeFromTop (rowHeight), juce::Justification::centredLeft, true);
}

void MasterKeyboard::resized()
{
    // As on the design: the chords over the keys, the keys in the middle,
    // the controls on the left, the little LCD on the right.
    keysArea = { 285, 76, 523, 134 };
    keys->setBounds (keysArea);

    padsArea = { 285, 44, 523, 24 };
    pads->setBounds (padsArea);

    lcdArea = { 822, 75, 286, 134 };
    controlsArea = { margin, 60, 240, 160 };

    channelButton.setBounds (38, 77, 92, 29);
    octaveDown.setBounds (148, 77, 29, 29);
    octaveUp.setBounds (180, 77, 29, 29);

    velocity.setBounds (margin + 2, 121, 236, 22);
    aftertouch.setBounds (margin + 2, 160, 236, 22);   // its ball clear of the caption at 0

    holdButton.setBounds (40, 191, 90, 29);
    polyButton.setBounds (142, 191, 89, 29);
}

// Folded away, the keyboard missed the note offs from outside: start clean
// (else a key would stay lit for a note that is no longer held).
void MasterKeyboard::visibilityChanged()
{
    if (! isVisible())
        return;

    externalHeld.reset();
    externalOffAt.fill (0.0);
    keys->repaint();
}
