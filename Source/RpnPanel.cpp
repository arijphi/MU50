#include "RpnPanel.h"
#include "FrontPanel.h"
#include "Skin.h"
#include "MotorFader.h"

namespace
{
    const juce::Colour lcdGreen { 0xffc4ec5a };

    constexpr int leftWidth = 128, slot = 44, groupGap = 26, drumWidth = 94, drumGap = 10, numDrums = 4;

    juce::String hex2 (int v) { return juce::String::toHexString (v & 0x7F).paddedLeft ('0', 2).toUpperCase(); }

    juce::String noteName (int n)   // Yamaha: C3 = 60
    {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return juce::String (names[n % 12]) + juce::String (n / 12 - 2);
    }

    juce::String drumName (int n)   // GM drum map
    {
        static const char* names[] = { "Kick 2", "Kick 1", "Side Stick", "Snare 1", "Hand Clap", "Snare 2", "Low Tom 2",
                                       "Closed HH", "Low Tom 1", "Pedal HH", "Mid Tom 2", "Open HH", "Mid Tom 1", "High Tom 2",
                                       "Crash 1", "High Tom 1", "Ride 1", "China", "Ride Bell", "Tambourine", "Splash",
                                       "Cowbell", "Crash 2", "Vibraslap", "Ride 2", "Hi Bongo", "Low Bongo", "Mute Conga",
                                       "Open Conga", "Low Conga", "Hi Timbale", "Lo Timbale", "Hi Agogo", "Lo Agogo",
                                       "Cabasa", "Maracas", "Short Whistle", "Long Whistle", "Short Guiro", "Long Guiro",
                                       "Claves", "Hi Wood Block", "Lo Wood Block", "Mute Cuica", "Open Cuica",
                                       "Mute Triangle", "Open Triangle" };
        return n >= 35 && n <= 81 ? juce::String (names[n - 35]) : juce::String();
    }
}

//==============================================================================
// A vertical fader that goes back to its default with Alt (Option) + click.
class RpnPanel::Fader : public juce::Slider
{
public:
    Fader (int lo, int hi, int defaultValue) : def (defaultValue)
    {
        setSliderStyle (juce::Slider::LinearVertical);
        setTextBoxStyle (juce::Slider::TextBoxBelow, false, 38, 20);
        setRange (lo, hi, 1);
        setValue (defaultValue, juce::dontSendNotification);
        setDoubleClickReturnValue (true, defaultValue);
        setTooltip ("Alt-clic ou double-clic : valeur par defaut (" + juce::String (defaultValue) + ")");
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isAltDown())
        {
            setValue (def, juce::sendNotificationSync);
            return;
        }

        juce::Slider::mouseDown (e);
    }

private:
    int def;
};

const std::vector<RpnPanel::DrumParam>& RpnPanel::drumParams()
{
    static const std::vector<DrumParam> list { { 0x14, "Cutoff" }, { 0x15, "Resonance" }, { 0x16, "Attack" },
                                               { 0x17, "Decay" }, { 0x18, "Hauteur" }, { 0x19, "Hauteur fine" },
                                               { 0x1A, "Niveau" }, { 0x1C, "Pan" }, { 0x1D, "Reverb" },
                                               { 0x1E, "Chorus" }, { 0x1F, "Variation" } };
    return list;
}

