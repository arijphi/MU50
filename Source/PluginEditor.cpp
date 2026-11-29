#include "PluginEditor.h"

namespace
{
    // The monitor continues the unit: brushed case, LCD windows, same printing.
    const juce::Colour lcdInkColour = FrontPanel::lcdInk();
}

MU50EmuEditor::MU50EmuEditor (MU50EmuProcessor& p)
    : AudioProcessorEditor (&p), processor (p),
      frontPanel (p.getPanel(), p.getEngine(), p.outputGain, p.inputGain, p.inputConnected, p.powered)
{
    addAndMakeVisible (frontPanel);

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
    // Below the front panel: the same brushed metal as the case.
    auto below = getLocalBounds().withTrimmedTop (FrontPanel::preferredHeight);

    if (caseTexture.getWidth() != below.getWidth() || caseTexture.getHeight() != below.getHeight())
        caseTexture = FrontPanel::makeCaseTexture (below.getWidth(), below.getHeight());

    g.setOpacity (1.0f);
    g.drawImageAt (caseTexture, below.getX(), below.getY());
    FrontPanel::paintCaseShading (g, below.toFloat());
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRect (below.withHeight (1));

    if (! processor.monitorVisible)
        return;

    auto area = monitorArea.reduced (16, 8);
    const auto caseText = FrontPanel::caseText();

    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    FrontPanel::paintEngraved (g, "MONITEUR MIDI", area.removeFromTop (28).toFloat(), juce::Justification::centredLeft, caseText);

    g.setFont (juce::FontOptions (12.5f));
    g.setColour (caseText.withAlpha (0.8f));

    const auto ports = processor.getListeningPorts();
    g.drawText ("Ecoute aussi : " + (ports.isEmpty() ? juce::String ("aucun port MIDI") : ports.joinIntoString (", ")),
                area.removeFromTop (18), juce::Justification::centredLeft);

    g.drawText ("Evenements MIDI recus  -  depuis Logic : " + juce::String (processor.hostMidiEvents.load())
                    + "   -  depuis un port MIDI : " + juce::String (processor.portMidiEvents.load()),
                area.removeFromTop (18), juce::Justification::centredLeft);

    g.drawText (processor.getSoundFontStatus(), area.removeFromTop (18), juce::Justification::centredLeft);
    g.drawText ("Side Chain : relie = " + juce::String (processor.sideChainPullOk.load() ? "oui" : "non")
                    + ", silence signalee = " + juce::String (processor.sideChainSilentFlag.load() ? "oui" : "non")
                    + ", fiche INPUT = " + juce::String (processor.inputConnected.load() ? "branchee" : "debranchee"),
                area.removeFromTop (18), juce::Justification::centredLeft);

    area.removeFromTop (8);
    area.removeFromBottom (44); // buttons

    // Right: the 16 parts as the engine sees them.
    auto partsArea = area.removeFromRight (480);
    area.removeFromRight (12);
    paintParts (g, partsArea);

    FrontPanel::paintLcdWindow (g, area.toFloat().reduced (6.0f));

    auto lcd = area.reduced (16, 12);
    g.setColour (lcdInkColour);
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

    g.setColour (lcdInkColour);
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
    monitorToggle.setBounds (bounds.removeFromTop (toggleHeight).reduced (8, 3).withWidth (170));
    monitorArea = bounds;

    auto bottom = monitorArea.reduced (16, 8).removeFromBottom (32);
    copyButton.setBounds (bottom.removeFromLeft (220));
    bottom.removeFromLeft (8);
    clearButton.setBounds (bottom.removeFromLeft (100));
}
