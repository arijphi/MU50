#include "PluginEditor.h"
#include "Mu50Manual.h"
#include <algorithm>

namespace
{
    const char* const kindLabels[] = { "Notes", "CC", "Prog", "Pitch", "AT", "SysEx", "Other" };
    const char* const kindTips[] = { "Note On / Note Off", "Controllers (CC 0-127)", "Program Change",
                                     "Pitch Bend", "Aftertouch (channel and polyphonic)",
                                     "System exclusive F0 ... F7 (XG, GM, GS...)", "System messages (clock, Start/Stop...)" };
    const char* const sourceLabels[] = { "Logic", "Port", "Panel", "Keys" };
    const char* const sourceTips[] = { "Messages sent by the Logic track", "Messages received on a MIDI port (MU50, IAC...)",
                                       "Messages made by the front panel buttons",
                                       "Messages played on the keyboard" };
    const char* const sourceShort[] = { "LOG ", "PORT", "PNL ", "KEYS" };

    juce::Font lcdFont() { return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::bold)); }
}

// The current value of what a fader of the MIXEUR or RPN / NRPN fold-outs
// sends, read back from the engine: kind 0 = CC (a), 1 = RPN (a, b),
// 2 = NRPN (a, b), 3 = drum NRPN (a = parameter, b = note). -1: not known.
static int readEngineValue (const Mu50Engine& engine, int kind, int ch, int a, int b)
{
    int p = -1;

    for (int i = 0; i < Mu50Engine::numParts; ++i)
        if (engine.getPart (i).receiveChannel.load() == ch && (kind != 3 || engine.getPart (i).isDrum()))
        {
            p = i;
            break;
        }

    if (p < 0)
        return -1;

    const auto& part = engine.getPart (p);
    auto raw = [&engine, p] (int ll) { return engine.getPartRaw (p, ll); };

    switch (kind)
    {
        case 0:
            if (a == raw (0x59)) return engine.getAc1 (p);
            if (a == raw (0x60)) return engine.getAc2 (p);

            switch (a)
            {
                case 0:  return part.bankMsb.load();
                case 32: return part.bankLsb.load();
                case 1:  return engine.getModWheel (p);
                case 5:  return raw (0x68);
                case 7:  return part.volume.load();
                case 10: return part.pan.load();
                case 11: return part.expression.load();
                case 65: return raw (0x67) != 0 ? 127 : 0;
                case 71: return raw (0x19);
                case 72: return raw (0x1C);
                case 73: return raw (0x1A);
                case 74: return raw (0x18);
                case 91: return part.reverbSend.load();
                case 93: return part.chorusSend.load();
                case 94: return part.variationSend.load();
                default: return -1;
            }

        case 1:
            return a == 0 && b == 0 ? juce::jlimit (0, 24, raw (0x23) - 0x40) : -1;

        case 2:
            if (a != 1) return -1;
            switch (b)
            {
                case 0x08: return raw (0x15);
                case 0x09: return raw (0x16);
                case 0x0A: return raw (0x17);
                case 0x20: return raw (0x18);
                case 0x21: return raw (0x19);
                case 0x63: return raw (0x1A);
                case 0x64: return raw (0x1B);
                case 0x66: return raw (0x1C);
                default:   return -1;
            }

        case 3:
        {
            int ll = -1;
            switch (a)
            {
                case 0x14: ll = 0x0B; break;
                case 0x15: ll = 0x0C; break;
                case 0x16: ll = 0x0D; break;
                case 0x17: ll = 0x0E; break;
                case 0x18: ll = 0x00; break;
                case 0x19: ll = 0x01; break;
                case 0x1A: ll = 0x02; break;
                case 0x1C: ll = 0x04; break;
                case 0x1D: ll = 0x05; break;
                case 0x1E: ll = 0x06; break;
                case 0x1F: ll = 0x07; break;
                default: break;
            }
            return ll < 0 ? -1 : engine.getDrumRaw (engine.getDrumSetupOfPart (p), b, ll);
        }

        default:
            return -1;
    }
}

