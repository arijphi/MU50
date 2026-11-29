#include "PluginEditor.h"

namespace
{
    const juce::Colour panelColour  { 0xff2b2d31 };
    const juce::Colour lcdColour    { 0xff9fbf6a };
    const juce::Colour lcdInkColour { 0xff1d2a12 };
}

MU50EmuEditor::MU50EmuEditor (MU50EmuProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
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

    setSize (760, 460);
    startTimerHz (20);
}

void MU50EmuEditor::timerCallback()
{
    bool changed = false;
    SysExMonitor::Entry e;

    while (processor.getMonitor().pop (e))
    {
        Line line;
        line.source = e.source == SysExMonitor::Source::host ? "Logic" : "Port MIDI";
        line.hex = SysExMonitor::toHex (e);
        line.description = SysExMonitor::describe (e);

        lastHex = line.hex;
        lines.push_front (std::move (line));

        while ((int) lines.size() > maxLines)
            lines.pop_back();

        changed = true;
    }

    // Counters change even without SysEx, so refresh the header regularly.
    if (changed || ++ticks % 10 == 0)
        repaint();
}

void MU50EmuEditor::paint (juce::Graphics& g)
{
    g.fillAll (panelColour);

    auto area = getLocalBounds().reduced (16);

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText ("MU50 Emu - Etape 1 : test des SysEx", area.removeFromTop (28), juce::Justification::centredLeft);

    g.setFont (juce::FontOptions (13.0f));
    g.setColour (juce::Colours::lightgrey);

    const auto ports = processor.getListeningPorts();
    g.drawText ("Ecoute aussi : " + (ports.isEmpty() ? juce::String ("aucun port MIDI") : ports.joinIntoString (", ")),
                area.removeFromTop (18), juce::Justification::centredLeft);

    g.drawText ("Evenements MIDI recus  -  depuis Logic : " + juce::String (processor.hostMidiEvents.load())
                    + "   -  depuis un port MIDI : " + juce::String (processor.portMidiEvents.load()),
                area.removeFromTop (18), juce::Justification::centredLeft);

    area.removeFromTop (8);
    area.removeFromBottom (44); // buttons

    g.setColour (lcdColour);
    g.fillRoundedRectangle (area.toFloat(), 6.0f);

    auto lcd = area.reduced (12, 8);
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

void MU50EmuEditor::resized()
{
    auto bottom = getLocalBounds().reduced (16).removeFromBottom (32);
    copyButton.setBounds (bottom.removeFromLeft (220));
    bottom.removeFromLeft (8);
    clearButton.setBounds (bottom.removeFromLeft (100));
}
