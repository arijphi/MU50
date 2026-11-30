#include "MasterKeyboard.h"
#include "FrontPanel.h"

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

    const juce::Colour lcdGreen { 0xffc4ec5a };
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

        // shadow of the case under the keys
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (area.expanded (3.0f, 2.0f).translated (0.0f, 2.0f), 4.0f);

        int white = 0;
        for (int note = owner.lowestNote; white < numWhiteKeys; ++note)
        {
            if (isBlack (note))
                continue;

            auto r = juce::Rectangle<float> (area.getX() + (float) white * w, area.getY(), w, area.getHeight()).reduced (0.5f, 0.0f);
            const bool on = owner.held[(size_t) note] || owner.externalHeld[(size_t) note] || owner.chordCount[(size_t) note] > 0;

            g.setGradientFill (juce::ColourGradient (on ? lcdGreen : juce::Colour (0xfff4f0e4), 0, r.getY(),
                                                     on ? lcdGreen.darker (0.25f) : juce::Colour (0xffd8d2c2), 0, r.getBottom(), false));
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.drawRoundedRectangle (r, 3.0f, 0.8f);

            if (note % 12 == 0)
            {
                g.setColour (juce::Colour (0xff15210a).withAlpha (0.7f));
                g.setFont (FrontPanel::panelFont (9.0f));
                g.drawText (noteName (note), r.removeFromBottom (16.0f), juce::Justification::centred);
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

            const float bw = w * 0.62f;
            auto r = juce::Rectangle<float> (area.getX() + (float) white * w - bw * 0.5f, area.getY(), bw, area.getHeight() * 0.6f);
            const bool on = owner.held[(size_t) note] || owner.externalHeld[(size_t) note] || owner.chordCount[(size_t) note] > 0;

            g.setGradientFill (juce::ColourGradient (on ? lcdGreen.darker (0.3f) : juce::Colour (0xff3a3a3e), 0, r.getY(),
                                                     on ? lcdGreen.darker (0.6f) : juce::Colour (0xff0a0a0b), 0, r.getBottom(), false));
            g.fillRoundedRectangle (r, 2.0f);
            g.setColour (juce::Colours::white.withAlpha (on ? 0.0f : 0.12f));
            g.drawLine (r.getX() + 2.0f, r.getY() + 1.0f, r.getX() + 2.0f, r.getBottom() - 4.0f, 1.0f);
            g.setColour (juce::Colours::black);
            g.drawRoundedRectangle (r, 2.0f, 0.8f);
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
    // Chord name from its notes (lowest note as the bass): "C", "Am7", "G7/B"...
    juce::String chordName (const std::vector<int>& notes)
    {
        if (notes.empty())
            return "-";

        static const char* const pc[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        struct Shape { int mask; const char* suffix; };
        auto m = [] (std::initializer_list<int> iv) { int r = 0; for (int i : iv) r |= 1 << i; return r; };
        static const Shape shapes[] = {
            { m ({ 0, 4, 7 }), "" },          { m ({ 0, 3, 7 }), "m" },        { m ({ 0, 4, 7, 10 }), "7" },
            { m ({ 0, 4, 7, 11 }), "maj7" },  { m ({ 0, 3, 7, 10 }), "m7" },   { m ({ 0, 3, 6 }), "dim" },
            { m ({ 0, 3, 6, 9 }), "dim7" },   { m ({ 0, 3, 6, 10 }), "m7b5" }, { m ({ 0, 4, 8 }), "aug" },
            { m ({ 0, 5, 7 }), "sus4" },      { m ({ 0, 2, 7 }), "sus2" },     { m ({ 0, 4, 7, 9 }), "6" },
            { m ({ 0, 3, 7, 9 }), "m6" },     { m ({ 0, 2, 4, 7 }), "add9" },  { m ({ 0, 2, 4, 7, 10 }), "9" },
            { m ({ 0, 2, 4, 7, 11 }), "maj9" }, { m ({ 0, 2, 3, 7, 10 }), "m9" }, { m ({ 0, 5, 7, 10 }), "7sus4" }, { m ({ 0, 3, 7, 11 }), "mMaj7" }, { m ({ 0, 7 }), "5" } };

        int classes = 0;
        for (int n : notes)
            classes |= 1 << (n % 12);

        const int bass = notes.front() % 12;

        for (int root = 0; root < 12; ++root)
        {
            if (! (classes & (1 << ((bass + root) % 12))))
                continue;

            const int r = (bass + root) % 12;
            int rel = 0;
            for (int i = 0; i < 12; ++i)
                if (classes & (1 << ((r + i) % 12)))
                    rel |= 1 << i;

            for (const auto& sh : shapes)
                if (sh.mask == rel)
                    return juce::String (pc[r]) + sh.suffix + (r != bass ? juce::String ("/") + pc[bass] : juce::String());
        }

        return juce::String ((int) notes.size()) + (notes.size() > 1 ? " notes" : " note");
    }

    std::vector<int> factoryChord (int pad)
    {
        switch (pad)
        {
            case 0:  return { 48, 60, 64, 67 };          // C
            case 1:  return { 45, 57, 60, 64 };          // Am
            case 2:  return { 41, 57, 60, 65 };          // F
            case 3:  return { 43, 59, 62, 65 };          // G7
            case 4:  return { 50, 60, 65, 69 };          // Dm7
            case 5:  return { 48, 59, 62, 64, 67 };      // Cmaj9
            case 6:                                      // 16 notes: polyphony test
            {
                std::vector<int> v;
                for (int n = 60; n < 76; ++n) v.push_back (n);
                return v;
            }
            default:                                     // 32 notes: the MU50's polyphony
            {
                std::vector<int> v;
                for (int n = 48; n < 80; ++n) v.push_back (n);
                return v;
            }
        }
    }
}

//==============================================================================
// MEM and the 8 chord pads, over the keys.
class MasterKeyboard::ChordPads : public juce::Component,
                                  public juce::SettableTooltipClient
{
public:
    explicit ChordPads (MasterKeyboard& o) : owner (o) {}

    juce::Rectangle<float> memBounds() const { return getLocalBounds().removeFromLeft (52).toFloat().reduced (1.0f); }

    juce::Rectangle<float> padBounds (int pad) const
    {
        auto r = getLocalBounds().withTrimmedLeft (58).toFloat();
        const float w = r.getWidth() / (float) numChords;
        return { r.getX() + w * (float) pad, r.getY(), w, r.getHeight() };
    }

    int padAt (juce::Point<float> p) const
    {
        for (int i = 0; i < numChords; ++i)
            if (padBounds (i).contains (p))
                return i;
        return memBounds().contains (p) ? -2 : -1;
    }

    void paint (juce::Graphics& g) override
    {
        auto button = [&g] (juce::Rectangle<float> r, const juce::String& text, bool lit, bool dim)
        {
            r = r.reduced (2.0f, 0.0f);
            g.setGradientFill (juce::ColourGradient (lit ? lcdGreen : juce::Colour (0xff3c3e44), 0, r.getY(),
                                                     lit ? lcdGreen.darker (0.3f) : juce::Colour (0xff1c1d21), 0, r.getBottom(), false));
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (juce::Colours::black);
            g.drawRoundedRectangle (r, 3.0f, 1.0f);
            g.setColour (lit ? FrontPanel::lcdInk() : FrontPanel::caseText().withAlpha (dim ? 0.4f : 0.95f));
            g.setFont (FrontPanel::panelFont (10.0f));
            g.drawFittedText (text, r.toNearestInt().reduced (2, 0), juce::Justification::centred, 1, 0.8f);
        };

        const bool blink = owner.memArmed && (juce::Time::getMillisecondCounter() / 300) % 2 == 0;
        button (memBounds(), "MEM", blink, false);

        for (int i = 0; i < numChords; ++i)
        {
            const auto& c = owner.chords[(size_t) i];
            button (padBounds (i), juce::String (i + 1) + " " + chordName (c), owner.playingPad == i, c.empty());
        }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int pad = padAt (e.position);
        juce::String tip;

        if (pad == -2)
            tip = "MEM puis une touche d'accord : memorise les notes tenues (HOLD ou clavier MIDI). Alt-clic sur une touche : l'effacer.";
        else if (pad >= 0)
        {
            const auto& c = owner.chords[(size_t) pad];
            juce::StringArray names;
            for (int n : c)
                names.add (noteName (n));
            tip = c.empty() ? juce::String ("Vide : MEM puis cette touche pour y ranger un accord")
                            : "Accord " + juce::String (pad + 1) + " : " + names.joinIntoString (" ") + " (" + juce::String ((int) c.size()) + " notes)";
        }

        if (tip != getTooltip())
            setTooltip (tip);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int pad = padAt (e.position);

        if (pad == -2)
        {
            owner.memArmed = ! owner.memArmed;
            if (owner.memArmed) startBlink(); 
            repaint();
        }
        else if (pad >= 0)
        {
            owner.padDown (pad, e.mods);
        }
    }

    void mouseUp (const juce::MouseEvent&) override { owner.padUp(); }

    void startBlink()
    {
        juce::Component::SafePointer<ChordPads> safe (this);
        juce::Timer::callAfterDelay (300, [safe]
        {
            if (safe == nullptr)
                return;
            safe->repaint();
            if (safe->owner.memArmed)
                safe->startBlink();
        });
    }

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
    look->setColour (juce::Slider::trackColourId, lcdGreen.withAlpha (0.85f));
    look->setColour (juce::Slider::thumbColourId, juce::Colour (0xffd8d8dc));
    look->setColour (juce::Slider::textBoxTextColourId, FrontPanel::caseText());
    look->setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff141416));
    look->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::black);

    keys = std::make_unique<Keys> (*this);
    addAndMakeVisible (*keys);

    for (int i = 0; i < numChords; ++i)
        chords[(size_t) i] = factoryChord (i);

    pads = std::make_unique<ChordPads> (*this);
    addAndMakeVisible (*pads);

    auto setupSlider = [this] (juce::Slider& sl, int lo, int value, const juce::String& tip)
    {
        sl.setSliderStyle (juce::Slider::LinearHorizontal);
        sl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 40, 18);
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
        b->setColour (juce::TextButton::textColourOffId, FrontPanel::caseText().withAlpha (0.45f));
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
// Chord memory
void MasterKeyboard::padDown (int pad, const juce::ModifierKeys& mods)
{
    auto& chord = chords[(size_t) pad];

    // Alt-click: empty the pad
    if (mods.isAltDown())
    {
        if (playingPad == pad)
            stopPad();
        chord.clear();
        memArmed = false;
        pads->repaint();
        if (onChordsChanged) onChordsChanged();
        return;
    }

    // MEM, then a pad: store the notes held now (on screen or on a MIDI keyboard)
    if (memArmed)
    {
        memArmed = false;
        stopPad();   // the pad may be sounding: release its old notes first
        std::vector<int> notes;

        for (int n = 0; n < 128; ++n)
            if (held[(size_t) n] || externalHeld[(size_t) n])
                notes.push_back (n);

        if (notes.empty())
        {
            sent.push_front ("MEM : aucune note tenue (HOLD + touches, ou clavier MIDI)");
        }
        else
        {
            chord = notes;
            sent.push_front ("MEM " + juce::String (pad + 1) + " : " + chordName (chord) + "  (" + juce::String ((int) notes.size()) + " notes)");
            if (onChordsChanged) onChordsChanged();
        }

        while ((int) sent.size() > maxSent)
            sent.pop_back();

        repaint();
        return;
    }

    if (chord.empty())
        return;

    // HOLD: a click latches the chord, a second click (or another pad) releases it.
    const bool wasThis = playingPad == pad;
    stopPad();

    if (holdButton.getToggleState() && wasThis)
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

juce::String MasterKeyboard::getChordsState() const
{
    juce::StringArray parts;

    for (const auto& c : chords)
    {
        juce::StringArray notes;
        for (int n : c)
            notes.add (juce::String (n));
        parts.add (notes.joinIntoString ("."));
    }

    return parts.joinIntoString ("|");
}

void MasterKeyboard::setChordsState (const juce::String& text)
{
    stopPad();

    if (text.isEmpty())
    {
        // a new or older project: the factory chords
        for (int i = 0; i < numChords; ++i)
            chords[(size_t) i] = factoryChord (i);

        pads->repaint();
        return;
    }

    const auto parts = juce::StringArray::fromTokens (text, "|", "");

    for (int i = 0; i < numChords; ++i)
    {
        auto& c = chords[(size_t) i];
        c.clear();

        if (i < parts.size())
            for (const auto& t : juce::StringArray::fromTokens (parts[i], ".", ""))
                if (t.isNotEmpty())
                    c.push_back (juce::jlimit (0, 127, t.getIntValue()));
    }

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
    const auto text = FrontPanel::caseText();
    auto area = getLocalBounds().reduced (24, 8);

    g.setFont (FrontPanel::panelFont (17.0f));
    FrontPanel::paintEngraved (g, "CLAVIER MAITRE", area.removeFromTop (24).toFloat(), juce::Justification::centredLeft, text);

    if (localOff)
    {
        // Like a warning LED: the keys no longer play the MU50
        auto badge = juce::Rectangle<float> (190.0f, 10.0f, 210.0f, 18.0f);
        g.setColour (juce::Colour (0xffe0503c));
        g.fillEllipse (badge.getX(), badge.getCentreY() - 4.0f, 8.0f, 8.0f);
        g.setFont (FrontPanel::panelFont (11.0f));
        g.drawText ("LOCAL OFF (CC122)", badge.withTrimmedLeft (14.0f), juce::Justification::centredLeft);
    }
    g.setFont (FrontPanel::panelFont (8.5f, false));
    FrontPanel::paintEngraved (g, "VENUS AUDIO  -  TECHNOLOGY COLLEGE EDITION", area.removeFromTop (12).toFloat(),
                               juce::Justification::centredLeft, text.withAlpha (0.8f));

    // Labels over the controls
    g.setFont (FrontPanel::panelFont (8.5f, false));
    auto label = [&g, text] (const juce::String& t, juce::Rectangle<int> over)
    {
        FrontPanel::paintEngraved (g, t, over.withHeight (11).translated (0, -12).toFloat(), juce::Justification::centredLeft, text.withAlpha (0.8f));
    };

    label ("CANAL", channelButton.getBounds());
    label ("OCTAVE", octaveDown.getBounds().getUnion (octaveUp.getBounds()));
    label ("VELOCITE", velocity.getBounds());
    label ("AFTERTOUCH", aftertouch.getBounds());


    g.setFont (FrontPanel::panelFont (10.0f));
    FrontPanel::paintEngraved (g, noteName (lowestNote) + " - " + noteName (lowestNote + 36),
                               octaveUp.getBounds().translated (octaveUp.getWidth() + 8, 0).withWidth (80).toFloat(),
                               juce::Justification::centredLeft, text.withAlpha (0.85f));

    // The little monitor
    FrontPanel::paintLcdWindow (g, lcdArea.toFloat().reduced (4.0f));
    auto lcd = lcdArea.reduced (14, 10);
    g.setColour (FrontPanel::lcdInk());
    g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 10.5f, juce::Font::bold)));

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
    auto area = getLocalBounds().reduced (24, 8);
    area.removeFromTop (24 + 12 + 14);   // title, subtitle, labels

    controlsArea = area.removeFromLeft (236);
    area.removeFromLeft (14);
    lcdArea = area.removeFromRight (300);
    area.removeFromRight (14);
    keysArea = area.withTrimmedBottom (4);
    keys->setBounds (keysArea);

    // Chord memory: in the band over the keys
    padsArea = keysArea.withY (keysArea.getY() - 28).withHeight (22);
    pads->setBounds (padsArea);

    auto c = controlsArea;
    auto row1 = c.removeFromTop (24);
    channelButton.setBounds (row1.removeFromLeft (84));
    row1.removeFromLeft (12);
    octaveDown.setBounds (row1.removeFromLeft (28));
    row1.removeFromLeft (4);
    octaveUp.setBounds (row1.removeFromLeft (28));

    c.removeFromTop (14);
    velocity.setBounds (c.removeFromTop (22));
    c.removeFromTop (14);
    aftertouch.setBounds (c.removeFromTop (22));

    c.removeFromTop (14);
    auto row4 = c.removeFromTop (24);
    holdButton.setBounds (row4.removeFromLeft (80));
    row4.removeFromLeft (8);
    polyButton.setBounds (row4.removeFromLeft (80));

}

// Folded away, the keyboard missed the note offs from outside: start clean
// (else MEM could store a note that is no longer held).
void MasterKeyboard::visibilityChanged()
{
    if (! isVisible())
        return;

    externalHeld.reset();
    externalOffAt.fill (0.0);
    keys->repaint();
}