EditorContent::EditorContent (MU50EmuProcessor& p)
    : processor (p),
      frontPanel (p.getPanel(), p.getEngine(), p.outputGain, p.inputGain, p.inputConnected, p.powered),
      keyboard ([&p] (const juce::uint8* bytes, int size) { p.sendFromKeyboard (bytes, size); }),
      mixer ([&p] (const juce::uint8* bytes, int size) { p.sendFromKeyboard (bytes, size); }),
      rpn ([&p] (const juce::uint8* bytes, int size) { p.sendFromKeyboard (bytes, size); })
{
    addAndMakeVisible (frontPanel);

    // Under the unit, the monitor is like an extension of it: same case, buttons, printing.
    look = FrontPanel::makeLook();

    auto makeToggle = [this] (juce::TextButton& b, const juce::String& tip)
    {
        b.setClickingTogglesState (true);
        b.setToggleState (true, juce::dontSendNotification);
        b.setTooltip (tip);
        b.setColour (juce::TextButton::textColourOffId, Skin::keyText.withAlpha (0.8f));
        b.onClick = [this] { filtersChanged(); };
    };

    for (int k = 0; k < numKinds; ++k)
        makeToggle (*kindButtons.add (new juce::TextButton (kindLabels[k])), kindTips[k]);

    for (int s = 0; s < SysExMonitor::numSources; ++s)
        makeToggle (*sourceButtons.add (new juce::TextButton (sourceLabels[s])), sourceTips[s]);

    allButton.setTooltip ("Show everything: all types, all sources, all channels");
    allButton.onClick = [this]
    {
        for (auto* b : kindButtons)   b->setToggleState (true, juce::dontSendNotification);
        for (auto* b : sourceButtons) b->setToggleState (true, juce::dontSendNotification);
        channelFilter = -1;
        filtersChanged();
    };

    channelButton.setTooltip ("Show one MIDI channel only");
    channelButton.onClick = [this] { showChannelMenu(); };

    pauseButton.setClickingTogglesState (true);
    pauseButton.setTooltip ("Freezes the display. Messages are still being recorded.");
    pauseButton.onClick = [this]
    {
        if (! pauseButton.getToggleState())
            scrollOffset = 0;
        repaint (monitorArea);
    };

    copyButton.setTooltip ("Copies the selected line (click in the list), or else all the lines shown");
    copyButton.onClick = [this]
    {
        if (selected != nullptr)
        {
            juce::SystemClipboard::copyTextToClipboard (selected->hex);
            return;
        }

        juce::StringArray text;
        for (auto* line : visibleLines())
            text.add (formatLine (*line).trimEnd());
        juce::SystemClipboard::copyTextToClipboard (text.joinIntoString ("\n"));
    };

    clearButton.onClick = [this]
    {
        history.clear();
        counts.fill (0);
        selected = nullptr;
        scrollOffset = 0;
        startMs = 0.0;
        repaint (monitorArea);
    };

    for (auto* b : monitorButtons())
    {
        b->setLookAndFeel (look.get());
        addAndMakeVisible (b);
    }

    monitorToggle.setLookAndFeel (look.get());
    // A latching key, like the filters: its LED is lit while the monitor is open.
    monitorToggle.setClickingTogglesState (true);
    monitorToggle.setToggleState (processor.monitorVisible, juce::dontSendNotification);
    monitorToggle.setTooltip ("Open or close the MIDI monitor");
    monitorToggle.onClick = [this]
    {
        processor.monitorVisible = monitorToggle.getToggleState();
        updateSize();
    };
    addAndMakeVisible (monitorToggle);

    keyboardToggle.setLookAndFeel (look.get());
    keyboardToggle.setClickingTogglesState (true);
    keyboardToggle.setToggleState (processor.keyboardVisible, juce::dontSendNotification);
    keyboardToggle.setTooltip ("Open or close the keyboard");
    keyboardToggle.onClick = [this]
    {
        processor.keyboardVisible = keyboardToggle.getToggleState();

        if (! processor.keyboardVisible)
            keyboard.releaseAll();

        updateSize();
    };
    addAndMakeVisible (keyboardToggle);
    addChildComponent (keyboard);

    mixerToggle.setLookAndFeel (look.get());
    mixerToggle.setClickingTogglesState (true);
    mixerToggle.setToggleState (processor.mixerVisible, juce::dontSendNotification);
    mixerToggle.setTooltip ("Open or close the controllers");
    mixerToggle.onClick = [this]
    {
        processor.mixerVisible = mixerToggle.getToggleState();
        updateSize();
    };
    addAndMakeVisible (mixerToggle);
    addChildComponent (mixer);

    using U = MU50EmuProcessor;
    uiLinks = {
        { U::chordScale, [this] { return keyboard.getChordsState(); }, [this] (const juce::String& t) { keyboard.setChordsState (t); }, {}, {} },
        { U::quickSysex, [this] { return mixer.getQuickState(); },     [this] (const juce::String& t) { if (t.isNotEmpty()) mixer.setQuickState (t); }, {}, {} },
        { U::keyboardUi, [this] { return keyboard.getUiState(); },     [this] (const juce::String& t) { keyboard.setUiState (t); }, {}, {} },
        { U::mixerUi,    [this] { return mixer.getUiState(); },        [this] (const juce::String& t) { mixer.setUiState (t); }, {}, {} },
        { U::rpnUi,      [this] { return rpn.getUiState(); },          [this] (const juce::String& t) { rpn.setUiState (t); }, {}, {} },
        { U::monitorUi,  [this] { return getMonitorUiState(); },       [this] (const juce::String& t) { setMonitorUiState (t); }, {}, {} } };

    for (auto& l : uiLinks)
    {
        l.defaults = l.get();
        l.shown = processor.getUiText (l.which);
        if (l.shown.isNotEmpty() || l.which == U::chordScale)
            l.set (l.shown);
    }

    keyboard.onChordsChanged = [this] { syncUi(); };
    mixer.onQuickStateChanged = [this] (const juce::String&) { syncUi(); };
    mixer.onUiStateChanged = [this] { syncUi(); };

    // Motorised faders: they follow the engine's values
    auto reader = [this] (int kind, int ch, int a, int b) { return readEngineValue (processor.getEngine(), kind, ch, a, b); };
    mixer.readValue = reader;
    rpn.readValue = reader;

    rpnToggle.setLookAndFeel (look.get());
    rpnToggle.setClickingTogglesState (true);
    rpnToggle.setToggleState (processor.rpnVisible, juce::dontSendNotification);
    rpnToggle.setTooltip ("Open or close the RPN / NRPN panel");
    rpnToggle.onClick = [this]
    {
        processor.rpnVisible = rpnToggle.getToggleState();
        updateSize();
    };
    addAndMakeVisible (rpnToggle);
    addChildComponent (rpn);

    // MIDI OUT: copies what our controls play to the "MU50 Out" port
    midiOutButton.setLookAndFeel (look.get());
    midiOutButton.setButtonText ("MIDI OUT");
    midiOutButton.setClickingTogglesState (true);
    midiOutButton.setToggleState (processor.midiOutOn.load(), juce::dontSendNotification);
    midiOutButton.setTooltip (processor.hasMidiOut()
        ? "Also sends what the keyboard, the controllers and the RPN / NRPN panel play to the MIDI port \"" + processor.getOutPortName() + "\", "
          "to drive another plugin or a synth. Beware: an armed track in Logic listens to every port."
        : juce::String ("MIDI output port unavailable"));
    midiOutButton.onClick = [this] { processor.midiOutOn = midiOutButton.getToggleState(); };
    addAndMakeVisible (midiOutButton);

    // MANUEL: the user manual, opened in the web browser
    manualButton.setLookAndFeel (look.get());
    manualButton.setButtonText ("MANUAL");
    manualButton.setTooltip ("Open the MU50 manual in the web browser (with the list of sounds of the loaded bank)");
    manualButton.onClick = [this]
    {
        if (! Mu50Manual::open (processor.getEngine()))
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "MU50",
                                                    "The manual could not be opened.");
    };
    addAndMakeVisible (manualButton);

    // the six keys of the tray: their LED sits in a little bezel
    for (auto* b : { &keyboardToggle, &mixerToggle, &rpnToggle, &monitorToggle, &midiOutButton, &manualButton })
        b->getProperties().set ("trayKey", true);

    filtersChanged();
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

