#include "PluginEditor.h"


MU50EmuEditor::MU50EmuEditor (MU50EmuProcessor& p)
    : AudioProcessorEditor (&p), processor (p),
      frontPanel (p.getPanel(), p.getEngine(), p.outputGain, p.inputGain, p.inputConnected, p.powered)
{
    addAndMakeVisible (frontPanel);

    // Under the unit, the monitor is like an extension of it: same case, buttons, printing.
    look = FrontPanel::makeLook();
    copyButton.setLookAndFeel (look.get());
    clearButton.setLookAndFeel (look.get());
    monitorToggle.setLookAndFeel (look.get());

    copyButton.onClick = [this]
    {
        if (lastHex.isNotEmpty())
            juce::SystemClipboard::copyTextToClipboard (lastHex);
    };

    clearButton.onClick = [this]
    {
        lines.clear();
        lastHex.clear();
        repaint();
    };

    addAndMakeVisible (copyButton);
    addAndMakeVisible (clearButton);

    monitorToggle.setClickingTogglesState (false);
    monitorToggle.onClick = [this]
    {
        processor.monitorVisible = ! processor.monitorVisible;
        updateSize();
    };
    addAndMakeVisible (monitorToggle);

    updateSize();
    startTimerHz (20);

    // Never take the keyboard: Return, Space... belong to Logic (transport),
    // and a focused button would otherwise react to them (Return = MUTE/SOLO).
    std::function<void (juce::Component&)> noKeyboard = [&noKeyboard] (juce::Component& c)
    {
        c.setWantsKeyboardFocus (false);
        c.setMouseClickGrabsKeyboardFocus (false);

        for (auto* child : c.getChildren())
            noKeyboard (*child);
    };

    noKeyboard (*this);
}

MU50EmuEditor::~MU50EmuEditor()
{
    copyButton.setLookAndFeel (nullptr);
    clearButton.setLookAndFeel (nullptr);
    monitorToggle.setLookAndFeel (nullptr);
}

void MU50EmuEditor::updateSize()
{
    const bool show = processor.monitorVisible;
    monitorToggle.setButtonText (juce::String::fromUTF8 (show ? "\xe2\x96\xbe Moniteur MIDI" : "\xe2\x96\xb8 Moniteur MIDI"));
    copyButton.setVisible (show);
    clearButton.setVisible (show);
    setSize (FrontPanel::preferredWidth, FrontPanel::preferredHeight + toggleHeight + (show ? monitorHeight : 0));
}

void MU50EmuEditor::timerCallback()
{
    bool changed = false;
    SysExMonitor::Entry e;

    while (processor.getMonitor().pop (e))
    {
        Line line;
        line.source = e.source == SysExMonitor::Source::host     ? "Logic"
                    : e.source == SysExMonitor::Source::midiPort ? "Port MIDI"
                                                                 : "Facade";
        line.hex = SysExMonitor::toHex (e);
        line.description = SysExMonitor::describe (e);

        lastHex = line.hex;
        lines.push_front (std::move (line));

        while ((int) lines.size() > maxLines)
            lines.pop_back();

        changed = true;
    }

    // Counters change even without SysEx, so refresh the header regularly.
    if (processor.monitorVisible && (changed || ++ticks % 10 == 0))
        repaint (monitorArea);
}