//==============================================================================
RpnPanel::RpnPanel (std::function<void (const juce::uint8*, int)> s)
    : send (std::move (s))
{
    setOpaque (false);
    look = FrontPanel::makeLook();
    look->setColour (juce::Slider::backgroundColourId, juce::Colour (0xff101012));
    look->setColour (juce::Slider::trackColourId, lcdGreen.withAlpha (0.85f));
    look->setColour (juce::Slider::thumbColourId, juce::Colour (0xffd8d8dc));
    look->setColour (juce::Slider::textBoxTextColourId, Skin::keyText);
    look->setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff0a0a0a));
    look->setColour (juce::Slider::textBoxOutlineColourId, FrontPanel::bronze().withAlpha (0.8f));

    auto setup = [this] (juce::TextButton& b, const juce::String& tip)
    {
        b.setTooltip (tip);
        b.setLookAndFeel (look.get());
        addAndMakeVisible (b);
    };

    setup (channelButton, "Canal MIDI des RPN et des NRPN de partie");
    channelButton.onClick = [this] { showChannelMenu (channelButton, [this] (int ch) { channel = ch; }); };

    setup (nullButton, "Terminer chaque envoi par le RPN nul (CC101 = 127, CC100 = 127), pour qu'un CC6 envoye plus tard ne modifie plus le parametre");
    nullButton.setButtonText ("RPN NUL");
    nullButton.setClickingTogglesState (true);
    nullButton.setToggleState (true, juce::dontSendNotification);

    setup (drumChannelButton, "Canal MIDI de la partie de batterie");
    drumChannelButton.onClick = [this] { showChannelMenu (drumChannelButton, [this] (int ch) { drumChannel = ch; }); };

    // four drum strips, e.g. the snare's tuning next to its reverb
    addDrumStrip (4, 38);    // pitch coarse, snare
    addDrumStrip (8, 38);    // reverb, snare
    addDrumStrip (6, 36);    // level, kick
    addDrumStrip (7, 42);    // pan, closed hi-hat

    // RPN: MSB 00
    addControl ("PB SENS", false, 0, 0, 0, 24, 2);    // pitch bend range, semitones
    addControl ("FINE",    false, 0, 1, 0, 127, 64);  // fine tune
    addControl ("COARSE",  false, 0, 2, 40, 88, 64);  // coarse tune, -24..+24 semitones

    // XG part NRPN: MSB 01
    addControl ("VIB RATE", true, 1, 0x08, 0, 127, 64);
    addControl ("VIB DEPTH", true, 1, 0x09, 0, 127, 64);
    addControl ("VIB DELAY", true, 1, 0x0A, 0, 127, 64);
    addControl ("CUTOFF",   true, 1, 0x20, 0, 127, 64);
    addControl ("RESO",     true, 1, 0x21, 0, 127, 64);
    addControl ("ATTACK",   true, 1, 0x63, 0, 127, 64);
    addControl ("DECAY",    true, 1, 0x64, 0, 127, 64);
    addControl ("RELEASE",  true, 1, 0x66, 0, 127, 64);

    updateLabels();
}

RpnPanel::~RpnPanel()
{
    for (auto* b : { &channelButton, &drumChannelButton, &nullButton })
        b->setLookAndFeel (nullptr);

    for (auto& d : drums)
    {
        for (auto* b : { &d->paramButton, &d->noteButton, &d->noteDown, &d->noteUp })
            b->setLookAndFeel (nullptr);
        d->fader->setLookAndFeel (nullptr);
    }

    for (auto& c : controls)
        c->fader->setLookAndFeel (nullptr);
}

void RpnPanel::addControl (const juce::String& label, bool nrpn, int msb, int lsb, int lo, int hi, int def)
{
    auto c = std::make_unique<Control>();
    c->label = label;
    c->nrpn = nrpn;
    c->msb = msb;
    c->lsb = lsb;
    c->fader = std::make_unique<Fader> (lo, hi, def);
    c->fader->setLookAndFeel (look.get());

    auto* raw = c.get();
    c->fader->onValueChange = [this, raw] { sendSequence (channel, raw->nrpn, raw->msb, raw->lsb, (int) raw->fader->getValue()); };
    addAndMakeVisible (*c->fader);
    controls.push_back (std::move (c));
}

void RpnPanel::addDrumStrip (int param, int note)
{
    auto d = std::make_unique<DrumStrip>();
    d->param = param;
    d->note = note;
    auto* raw = d.get();

    auto setup = [this] (juce::TextButton& b, const juce::String& tip)
    {
        b.setTooltip (tip);
        b.setLookAndFeel (look.get());
        addAndMakeVisible (b);
    };

    setup (d->paramButton, "Parametre de l'instrument de batterie (MSB du NRPN)");
    d->paramButton.onClick = [this, raw] { showDrumParamMenu (*raw); };
    setup (d->noteButton, "Instrument de batterie : sa note (LSB du NRPN)");
    d->noteButton.onClick = [this, raw] { showDrumNoteMenu (*raw); };
    setup (d->noteDown, "Note precedente");
    d->noteDown.setButtonText (juce::String::fromUTF8 ("\xe2\x88\x92"));   // a real minus sign, as wide as the plus
    d->noteDown.onClick = [this, raw] { raw->note = juce::jmax (0, raw->note - 1); updateLabels(); };
    setup (d->noteUp, "Note suivante");
    d->noteUp.setButtonText ("+");
    d->noteUp.onClick = [this, raw] { raw->note = juce::jmin (127, raw->note + 1); updateLabels(); };

    d->fader = std::make_unique<Fader> (0, 127, 64);
    d->fader->setLookAndFeel (look.get());
    d->fader->onValueChange = [this, raw]
    {
        sendSequence (drumChannel, true, drumParams()[(size_t) raw->param].msb, raw->note, (int) raw->fader->getValue());
    };
    addAndMakeVisible (*d->fader);
    drums.push_back (std::move (d));
}