void EditorContent::syncUi()
{
    for (auto& l : uiLinks)
    {
        // A preset or project recalled while the window is open: the panel shows
        // its settings (else the next change would write the old ones back).
        const auto saved = processor.getUiText (l.which);
        if (saved != l.shown)
        {
            l.shown = saved;
            l.set (saved.isNotEmpty() ? saved : l.defaults);   // an older project: the defaults
        }

        // A setting changed on screen: kept in the processor
        const auto now = l.get();
        if (now != l.shown)
        {
            l.shown = now;
            processor.setUiText (l.which, now);
        }
    }
}

juce::String EditorContent::getMonitorUiState() const
{
    // "kinds;sources;channel": the filters, one 0/1 per button
    juce::String kinds, sources;
    for (auto* b : kindButtons)   kinds << (b->getToggleState() ? "1" : "0");
    for (auto* b : sourceButtons) sources << (b->getToggleState() ? "1" : "0");
    return kinds + ";" + sources + ";" + juce::String (channelFilter);
}

void EditorContent::setMonitorUiState (const juce::String& text)
{
    const auto t = juce::StringArray::fromTokens (text, ";", "");
    if (t.size() != 3)
        return;

    for (int i = 0; i < kindButtons.size() && i < t[0].length(); ++i)
        kindButtons[i]->setToggleState (t[0][i] == '1', juce::dontSendNotification);
    for (int i = 0; i < sourceButtons.size() && i < t[1].length(); ++i)
        sourceButtons[i]->setToggleState (t[1][i] == '1', juce::dontSendNotification);

    channelFilter = juce::jlimit (-1, 15, t[2].getIntValue());
    filtersChanged();
}

