#include "FrontPanel.h"

namespace
{
    const juce::Colour bodyColour    { 0xff26272b };
    const juce::Colour bodyEdge      { 0xff3a3b40 };
    const juce::Colour labelColour   { 0xffc9cbd1 };
    const juce::Colour buttonColour  { 0xff4a4c52 };
    const juce::Colour lcdBack       { 0xffa8c46e };
    const juce::Colour lcdInk        { 0xff1b2a10 };
    const juce::Colour lcdFaint      { 0x221b2a10 };

    juce::Font lcdFont (float height, bool bold = false)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), height,
                                              bold ? juce::Font::bold : juce::Font::plain));
    }

    juce::Font labelFont (float height, bool bold = false)
    {
        return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
    }
}

FrontPanel::FrontPanel (Mu50Panel& p, const Mu50Engine& e, std::atomic<float>& outputGain)
    : panel (p), engine (e), gain (outputGain)
{
    lookAndFeel = std::make_unique<juce::LookAndFeel_V4>();
    lookAndFeel->setColour (juce::TextButton::buttonColourId, buttonColour);
    lookAndFeel->setColour (juce::TextButton::buttonOnColourId, buttonColour.brighter (0.3f));
    lookAndFeel->setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    lookAndFeel->setColour (juce::ComboBox::outlineColourId, juce::Colours::black);
    lookAndFeel->setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (0xff9aa0a8));
    lookAndFeel->setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff111214));
    lookAndFeel->setColour (juce::Slider::thumbColourId, juce::Colours::white);
    setLookAndFeel (lookAndFeel.get());

    auto refresh = [this] { repaint (lcdBounds); };

    playButton   = &addButton ("PLAY",      [this, refresh] { panel.pressPlay();     refresh(); });
    utilButton   = &addButton ("UTIL",      [this, refresh] { panel.pressUtil();     refresh(); });
    modeButton   = &addButton ("MODE",      [this, refresh] { panel.pressMode();     refresh(); });
    editButton   = &addButton ("EDIT",      [this, refresh] { panel.pressEdit();     refresh(); });
    effectButton = &addButton ("EFFECT",    [this, refresh] { panel.pressEffect();   refresh(); });
    muteButton   = &addButton ("MUTE/SOLO", [this, refresh] { panel.pressMuteSolo(); refresh(); });
    exitButton   = &addButton ("EXIT",      [this, refresh] { panel.pressExit();     refresh(); });
    enterButton  = &addButton ("ENTER",     [this, refresh] { panel.pressEnter();    refresh(); });

    // A mouse cannot press two buttons at once: Shift + click on a PART button
    // stands for "both PART buttons together" (All Part).
    auto partAction = [this, refresh] (int delta)
    {
        if (juce::ModifierKeys::currentModifiers.isShiftDown())
            panel.pressBothParts();
        else
            panel.pressPart (delta);

        refresh();
    };

    partDown    = &addButton (juce::String::fromUTF8 ("\xe2\x80\x93"), [partAction] { partAction (-1); }, true);
    partUp      = &addButton ("+", [partAction] { partAction (+1); }, true);
    selectLeft  = &addButton (juce::String::fromUTF8 ("\xe2\x97\x80"), [this, refresh] { panel.pressSelect (-1); refresh(); }, true);
    selectRight = &addButton (juce::String::fromUTF8 ("\xe2\x96\xb6"), [this, refresh] { panel.pressSelect (+1); refresh(); }, true);
    valueDown   = &addButton (juce::String::fromUTF8 ("\xe2\x80\x93"), [this, refresh] { panel.pressValue (-1); refresh(); }, true);
    valueUp     = &addButton ("+", [this, refresh] { panel.pressValue (+1); refresh(); }, true);

    partDown->setTooltip ("PART -  (Maj + clic : PART - et + ensemble = All)");
    partUp->setTooltip ("PART +  (Maj + clic : PART - et + ensemble = All)");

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

juce::TextButton& FrontPanel::addButton (const juce::String& text, std::function<void()> action, bool repeats)
{
    auto* b = buttons.add (new juce::TextButton (text));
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
                                   : meters[(size_t) p] * 0.88f;
    }

    repaint (lcdBounds);
}

//==============================================================================
void FrontPanel::resized()
{
    lcdBounds = { 265, 28, 460, 172 };
    copyButton.setBounds (lcdBounds.getRight() - 80, lcdBounds.getBottom() + 8, 80, 24);
    volumeKnob.setBounds (178, 110, 70, 70);

    const int w = 74, h = 28;
    playButton->setBounds   (752, 46, w, h);
    utilButton->setBounds   (836, 46, w, h);
    modeButton->setBounds   (920, 46, w, h);
    editButton->setBounds   (752, 100, w, h);
    effectButton->setBounds (836, 100, w, h);
    muteButton->setBounds   (920, 100, w + 12, h);
    exitButton->setBounds   (1030, 46, 84, h);
    enterButton->setBounds  (1030, 100, 84, h);

    const int y = 178, bw = 40, bh = 30;
    partDown->setBounds    (752, y, bw, bh);
    partUp->setBounds      (796, y, bw, bh);
    selectLeft->setBounds  (872, y, bw, bh);
    selectRight->setBounds (916, y, bw, bh);
    valueDown->setBounds   (1030, y, bw, bh);
    valueUp->setBounds     (1074, y, bw, bh);
}