void RpnPanel::followEngine()
{
    if (! readValue)
        return;

    for (auto& c : controls)
        moveFaderTowards (*c->fader, readValue (c->nrpn ? 2 : 1, channel, c->msb, c->lsb));

    for (auto& d : drums)
        moveFaderTowards (*d->fader, readValue (3, drumChannel, drumParams()[(size_t) d->param].msb, d->note));
}

void RpnPanel::sendSequence (int ch, bool nrpn, int msb, int lsb, int value)
{
    const auto status = (juce::uint8) (0xB0 | (ch & 0x0F));
    std::vector<std::array<juce::uint8, 3>> messages {
        { status, (juce::uint8) (nrpn ? 99 : 101), (juce::uint8) (msb & 0x7F) },
        { status, (juce::uint8) (nrpn ? 98 : 100), (juce::uint8) (lsb & 0x7F) },
        { status, 6, (juce::uint8) (value & 0x7F) } };

    if (nullButton.getToggleState())
    {
        messages.push_back ({ status, 101, 127 });
        messages.push_back ({ status, 100, 127 });
    }

    juce::StringArray shown;

    for (const auto& m : messages)
    {
        if (send)
            send (m.data(), 3);

        shown.add (juce::String::toHexString ((int) m[0]).toUpperCase() + " " + hex2 (m[1]) + " " + hex2 (m[2]));
    }

    lastSent = shown.joinIntoString ("\n");
    repaint();
}

juce::String RpnPanel::getUiState() const
{
    // "channel,drumChannel,rpnNull;param:note,param:note..."
    juce::StringArray strips;
    for (const auto& d : drums)
        strips.add (juce::String (d->param) + ":" + juce::String (d->note));
    return juce::String (channel) + "," + juce::String (drumChannel) + "," + (nullButton.getToggleState() ? "1" : "0")
         + ";" + strips.joinIntoString (",");
}

void RpnPanel::setUiState (const juce::String& text)
{
    const auto parts = juce::StringArray::fromTokens (text, ";", "");
    if (parts.size() != 2)
        return;

    const auto head = juce::StringArray::fromTokens (parts[0], ",", "");
    if (head.size() == 3)
    {
        channel = juce::jlimit (0, 15, head[0].getIntValue());
        drumChannel = juce::jlimit (0, 15, head[1].getIntValue());
        nullButton.setToggleState (head[2].getIntValue() != 0, juce::dontSendNotification);
    }

    const auto strips = juce::StringArray::fromTokens (parts[1], ",", "");
    for (size_t i = 0; i < drums.size() && (int) i < strips.size(); ++i)
    {
        const auto pn = juce::StringArray::fromTokens (strips[(int) i], ":", "");
        if (pn.size() == 2)
        {
            drums[i]->param = juce::jlimit (0, (int) drumParams().size() - 1, pn[0].getIntValue());
            drums[i]->note = juce::jlimit (0, 127, pn[1].getIntValue());
        }
    }

    updateLabels();
}

void RpnPanel::updateLabels()
{
    channelButton.setButtonText ("CANAL " + juce::String (channel + 1));
    drumChannelButton.setButtonText ("CANAL " + juce::String (drumChannel + 1));

    for (auto& d : drums)
    {
        const auto& p = drumParams()[(size_t) d->param];
        d->paramButton.setButtonText (hex2 (p.msb) + " " + juce::String (p.name).toUpperCase());
        d->noteButton.setButtonText (juce::String (d->note));

        const auto name = drumName (d->note);
        d->noteButton.setTooltip ("Instrument de batterie : sa note (LSB du NRPN) - " + noteName (d->note)
                                  + (name.isNotEmpty() ? " " + name : juce::String()));
    }

    repaint();
}

void RpnPanel::showChannelMenu (juce::TextButton& target, std::function<void (int)> done)
{
    juce::PopupMenu menu;
    menu.setLookAndFeel (look.get());

    for (int ch = 0; ch < 16; ++ch)
        menu.addItem (ch + 1, "Canal " + juce::String (ch + 1));

    juce::Component::SafePointer<RpnPanel> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target), [safe, done] (int result)
    {
        if (safe == nullptr || result <= 0)
            return;

        done (result - 1);
        safe->updateLabels();
    });
}