EditorContent::~EditorContent()
{
    syncUi();   // a setting changed just before the window closes is kept

    for (auto* b : monitorButtons())
        b->setLookAndFeel (nullptr);

    monitorToggle.setLookAndFeel (nullptr);
    keyboardToggle.setLookAndFeel (nullptr);
    mixerToggle.setLookAndFeel (nullptr);
    rpnToggle.setLookAndFeel (nullptr);
    midiOutButton.setLookAndFeel (nullptr);
    manualButton.setLookAndFeel (nullptr);
}

std::vector<juce::Button*> EditorContent::monitorButtons() const
{
    auto* self = const_cast<EditorContent*> (this);
    std::vector<juce::Button*> list { &self->allButton };

    for (auto* b : kindButtons)   list.push_back (b);
    for (auto* b : sourceButtons) list.push_back (b);

    list.insert (list.end(), { &self->channelButton, &self->pauseButton, &self->copyButton, &self->clearButton });
    return list;
}

void EditorContent::updateSize()
{
    const bool show = processor.monitorVisible;
    monitorToggle.setButtonText (juce::String::fromUTF8 (show ? "MIDI MONITOR  \xe2\x96\xb4" : "MIDI MONITOR  \xe2\x96\xbe"));

    for (auto* b : monitorButtons())
        b->setVisible (show);

    const bool showKeys = processor.keyboardVisible;
    keyboardToggle.setButtonText (juce::String::fromUTF8 (showKeys ? "KEYBOARD  \xe2\x96\xb4" : "KEYBOARD  \xe2\x96\xbe"));
    keyboard.setVisible (showKeys);

    const bool showMixer = processor.mixerVisible;
    mixerToggle.setButtonText (juce::String::fromUTF8 (showMixer ? "CONTROLLERS  \xe2\x96\xb4" : "CONTROLLERS  \xe2\x96\xbe"));
    mixer.setVisible (showMixer);

    const bool showRpn = processor.rpnVisible;
    rpnToggle.setButtonText (juce::String::fromUTF8 (showRpn ? "RPN / NRPN  \xe2\x96\xb4" : "RPN / NRPN  \xe2\x96\xbe"));
    rpn.setVisible (showRpn);

    setSize (FrontPanel::preferredWidth, FrontPanel::preferredHeight + toggleHeight
                                           + (showKeys ? MasterKeyboard::preferredHeight : 0)
                                           + (showMixer ? ControlMixer::preferredHeight : 0)
                                           + (showRpn ? RpnPanel::preferredHeight : 0)
                                           + (show ? monitorHeight : 0));
    resized();

    if (onNativeSizeChanged)
        onNativeSizeChanged();
}

//==============================================================================
bool EditorContent::passes (const Line& line) const noexcept
{
    return kindButtons[(int) line.kind]->getToggleState()
        && sourceButtons[(int) line.source]->getToggleState()
        && (channelFilter < 0 || line.channel == channelFilter);
}