void FrontPanel::paint (juce::Graphics& g)
{
    auto body = getLocalBounds().toFloat().reduced (4.0f);
    g.setColour (bodyColour);
    g.fillRoundedRectangle (body, 8.0f);
    g.setColour (bodyEdge);
    g.drawRoundedRectangle (body, 8.0f, 2.0f);

    // Name plate
    g.setColour (juce::Colours::white);
    g.setFont (labelFont (30.0f, true));
    g.drawText ("MU50", 24, 18, 120, 34, juce::Justification::centredLeft);
    g.setColour (labelColour);
    g.setFont (labelFont (12.0f));
    g.drawText ("Emu  -  Venus Audio", 26, 50, 200, 16, juce::Justification::centredLeft);
    g.drawText ("TONE GENERATOR", 26, 66, 200, 16, juce::Justification::centredLeft);

    // Jacks and input knob (drawn only: the INPUT section is not emulated)
    auto jack = [&g] (float cx, float cy)
    {
        g.setColour (juce::Colour (0xff111214));
        g.fillEllipse (cx - 13, cy - 13, 26, 26);
        g.setColour (juce::Colour (0xff6b6e75));
        g.drawEllipse (cx - 13, cy - 13, 26, 26, 2.0f);
        g.setColour (juce::Colours::black);
        g.fillEllipse (cx - 5, cy - 5, 10, 10);
    };

    jack (44, 145);
    g.setColour (juce::Colour (0xff9aa0a8));
    g.fillEllipse (82, 133, 24, 24);
    jack (140, 145);

    g.setColour (labelColour);
    g.setFont (labelFont (11.0f, true));
    g.drawText ("INPUT", 24, 168, 100, 14, juce::Justification::centredLeft);
    g.drawText ("PHONES", 118, 168, 60, 14, juce::Justification::centredLeft);
    g.drawText ("POWER/VOL", 176, 184, 80, 14, juce::Justification::centred);

    // Button group labels
    g.drawText ("PART", 752, 160, 84, 14, juce::Justification::centred);
    g.drawText ("SELECT", 872, 160, 84, 14, juce::Justification::centred);
    g.drawText ("VALUE", 1030, 160, 84, 14, juce::Justification::centred);

    g.setFont (labelFont (10.0f));
    g.drawText ("Double-clic sur ENTER : message MIDI du parametre", 752, 214, 360, 14, juce::Justification::centredLeft);

    paintLcd (g, lcdBounds.toFloat());
}

//==============================================================================
void FrontPanel::paintLcd (juce::Graphics& g, juce::Rectangle<float> area)
{
    g.setColour (juce::Colour (0xff0e0f11));
    g.fillRoundedRectangle (area.expanded (6.0f), 6.0f);
    g.setColour (lcdBack);
    g.fillRect (area);

    // Faint pixel grid, like a dot-matrix LCD
    g.setColour (lcdFaint);
    for (float x = area.getX(); x < area.getRight(); x += 3.0f)
        g.drawVerticalLine ((int) x, area.getY(), area.getBottom());

    const auto screen = panel.getScreen();
    auto inner = area.reduced (10.0f, 8.0f);

    g.setColour (lcdInk);

    if (screen.page == Mu50Panel::Page::play)
        paintPlayPage (g, inner, screen);
    else
        paintMessagePage (g, inner, screen);

    // Sound module mode, bottom right
    g.setFont (lcdFont (14.0f, true));
    g.drawText (screen.mode, inner.removeFromBottom (16.0f).removeFromRight (40.0f), juce::Justification::centredRight);
}