void RpnPanel::showDrumParamMenu (DrumStrip& strip)
{
    juce::PopupMenu menu;
    menu.setLookAndFeel (look.get());

    const auto& list = drumParams();
    for (size_t i = 0; i < list.size(); ++i)
        menu.addItem ((int) i + 1, "MSB " + hex2 (list[i].msb) + "  " + list[i].name, true, (int) i == strip.param);

    juce::Component::SafePointer<RpnPanel> safe (this);
    auto* raw = &strip;
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&strip.paramButton), [safe, raw] (int result)
    {
        if (safe == nullptr || result <= 0)
            return;

        raw->param = result - 1;
        safe->updateLabels();
    });
}

void RpnPanel::showDrumNoteMenu (DrumStrip& strip)
{
    juce::PopupMenu menu;
    menu.setLookAndFeel (look.get());

    for (int n = 35; n <= 81; ++n)
        menu.addItem (n + 1, juce::String (n) + "  " + noteName (n) + "  " + drumName (n), true, n == strip.note);

    juce::Component::SafePointer<RpnPanel> safe (this);
    auto* raw = &strip;
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&strip.noteButton), [safe, raw] (int result)
    {
        if (safe == nullptr || result <= 0)
            return;

        raw->note = result - 1;
        safe->updateLabels();
    });
}

void RpnPanel::showIncoming (const SysExMonitor::Entry& e)
{
    if (e.size < 3 || (e.data[0] & 0xF0) != 0xB0)
        return;

    const int ch = e.data[0] & 0x0F, cc = e.data[1] & 0x7F, value = e.data[2] & 0x7F;
    auto& sel = incoming[(size_t) ch];

    switch (cc)
    {
        case 101: sel.nrpn = false; sel.msb = value; return;
        case 100: sel.nrpn = false; sel.lsb = value; return;
        case 99:  sel.nrpn = true;  sel.msb = value; return;
        case 98:  sel.nrpn = true;  sel.lsb = value; return;
        case 6:   break;
        default:  return;
    }

    if (ch == channel)
        for (auto& c : controls)
            if (c->nrpn == sel.nrpn && c->msb == sel.msb && c->lsb == sel.lsb)
                c->fader->setValue (value, juce::dontSendNotification);

    // a drum strip showing that parameter of that note follows
    if (ch == drumChannel && sel.nrpn)
        for (auto& d : drums)
            if (drumParams()[(size_t) d->param].msb == sel.msb && d->note == sel.lsb)
                d->fader->setValue (value, juce::dontSendNotification);
}

juce::Rectangle<int> RpnPanel::faderSlot (int index) const
{
    auto area = getLocalBounds().reduced (margin, 10).translated (0, -6).withTrimmedBottom (2);
    area.removeFromTop (FrontPanel::titleHeight + 18);   // title, subtitle, group titles and labels

    int x = area.getX() + leftWidth + index * slot;
    if (index >= 3)
        x += groupGap;                   // the part NRPN after the RPN

    return { x, area.getY(), slot, area.getHeight() };
}