std::vector<const EditorContent::Line*> EditorContent::visibleLines() const
{
    std::vector<const Line*> list;

    for (const auto& line : history)
        if (passes (line))
            list.push_back (&line);

    return list;
}

juce::String EditorContent::formatLine (const Line& line) const
{
    juce::String text;
    text << juce::String ((line.timeMs - startMs) / 1000.0, 3).paddedLeft (' ', 8) << "  "
         << sourceShort[(int) line.source] << "  "
         << line.type.paddedRight (' ', 10) << ' '
         << (line.channel < 0 ? juce::String ("--") : juce::String (line.channel + 1).paddedLeft (' ', 2)) << "  ";

    if (line.kind == SysExMonitor::Kind::sysex || line.kind == SysExMonitor::Kind::other)
        text << line.details;
    else
        text << line.details.paddedRight (' ', 24) << line.hex;

    return text;
}

void EditorContent::filtersChanged()
{
    channelButton.setButtonText (channelFilter < 0 ? juce::String ("Channel: all") : "Channel: " + juce::String (channelFilter + 1));
    scrollOffset = 0;
    selected = nullptr;
    repaint (monitorArea);
}

void EditorContent::showChannelMenu()
{
    juce::PopupMenu menu;
    menu.setLookAndFeel (look.get());
    menu.addItem (1, "All channels", true, channelFilter < 0);
    menu.addSeparator();

    for (int ch = 0; ch < 16; ++ch)
        menu.addItem (ch + 2, "Channel " + juce::String (ch + 1), true, channelFilter == ch);

    juce::Component::SafePointer<EditorContent> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&channelButton), [safe] (int result)
    {
        if (safe == nullptr || result == 0)
            return;

        safe->channelFilter = result - 2;
        safe->filtersChanged();
    });
}

int EditorContent::logRows() const noexcept
{
    return juce::jmax (1, (logArea.getHeight() - 24) / 15 - 1);   // minus the column header
}

void EditorContent::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (! processor.monitorVisible || ! logArea.contains (e.getPosition()))
        return;

    const int total = (int) visibleLines().size();
    const int step = juce::roundToInt (-wheel.deltaY * 20.0f);
    scrollOffset = juce::jlimit (0, juce::jmax (0, total - logRows()), scrollOffset + (step != 0 ? step : (wheel.deltaY > 0 ? -1 : 1)));
    repaint (logArea);
}

void EditorContent::mouseDown (const juce::MouseEvent& e)
{
    if (! processor.monitorVisible || ! logArea.contains (e.getPosition()))
        return;

    const auto lcd = logArea.reduced (16, 12);
    const int row = (e.y - lcd.getY()) / 15 - 1;   // first row is the column header
    const auto list = visibleLines();
    const int index = scrollOffset + row;

    const Line* hit = (row >= 0 && row < logRows() && index < (int) list.size()) ? list[(size_t) index] : nullptr;
    selected = (hit == selected) ? nullptr : hit;
    repaint (logArea);
}

