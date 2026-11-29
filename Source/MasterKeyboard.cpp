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
            const bool on = owner.held[(size_t) note] || owner.externalHeld[(size_t) note];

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
            const bool on = owner.held[(size_t) note] || owner.externalHeld[(size_t) note];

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
// A slider that goes back to its default with Alt (Option) + click, like in
// Logic, and can have a notch in the middle (pan).
class MasterKeyboard::AssignSlider : public juce::Slider
{
public:
    AssignSlider (int defaultValue, bool notch) : def (defaultValue), centreNotch (notch) {}

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isAltDown())
        {
            setValue (def, juce::sendNotificationSync);
            return;
        }

        juce::Slider::mouseDown (e);
    }

    double snapValue (double attempted, DragMode) override
    {
        // a notch at the centre: values close to 64 stick to it
        if (centreNotch && std::abs (attempted - 64.0) <= 3.0)
            return 64.0;

        return attempted;
    }

    void paint (juce::Graphics& g) override
    {
        juce::Slider::paint (g);

        if (centreNotch && isHorizontal())
        {
            // a mark at the centre
            const float x = (float) getPositionOfValue (64.0);
            g.setColour (juce::Colours::white.withAlpha (0.5f));
            g.drawLine (x, 1.0f, x, 5.0f, 1.0f);
            g.drawLine (x, (float) getHeight() - 5.0f, x, (float) getHeight() - 1.0f, 1.0f);
        }
    }

private:
    int def;
    bool centreNotch;
};

void MasterKeyboard::addAssignable (const juce::String& title, int cc, int defaultValue, int style)
{
    auto a = std::make_unique<Assignable>();
    a->title = title;
    a->cc = cc;
    a->defaultValue = defaultValue;
    auto* raw = a.get();

    if (style == 3)
    {
        a->toggle = std::make_unique<juce::TextButton> ("ON");
        a->toggle->setClickingTogglesState (true);
        a->toggle->setColour (juce::TextButton::textColourOffId, FrontPanel::caseText().withAlpha (0.45f));
        a->toggle->setTooltip ("Interrupteur : envoie 127 (allume) ou 0 (eteint)");
        a->toggle->onClick = [this, raw] { sendMessage ({ 0xB0 | channel, raw->cc, raw->toggle->getToggleState() ? 127 : 0 }); };
        a->toggle->setLookAndFeel (look.get());
        addAndMakeVisible (*a->toggle);
    }
    else
    {
        auto slider = std::make_unique<AssignSlider> (defaultValue, style == 0);
        slider->setSliderStyle (style == 0 ? juce::Slider::LinearHorizontal
                              : style == 1 ? juce::Slider::LinearVertical
                                           : juce::Slider::RotaryHorizontalVerticalDrag);
        slider->setTextBoxStyle (style == 1 ? juce::Slider::TextBoxRight : juce::Slider::TextBoxBelow, false, 36, 16);
        slider->setRange (0, 127, 1);
        slider->setValue (defaultValue, juce::dontSendNotification);
        slider->setDoubleClickReturnValue (true, defaultValue);
        slider->setTooltip ("Alt-clic ou double-clic : valeur par defaut (" + juce::String (defaultValue) + ")");
        slider->setLookAndFeel (look.get());
        slider->onValueChange = [this, raw] { sendMessage ({ 0xB0 | channel, raw->cc, (int) raw->slider->getValue() }); };
        addAndMakeVisible (*slider);
        a->slider = std::move (slider);
    }

    a->ccButton.setTooltip ("Numero de controleur (CC) envoye par " + title);
    a->ccButton.setLookAndFeel (look.get());
    a->ccButton.onClick = [this, raw]
    {
        showCcMenu (raw->ccButton, raw->cc, [raw] (int newCc) { raw->cc = newCc; });
    };
    addAndMakeVisible (a->ccButton);

    assignables.push_back (std::move (a));
}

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

    // A controller slider: CC 16 by default, which is the MU50's AC1, so the
    // EDIT > AC1 settings can be heard (also the mod wheel, breath, CC 11...).
    setupSlider (controller, 0, 0, "Envoie le CC choisi a gauche (double-clic : 0)");
    controller.onValueChange = [this] { sendMessage ({ 0xB0 | channel, ccNumber, (int) controller.getValue() }); };
    ccButton.setTooltip ("Numero du controleur envoye par le curseur (16 = AC1 par defaut)");
    ccButton.onClick = [this]
    {
        showCcMenu (ccButton, ccNumber, [this] (int cc)
        {
            ccNumber = cc;
            controller.setValue (0, juce::dontSendNotification);
        });
    };

    // The row of assignable controls (style: 0 horizontal, 1 vertical, 2 knob, 3 switch)
    addAssignable ("HORIZONTAL", 10, 64, 0);   // pan, with a notch in the middle
    addAssignable ("VERTICAL",    7, 100, 1);  // volume
    addAssignable ("ROTATIF 1",  91, 40, 2);   // reverb send
    addAssignable ("ROTATIF 2",  93, 0, 2);    // chorus send
    addAssignable ("SWITCH 1",   64, 0, 3);    // sustain
    addAssignable ("SWITCH 2",   65, 0, 3);    // portamento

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

    for (auto* b : { &channelButton, &octaveDown, &octaveUp, &holdButton, &polyButton, &ccButton })
    {
        b->setLookAndFeel (look.get());
        addAndMakeVisible (b);
    }

    updateLabels();
}