void RpnPanel::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().reduced (margin, 10).translated (0, -6);

    FrontPanel::paintSectionTitle (g, "RPN / NRPN", area);

    // The drum group sits a little higher than the others: its strips are taller.
    const int titleY = area.getY() - 3, labelY = titleY + 17;
    const int drumTitleY = titleY - 7, drumLabelY = labelY - 9;

    // Group titles
    g.setFont (Skin::font (14.5f, Skin::Weight::extraBold));
    auto title = [&g] (const juce::String& t, int x, int y, int w)
    {
        Skin::paintPrint (g, t, juce::Rectangle<int> (x, y, w, 14).toFloat(), juce::Justification::centredLeft);
    };

    const auto rpnX = faderSlot (0).getX(), partX = faderSlot (3).getX();
    const int drumX = faderSlot (10).getRight() + groupGap;
    title ("RPN  (CC101 / 100)", rpnX, titleY, 3 * slot + groupGap);
    title ("NRPN PARTIE  (CC99 = 01, CC98)", partX, titleY, 8 * slot);
    title ("NRPN BATTERIE  (CC99 = parametre, CC98 = note)", drumX, drumTitleY, numDrums * (drumWidth + drumGap));

    // Fader labels
    auto label = [&g] (const juce::String& t, juce::Rectangle<int> r)
    {
        g.setColour (juce::Colours::black.withAlpha (0.85f));
        g.drawFittedText (t, r.translated (0, 1), juce::Justification::centred, 1, 0.8f);
        g.setColour (Skin::printDim);
        g.drawFittedText (t, r, juce::Justification::centred, 1, 0.8f);
    };

    g.setFont (Skin::font (10.8f, Skin::Weight::extraBold));
    for (size_t i = 0; i < controls.size(); ++i)
    {
        const auto& c = *controls[i];
        const auto x = faderSlot ((int) i).getX();
        label (c.label, { x - 4, labelY, slot + 8, 12 });
    }

    g.setFont (Skin::font (14.5f, Skin::Weight::extraBold));
    auto leftLabel = [&g] (const juce::String& t, juce::Rectangle<int> over)
    {
        Skin::paintPrint (g, t, over.withHeight (13).translated (2, -15).toFloat(), juce::Justification::centredLeft);
    };

    leftLabel ("CANAL", channelButton.getBounds());
    leftLabel ("CANAL BATTERIE", drumChannelButton.getBounds().withWidth (130));

    // each drum strip: its labels, and the instrument of its note in the GM drum map
    for (size_t i = 0; i < drums.size(); ++i)
    {
        const auto& d = *drums[i];
        const auto x = d.paramButton.getX();
        g.setFont (Skin::font (10.8f, Skin::Weight::extraBold));
        label ("BATTERIE " + juce::String ((int) i + 1), { x, drumLabelY, drumWidth, 12 });

        g.setFont (Skin::font (11.5f, Skin::Weight::bold));
        const auto name = noteName (d.note) + (drumName (d.note).isNotEmpty() ? " " + drumName (d.note) : juce::String());
        label (name, { x - 4, d.noteButton.getBottom() + 3, drumWidth + 8, 12 });
    }

    // Help and the last sequence sent
    g.setFont (Skin::font (12.5f, Skin::Weight::semiBold));
    auto help = juce::Rectangle<int> (channelButton.getX(), drumChannelButton.getBottom() + 5, leftWidth - 4, 13);

    if (lastSent.isNotEmpty())
    {
        Skin::paintPrint (g, "Dernier envoi :", help.toFloat(), juce::Justification::centredLeft, Skin::printDim);
        help.translate (0, 13);
        g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 10.5f, juce::Font::bold)));
        g.setColour (lcdGreen.withAlpha (0.9f));

        // up to five messages (with RPN NUL): two columns of three lines
        const auto lines = juce::StringArray::fromLines (lastSent);
        const int columnWidth = help.getWidth() / 2;

        for (int i = 0; i < lines.size(); ++i)
            g.drawText (lines[i], help.translated ((i / 3) * columnWidth, (i % 3) * 11).withWidth (columnWidth),
                        juce::Justification::centredLeft, false);
    }
}

void RpnPanel::resized()
{
    auto area = getLocalBounds().reduced (margin, 10).translated (0, -6).withTrimmedBottom (2);
    area.removeFromTop (FrontPanel::titleHeight + 18);

    auto left = area.withWidth (leftWidth).withTrimmedTop (6);
    channelButton.setBounds (left.removeFromTop (25).withWidth (94).translated (4, 0));
    left.removeFromTop (8);
    nullButton.setBounds (left.removeFromTop (25).withWidth (94).translated (4, 0));
    left.removeFromTop (22);
    drumChannelButton.setBounds (left.removeFromTop (25).withWidth (94).translated (4, 0));

    for (size_t i = 0; i < controls.size(); ++i)
        controls[i]->fader->setBounds (faderSlot ((int) i).reduced (4, 0));

    int x = faderSlot (10).getRight() + groupGap;

    for (auto& d : drums)
    {
        auto strip = area.withX (x).withWidth (drumWidth).withTrimmedTop (-4);
        x += drumWidth + drumGap;

        d->paramButton.setBounds (strip.removeFromTop (22));
        strip.removeFromTop (4);
        auto noteRow = strip.removeFromTop (23);
        d->noteDown.setBounds (noteRow.removeFromLeft (23));
        d->noteUp.setBounds (noteRow.removeFromRight (23));
        d->noteButton.setBounds (noteRow.reduced (3, 0));
        strip.removeFromTop (17);   // the instrument's name
        d->fader->setBounds (strip.withSizeKeepingCentre (slot - 8, strip.getHeight()));
    }
}