void EditorContent::timerCallback()
{
    bool changed = false;
    keyboard.setLocalOff (! processor.localOn.load());

    // Logic no longer runs the plugin's audio (stopped, track not selected):
    // apply the settings ourselves, and say why there is no sound.
    const bool idle = processor.audioIdle();


    // The panels' settings to the processor, and a recalled project's to the panels
    syncUi();

    frontPanel.setWarning (idle ? "AUDIO PAUSED: SELECT THE TRACK"
                                : ! processor.powered.load() ? juce::String()
                                : ! processor.localOn.load() ? "LOCAL OFF (CC122): KEYBOARD MUTED" : juce::String());

    // (with Local Off, our faders no longer drive the MU50: they stay where they are put)
    if (processor.localOn.load())
    {
        if (processor.mixerVisible) mixer.followEngine();
        if (processor.rpnVisible)   rpn.followEngine();
    }
    frontPanel.setPortLabel ("MIDI PORT: " + processor.getPortName());
    SysExMonitor::Entry incoming;
    const bool frozen = pauseButton.getToggleState() || scrollOffset > 0;

    // The three sources have their own queues: put their messages back in
    // the order they arrived.
    std::vector<SysExMonitor::Entry> fresh;

    while (processor.getMonitor().pop (incoming))
        fresh.push_back (incoming);

    std::stable_sort (fresh.begin(), fresh.end(), [] (const auto& a, const auto& b) { return a.timeMs < b.timeMs; });

    for (const auto& e : fresh)
    {
        // What comes from outside (Logic, a MIDI port) also plays the master keyboard's keys.
        if (processor.keyboardVisible
            && (e.source == SysExMonitor::Source::host || e.source == SysExMonitor::Source::midiPort))
            keyboard.showIncoming (e);

        if (processor.mixerVisible
            && (e.source == SysExMonitor::Source::host || e.source == SysExMonitor::Source::midiPort))
            mixer.showIncoming (e);

        if (processor.rpnVisible
            && (e.source == SysExMonitor::Source::host || e.source == SysExMonitor::Source::midiPort))
            rpn.showIncoming (e);

        Line line;
        line.timeMs = e.timeMs;
        line.source = e.source;
        line.kind = SysExMonitor::kindOf (e);
        line.channel = SysExMonitor::channelOf (e);
        line.type = SysExMonitor::typeName (e);
        line.details = SysExMonitor::details (e);
        line.hex = SysExMonitor::toHex (e);

        if (history.empty() && startMs <= 0.0)
            startMs = e.timeMs;

        ++counts[(size_t) line.kind];

        // Paused or scrolled back: keep the same lines on screen.
        if (frozen && passes (line))
            ++scrollOffset;

        history.push_front (std::move (line));

        while ((int) history.size() > maxHistory)
        {
            if (selected == &history.back())
                selected = nullptr;

            history.pop_back();
        }

        changed = true;
    }
    // Counters change even without SysEx, so refresh the header regularly.
    if (processor.monitorVisible && (changed || ++ticks % 10 == 0))
        repaint (monitorArea);
}