MasterKeyboard::~MasterKeyboard()
{
    stopTimer();

    for (auto& a : assignables)
    {
        a->ccButton.setLookAndFeel (nullptr);
        if (a->slider != nullptr) a->slider->setLookAndFeel (nullptr);
        if (a->toggle != nullptr) a->toggle->setLookAndFeel (nullptr);
    }

    for (auto* c : std::initializer_list<juce::Component*> { &channelButton, &octaveDown, &octaveUp, &holdButton, &polyButton, &ccButton, &velocity, &aftertouch, &controller })
        c->setLookAndFeel (nullptr);
}

void MasterKeyboard::updateLabels()
{
    channelButton.setButtonText ("CANAL " + juce::String (channel + 1));
    ccButton.setButtonText ("CC " + juce::String (ccNumber));

    for (auto& a : assignables)
        a->ccButton.setButtonText ("CC " + juce::String (a->cc));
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
    else if (status == 0xB0)
    {
        // the controls follow their CC when it comes from outside
        if (d1 == ccNumber)
            controller.setValue (d2, juce::dontSendNotification);

        for (auto& a : assignables)
            if (a->cc == d1)
            {
                if (a->slider != nullptr) a->slider->setValue (d2, juce::dontSendNotification);
                if (a->toggle != nullptr) a->toggle->setToggleState (d2 >= 64, juce::dontSendNotification);
            }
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
    sendMessage ({ 0x80 | channel, note, 64 });
    keys->repaint();
}

void MasterKeyboard::releaseAll()
{
    for (int n = 0; n < 128; ++n)
        noteOff (n);
}

void MasterKeyboard::sendAftertouch()
{
    const int value = (int) aftertouch.getValue();

    if (polyButton.getToggleState())
    {
        for (int n = 0; n < 128; ++n)
            if (held[(size_t) n])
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

void MasterKeyboard::showCcMenu (juce::TextButton& target, int current, std::function<void (int)> done)
{
    struct Cc { int number; const char* name; };
    static const Cc list[] = { { 1, "Modulation" }, { 2, "Souffle (Breath)" }, { 4, "Pedale (Foot)" }, { 5, "Porta Time" },
                               { 7, "Volume" }, { 10, "Pan" }, { 11, "Expression" }, { 16, "AC1 (defaut MU50)" },
                               { 64, "Sustain" }, { 65, "Portamento" }, { 66, "Sostenuto" }, { 67, "Soft" },
                               { 71, "Resonance" }, { 72, "Release" }, { 73, "Attack" }, { 74, "Cutoff" },
                               { 91, "Reverb" }, { 93, "Chorus" }, { 94, "Variation" } };

    juce::PopupMenu menu;
    menu.setLookAndFeel (look.get());

    for (const auto& c : list)
        menu.addItem (c.number + 1, "CC " + juce::String (c.number) + "  " + c.name, true, c.number == current);

    juce::PopupMenu all;
    for (int n = 0; n < 120; ++n)
        all.addItem (n + 1, "CC " + juce::String (n), true, n == current);

    menu.addSeparator();
    menu.addSubMenu ("Tous les CC (0-119)", all);

    juce::Component::SafePointer<MasterKeyboard> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target).withMinimumNumColumns (1),
                        [safe, done] (int result)
    {
        if (safe == nullptr || result <= 0)
            return;

        done (result - 1);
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
    label ("CONTROLEUR", ccButton.getBounds());

    for (auto& a : assignables)
        label (a->title, a->ccButton.getBounds().withWidth (juce::jmax (90, a->ccButton.getWidth())));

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

    // Bottom row: the assignable controls
    assignArea = area.removeFromBottom (112);
    area.removeFromBottom (8);

    controlsArea = area.removeFromLeft (236);
    area.removeFromLeft (14);
    lcdArea = area.removeFromRight (300);
    area.removeFromRight (14);
    keysArea = area.withTrimmedBottom (4);
    keys->setBounds (keysArea);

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
    auto row5 = c.removeFromTop (22);
    ccButton.setBounds (row5.removeFromLeft (64));
    row5.removeFromLeft (6);
    controller.setBounds (row5);

    c.removeFromTop (8);
    auto row4 = c.removeFromTop (24);
    holdButton.setBounds (row4.removeFromLeft (80));
    row4.removeFromLeft (8);
    polyButton.setBounds (row4.removeFromLeft (80));

    // Assignable controls: a CC button on top of each, the control under it
    auto row = assignArea.withTrimmedTop (14);
    for (auto& a : assignables)
    {
        const bool horizontal = a->slider != nullptr && a->slider->isHorizontal();
        auto cell = row.removeFromLeft (horizontal ? 236 : 84);
        row.removeFromLeft (horizontal ? 30 : 18);

        a->ccButton.setBounds (cell.removeFromTop (22).withWidth (64));
        cell.removeFromTop (6);

        if (a->toggle != nullptr)
            a->toggle->setBounds (cell.removeFromTop (34).withWidth (64));
        else if (horizontal)
            a->slider->setBounds (cell.removeFromTop (28));
        else
            a->slider->setBounds (cell);
    }
}