void FrontPanel::paintPlayPage (juce::Graphics& g, juce::Rectangle<float> area, const Mu50Panel::Screen& s)
{
    auto meterArea = area.removeFromRight (150.0f);
    paintMeters (g, meterArea.withTrimmedBottom (18.0f));
    area.removeFromRight (8.0f);

    // Line 1: PART, port/channel, mute state
    auto line = area.removeFromTop (26.0f);
    g.setFont (lcdFont (11.0f, true));
    g.drawText ("PART", line.removeFromLeft (34.0f), juce::Justification::bottomLeft);
    g.setFont (lcdFont (22.0f, true));
    g.drawText (s.allPart ? juce::String ("All") : juce::String (s.part + 1).paddedLeft ('0', 2),
                line.removeFromLeft (52.0f), juce::Justification::bottomLeft);

    if (! s.allPart)
    {
        g.setFont (lcdFont (15.0f, true));
        const auto ch = s.receiveChannel > 15 ? juce::String ("off") : juce::String (s.receiveChannel + 1).paddedLeft ('0', 2);
        g.drawText (s.port + ch, line.removeFromLeft (60.0f), juce::Justification::bottomLeft);
    }

    if (s.muteState.isNotEmpty())
    {
        auto tag = line.removeFromRight (52.0f).reduced (0.0f, 3.0f);
        g.fillRect (tag);
        g.setColour (lcdBack);
        g.setFont (lcdFont (13.0f, true));
        g.drawText (s.muteState, tag, juce::Justification::centred);
        g.setColour (lcdInk);
    }

    area.removeFromTop (6.0f);

    if (s.allPart)
    {
        g.setFont (lcdFont (15.0f, true));
        g.drawText ("ALL PART", area.removeFromTop (26.0f), juce::Justification::centredLeft);
        area.removeFromTop (34.0f);
    }
    else
    {
        // Line 2: BANK / PGM# with the arrow cursor
        auto bankLine = area.removeFromTop (22.0f);
        g.setFont (lcdFont (15.0f, true));
        const juce::String arrow = juce::String::fromUTF8 ("\xe2\x96\xb6");
        g.drawText ((s.cursorOnBank ? arrow : juce::String (" ")) + "BANK" + s.bank, bankLine.removeFromLeft (120.0f), juce::Justification::centredLeft);
        g.drawText ((s.cursorOnProgram ? arrow : juce::String (" ")) + "PGM#" + s.program, bankLine.removeFromLeft (120.0f), juce::Justification::centredLeft);

        // Line 3: voice name, big
        g.setFont (lcdFont (30.0f, true));
        g.drawText (s.voiceName, area.removeFromTop (38.0f), juce::Justification::centredLeft);
    }

    // Line 4: selected parameter, value and bar
    auto paramLine = area.removeFromTop (24.0f);
    g.setFont (lcdFont (16.0f, true));
    g.drawText (s.paramName, paramLine.removeFromLeft (86.0f), juce::Justification::centredLeft);
    g.drawText (s.paramValue, paramLine.removeFromLeft (52.0f), juce::Justification::centredRight);

    auto bar = paramLine.reduced (8.0f, 6.0f);
    g.drawRect (bar, 1.0f);

    if (s.paramIsCentred)
    {
        const float centre = bar.getCentreX();
        const float x = bar.getX() + s.paramBar * bar.getWidth();
        g.fillRect (juce::Rectangle<float> (juce::jmin (centre, x), bar.getY(), std::abs (x - centre) + 1.0f, bar.getHeight()));
        g.drawVerticalLine ((int) centre, bar.getY() - 2.0f, bar.getBottom() + 2.0f);
    }
    else
    {
        g.fillRect (bar.withWidth (s.paramBar * bar.getWidth()));
    }
}

void FrontPanel::paintMessagePage (juce::Graphics& g, juce::Rectangle<float> area, const Mu50Panel::Screen& s)
{
    g.setFont (lcdFont (16.0f, true));
    g.drawText (s.messageTitle, area.removeFromTop (26.0f), juce::Justification::centredLeft);
    area.removeFromTop (6.0f);

    // The whole message at once, wrapped by bytes.
    g.setFont (lcdFont (22.0f, true));
    juce::StringArray bytes;
    bytes.addTokens (s.message, " ", "");

    juce::String lineText;
    const int perLine = 9;

    if (s.message.containsChar ('(') || s.page == Mu50Panel::Page::notYet)
    {
        g.setFont (lcdFont (16.0f, true));
        g.drawFittedText (s.message, area.removeFromTop (60.0f).toNearestInt(), juce::Justification::topLeft, 3);
        return;
    }

    for (int i = 0; i < bytes.size(); ++i)
    {
        lineText << bytes[i] << ' ';

        if ((i + 1) % perLine == 0 || i == bytes.size() - 1)
        {
            g.drawText (lineText.trimEnd(), area.removeFromTop (30.0f), juce::Justification::centredLeft);
            lineText.clear();
        }
    }
}

void FrontPanel::paintMeters (juce::Graphics& g, juce::Rectangle<float> area)
{
    const float labelHeight = 12.0f;
    auto bars = area.withTrimmedBottom (labelHeight);
    const float slot = bars.getWidth() / (float) Mu50Engine::numParts;

    g.setFont (lcdFont (8.5f, true));

    for (int p = 0; p < Mu50Engine::numParts; ++p)
    {
        const float x = bars.getX() + slot * (float) p;
        auto column = juce::Rectangle<float> (x + 1.0f, bars.getY(), slot - 2.0f, bars.getHeight());

        // Segmented meter: 12 segments
        const int segments = 12;
        const float segH = column.getHeight() / (float) segments;
        const int lit = juce::roundToInt (meters[(size_t) p] * (float) segments);

        for (int sgm = 0; sgm < segments; ++sgm)
        {
            auto r = juce::Rectangle<float> (column.getX(), column.getBottom() - segH * (float) (sgm + 1) + 1.0f,
                                             column.getWidth(), segH - 1.5f);
            g.setColour (sgm < lit ? lcdInk : lcdFaint);
            g.fillRect (r);
        }

        g.setColour (lcdInk);

        if (p % 2 == 0 || p == 15)
            g.drawText (juce::String (p + 1), juce::Rectangle<float> (x - 3.0f, bars.getBottom(), slot + 6.0f, labelHeight),
                        juce::Justification::centred);
    }
}