void MU50EmuEditor::paint (juce::Graphics& g)
{
    // Below the front panel: a second unit in the same case.
    g.fillAll (juce::Colour (0xff0c0c0d));
    auto below = getLocalBounds().withTrimmedTop (FrontPanel::preferredHeight);

    if (caseTexture.getWidth() != below.getWidth() || caseTexture.getHeight() != below.getHeight())
        caseTexture = FrontPanel::makeCaseTexture (below.getWidth(), below.getHeight());

    FrontPanel::paintCase (g, below, caseTexture);

    if (! processor.monitorVisible)
        return;

    auto area = monitorArea.reduced (24, 8);
    const auto caseText = FrontPanel::caseText();

    g.setFont (FrontPanel::panelFont (17.0f));
    FrontPanel::paintEngraved (g, "MONITEUR MIDI", area.removeFromTop (24).toFloat(), juce::Justification::centredLeft, caseText);
    g.setFont (FrontPanel::panelFont (8.5f, false));
    FrontPanel::paintEngraved (g, "VENUS AUDIO  -  TECHNOLOGY COLLEGE EDITION", area.removeFromTop (12).toFloat(),
                               juce::Justification::centredLeft, caseText.withAlpha (0.8f));
    area.removeFromTop (6);

    // Status lines, printed like the panel labels
    g.setFont (FrontPanel::panelFont (10.5f));
    auto status = [&g, &area, caseText] (const juce::String& t)
    {
        FrontPanel::paintEngraved (g, t, area.removeFromTop (16).toFloat(), juce::Justification::centredLeft, caseText.withAlpha (0.85f));
    };

    const auto ports = processor.getListeningPorts();
    status ("Ecoute aussi : " + (ports.isEmpty() ? juce::String ("aucun port MIDI") : ports.joinIntoString (", ")));

    status ("Evenements MIDI recus  -  depuis Logic : " + juce::String (processor.hostMidiEvents.load())
                    + "   -  depuis un port MIDI : " + juce::String (processor.portMidiEvents.load()));

    status (processor.getSoundFontStatus());
    status ("Side Chain : relie = " + juce::String (processor.sideChainPullOk.load() ? "oui" : "non")
                    + ", silence signalee = " + juce::String (processor.sideChainSilentFlag.load() ? "oui" : "non")
                    + ", fiche INPUT = " + juce::String (processor.inputConnected.load() ? "branchee" : "debranchee"));

    area.removeFromTop (8);
    area.removeFromBottom (46); // buttons

    // Right: the 16 parts as the engine sees them.
    auto partsArea = area.removeFromRight (480);
    area.removeFromRight (12);
    paintParts (g, partsArea);

    FrontPanel::paintLcdWindow (g, area.toFloat().reduced (6.0f));

    auto lcd = area.reduced (16, 12);
    g.setColour (FrontPanel::lcdInk());
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 14.0f, juce::Font::plain));

    if (lines.empty())
    {
        g.drawText ("En attente de SysEx...", lcd, juce::Justification::centred);
        return;
    }

    const int lineHeight = lcd.getHeight() / maxLines;

    for (const auto& line : lines)
    {
        auto row = lcd.removeFromTop (lineHeight);
        juce::String text = "[" + line.source + "] " + line.hex;

        if (line.description.isNotEmpty())
            text << "   " << line.description;

        g.drawText (text, row, juce::Justification::centredLeft, true);
    }
}

void MU50EmuEditor::paintParts (juce::Graphics& g, juce::Rectangle<int> area)
{
    FrontPanel::paintLcdWindow (g, area.toFloat().reduced (6.0f));

    auto inner = area.reduced (14, 10);
    const int rowHeight = inner.getHeight() / (Mu50Engine::numParts + 1);

    g.setColour (FrontPanel::lcdInk());
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.5f, juce::Font::plain));

    g.drawText ("Pt Ca Bnk Prg Vol Exp Pan Rev Son", inner.removeFromTop (rowHeight), juce::Justification::centredLeft);

    const auto& engine = processor.getEngine();

    for (int p = 0; p < Mu50Engine::numParts; ++p)
    {
        const auto& part = engine.getPart (p);
        const int ch = part.receiveChannel.load();
        const int pan = part.pan.load();

        juce::String panText = pan == 0 ? "Rnd" : pan == 64 ? "C" : (pan < 64 ? "L" + juce::String (64 - pan) : "R" + juce::String (pan - 64));

        juce::String line;
        line << juce::String (p + 1).paddedLeft ('0', 2) << ' '
             << (ch > 15 ? juce::String ("--") : juce::String (ch + 1).paddedLeft ('0', 2)) << ' '
             << juce::String (part.isDrum() ? 127 : part.bankLsb.load()).paddedLeft (' ', 3) << ' '
             << juce::String (part.program.load() + 1).paddedLeft (' ', 3) << ' '
             << juce::String (part.volume.load()).paddedLeft (' ', 3) << ' '
             << juce::String (part.expression.load()).paddedLeft (' ', 3) << ' '
             << panText.paddedLeft (' ', 3) << ' '
             << juce::String (part.reverbSend.load()).paddedLeft (' ', 3) << ' '
             << engine.getVoiceName (p);

        g.drawText (line, inner.removeFromTop (rowHeight), juce::Justification::centredLeft, true);
    }
}

void MU50EmuEditor::resized()
{
    auto bounds = getLocalBounds();
    frontPanel.setBounds (bounds.removeFromTop (FrontPanel::preferredHeight));
    monitorToggle.setBounds (bounds.removeFromTop (toggleHeight).reduced (8, 3).withTrimmedLeft (22).withWidth (170));
    monitorArea = bounds;

    auto bottom = monitorArea.reduced (24, 12).removeFromBottom (30).withTrimmedLeft (8);
    copyButton.setBounds (bottom.removeFromLeft (220));
    bottom.removeFromLeft (8);
    clearButton.setBounds (bottom.removeFromLeft (100));
}