void EditorContent::paint (juce::Graphics& g)
{
    // Below the front panel: the fold-out tab strip and each open section,
    // as separate panels of the same case, with a black gap between them.
    g.fillAll (juce::Colour (0xff050505));
    auto below = getLocalBounds().withTrimmedTop (FrontPanel::preferredHeight);

    // The tray of the fold-out keys
    Skin::paintTray (g, below.withHeight (toggleHeight).withTrimmedTop (2));

    // Screws along the top of each panel, at the bottom too on the last one
    juce::Rectangle<int> lastPanel;

    for (auto area : { keyboardArea, mixerArea, rpnArea, monitorArea })
        if (area.getHeight() > 40)
            lastPanel = area;

    for (auto area : { keyboardArea, mixerArea, rpnArea, monitorArea })
        if (area.getHeight() > 40)
            FrontPanel::paintCase (g, area, area == lastPanel);

    if (! processor.monitorVisible)
        return;

    auto area = monitorArea.reduced (monitorMargin, 10).withTrimmedTop (-8);

    FrontPanel::paintSectionTitle (g, "MIDI MONITOR", area);
    area = area.withTrimmedTop (-5);

    // Status lines, printed like the panel labels
    g.setFont (Skin::font (13.8f, Skin::Weight::semiBold));
    // Two columns: the left one under the subtitle, aligned with it, the
    // right one in the free space beside the title, at the same rows.
    const auto statusTop = area.getY();
    int statusLine = 0;
    auto status = [&] (const juce::String& t)
    {
        const bool right = statusLine >= 2;
        const auto row = juce::Rectangle<int> (area.getX(), statusTop + 13 * (statusLine % 2), area.getWidth(), 13).toFloat();
        Skin::paintPrint (g, t, right ? row.withTrimmedLeft (530.0f) : row.withTrimmedLeft (15.0f).withWidth (510.0f),
                          juce::Justification::centredLeft);
        ++statusLine;
    };

    const auto ports = processor.getListeningPorts();
    status ("Also listening to: " + (ports.isEmpty() ? juce::String ("no MIDI port") : ports.joinIntoString (", ")));

    status ("MIDI events received  -  from Logic: " + juce::String (processor.hostMidiEvents.load())
                    + "   -  from a MIDI port: " + juce::String (processor.portMidiEvents.load()));

    status (processor.getSoundFontStatus());
    status ("Side Chain: linked = " + juce::String (processor.sideChainPullOk.load() ? "yes" : "no")
                    + ", silence flagged = " + juce::String (processor.sideChainSilentFlag.load() ? "yes" : "no")
                    + ", INPUT plug = " + juce::String (processor.inputConnected.load() ? "plugged" : "unplugged"));

    // Labels over the filter groups
    g.setFont (Skin::font (12.5f, Skin::Weight::extraBold));
    auto label = [&g] (const juce::String& t, juce::Button& first, juce::Button& last)
    {
        auto r = first.getBounds().getUnion (last.getBounds()).withHeight (12).translated (2, -12);
        Skin::paintPrint (g, t, r.toFloat(), juce::Justification::centredLeft, Skin::printDim);
    };
    label ("TYPE", *kindButtons.getFirst(), *kindButtons.getLast());
    label ("SOURCE", *sourceButtons.getFirst(), *sourceButtons.getLast());

    paintParts (g, partsArea);

    // The log
    FrontPanel::paintLcdWindow (g, logArea.toFloat().reduced (6.0f));
    auto lcd = logArea.reduced (16, 12);
    g.setFont (lcdFont());
    const auto ink = FrontPanel::lcdInk();

    const auto list = visibleLines();
    const int rows = logRows();
    scrollOffset = juce::jlimit (0, juce::jmax (0, (int) list.size() - 1), scrollOffset);

    g.setColour (ink);
    const juce::String header = juce::String ("Time").paddedLeft (' ', 8) + "  Src   " + juce::String ("Type").paddedRight (' ', 10)
                              + " Ch  " + juce::String ("Data").paddedRight (' ', 24) + "Hex";
    g.drawText (header, lcd.removeFromTop (15), juce::Justification::centredLeft, false);
    g.setColour (ink.withAlpha (0.5f));
    g.fillRect (lcd.removeFromTop (2).withHeight (1));

    if (list.empty())
    {
        g.setColour (ink);
        g.drawText (history.empty() ? "Waiting for MIDI..." : "No message matches the filters",
                    lcd, juce::Justification::centred);
    }

    for (int r = 0; r < rows && scrollOffset + r < (int) list.size(); ++r)
    {
        const auto* line = list[(size_t) (scrollOffset + r)];
        auto row = lcd.removeFromTop (15);

        if (line == selected)
        {
            g.setColour (ink.withAlpha (0.85f));
            g.fillRect (row.expanded (4, 0));
            g.setColour (juce::Colour (0xffa8c45c));
        }
        else
        {
            g.setColour (ink);
        }

        g.drawText (formatLine (*line), row, juce::Justification::centredLeft, true);
    }

    // Under the screens: what is shown, like a status bar
    juce::String foot;
    foot << (int) list.size() << " / " << (int) history.size() << " messages shown";

    if (pauseButton.getToggleState())
        foot << "   -   PAUSED";
    else if (scrollOffset > 0)
        foot << "   -   " << scrollOffset << " newest on top (wheel)";

    foot << "      Notes " << counts[0] << "  CC " << counts[1] << "  Prog " << counts[2] << "  Pitch " << counts[3]
         << "  AT " << counts[4] << "  SysEx " << counts[5] << "  Other " << counts[6];

    g.setFont (Skin::font (12.5f, Skin::Weight::semiBold));
    Skin::paintPrint (g, foot, footerArea.toFloat(), juce::Justification::centredLeft, Skin::printDim);
}

void EditorContent::paintParts (juce::Graphics& g, juce::Rectangle<int> area)
{
    FrontPanel::paintLcdWindow (g, area.toFloat().reduced (6.0f));

    auto inner = area.reduced (14, 10);
    const int rowHeight = inner.getHeight() / (Mu50Engine::numParts + 1);

    g.setColour (FrontPanel::lcdInk());
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::bold));

    g.drawText ("Pt Ch Bnk Prg Vol Exp Pan Rev Sound", inner.removeFromTop (rowHeight), juce::Justification::centredLeft);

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

void EditorContent::resized()
{
    auto bounds = getLocalBounds();
    frontPanel.setBounds (bounds.removeFromTop (FrontPanel::preferredHeight));
    // The fold-out keys, MIDI OUT and MANUEL, each as wide as on the drawing
    {
        const auto strip = bounds.removeFromTop (toggleHeight);
        constexpr int keyX[] = { 62, 268, 459, 656, 861, 979 };
        constexpr int keyW[] = { 196, 180, 186, 194, 108, 110 };
        juce::Component* keys[] = { &keyboardToggle, &mixerToggle, &rpnToggle, &monitorToggle, &midiOutButton, &manualButton };

        for (int i = 0; i < 6; ++i)
            keys[i]->setBounds (keyX[i], strip.getY() + 9, keyW[i], toggleHeight - 9);
    }

    keyboardArea = bounds.removeFromTop (processor.keyboardVisible ? MasterKeyboard::preferredHeight : 0);
    keyboard.setBounds (keyboardArea);
    mixerArea = bounds.removeFromTop (processor.mixerVisible ? ControlMixer::preferredHeight : 0);
    mixer.setBounds (mixerArea);
    rpnArea = bounds.removeFromTop (processor.rpnVisible ? RpnPanel::preferredHeight : 0);
    rpn.setBounds (rpnArea);
    monitorArea = bounds;

    auto area = monitorArea.reduced (monitorMargin, 10).withTrimmedTop (-8);
    area.removeFromTop (FrontPanel::titleHeight - 5 + 4 * 14 + 7);   // title, subtitle, status lines, group labels

    // Filter row: each key as wide as its name
    auto filters = area.removeFromTop (26).withTrimmedLeft (15);
    allButton.setBounds (filters.removeFromLeft (67).reduced (1, 0));
    filters.removeFromLeft (16);

    const int kindWidths[] = { 67, 57, 64, 64, 54, 65, 66 };
    int i = 0;

    for (auto* b : kindButtons)
    {
        b->setBounds (filters.removeFromLeft (kindWidths[juce::jmin (i++, 6)]).reduced (1, 0));
        filters.removeFromLeft (8);
    }

    filters.removeFromLeft (14);
    const int sourceWidths[] = { 70, 66, 69, 74 };
    i = 0;

    for (auto* b : sourceButtons)
    {
        b->setBounds (filters.removeFromLeft (sourceWidths[juce::jmin (i++, 3)]).reduced (1, 0));
        filters.removeFromLeft (8);
    }

    filters.removeFromLeft (9);
    channelButton.setBounds (filters.removeFromLeft (122).reduced (1, 0));

    area.removeFromTop (10);

    // Bottom row: buttons and the status text
    auto bottom = area.removeFromBottom (34).withTrimmedBottom (8).withTrimmedLeft (2);
    area.removeFromBottom (7);
    pauseButton.setBounds (bottom.removeFromLeft (90).reduced (1, 0));
    bottom.removeFromLeft (9);
    copyButton.setBounds (bottom.removeFromLeft (82).reduced (1, 0));
    bottom.removeFromLeft (10);
    clearButton.setBounds (bottom.removeFromLeft (82).reduced (1, 0));
    bottom.removeFromLeft (16);
    footerArea = bottom;

    // Screens: the log on the left, the 16 parts on the right
    partsArea = area.removeFromRight (405);
    area.removeFromRight (11);
    logArea = area;
}

//==============================================================================
MU50EmuEditor::MU50EmuEditor (MU50EmuProcessor& p)
    : AudioProcessorEditor (&p), processor (p), content (p)
{
    addAndMakeVisible (content);
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);

    // Logic does not always offer its own resizing for AU windows: draw our corner.
    setResizable (true, true);

    content.onNativeSizeChanged = [this] { nativeSizeChanged(); };
    nativeSizeChanged();
}

void MU50EmuEditor::nativeSizeChanged()
{
    const int w = content.getWidth(), h = content.getHeight();
    const float scale = juce::jlimit (minScale, maxScale, processor.uiScale);

    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio ((double) w / (double) h);
        c->setSizeLimits (juce::roundToInt (w * minScale), juce::roundToInt (h * minScale),
                          juce::roundToInt (w * maxScale), juce::roundToInt (h * maxScale));
    }

    setSize (juce::roundToInt (w * scale), juce::roundToInt (h * scale));
    resized();   // the size may be unchanged while the content's height changed
}

void MU50EmuEditor::resized()
{
    if (content.getWidth() <= 0)
        return;

    const float scale = juce::jlimit (minScale, maxScale, (float) getWidth() / (float) content.getWidth());
    processor.uiScale = scale;
    content.setTransform (juce::AffineTransform::scale (scale));
}
