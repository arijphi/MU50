#include <set>
#include <mutex>
#include <algorithm>
#include "PluginProcessor.h"
#include "PluginEditor.h"

// Called by the (patched) JUCE AU wrapper just before each render, on the
// render thread: did Logic deliver audio to the Side Chain input?
namespace
{
    thread_local bool auInputPulled = false;
    thread_local bool auInputSilent = false;
    thread_local bool auInputKnown = false;
}

void mu50SideChainPulled (bool succeeded, bool silent) noexcept;

void mu50SideChainPulled (bool succeeded, bool silent) noexcept
{
    auInputPulled = succeeded;
    auInputSilent = silent;
    auInputKnown = true;
}

MU50EmuProcessor::MU50EmuProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                       .withInput ("Input", juce::AudioChannelSet::stereo(), false))
{
    loadSoundFont();
    openMidiPorts();

    panel.dumpOut = [this] { return sendBulkDump(); };
    panel.onFactorySet = [this] { localOn = true; };
    panel.runDemo = [this] (bool start) { demoRequest = start ? 1 : 2; };
    panel.demoPlaying = [this] { return demoActive.load() || demoRequest.load() == 1; };
}

juce::File MU50EmuProcessor::getSoundFontFolder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Application Support/MU50Emu");
}

void MU50EmuProcessor::loadSoundFont()
{
    // .sf2 files in the MU50Emu folder, then in the standard macOS sound bank
    // folder. A bank with "XG" in its name comes first (real XG voices and
    // kits), then the others in alphabetical order.
    const juce::File folders[] = {
        getSoundFontFolder(),
        juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Sounds/Banks")
    };

    for (const auto& folder : folders)
    {
        auto files = folder.findChildFiles (juce::File::findFiles, false, "*.sf2");
        files.sort();
        std::stable_partition (files.begin(), files.end(), [] (const juce::File& f)
        {
            return f.getFileName().containsIgnoreCase ("XG");
        });

        for (const auto& f : files)
            if (engine.load (f))
            {
                loadGsSoundFont (folders);
                return;
            }
    }
}

void MU50EmuProcessor::loadGsSoundFont (const juce::File* folders)
{
    // TG300B / C/M: a GS-style bank, preferably one with "GS" in its name.
    // loadGs refuses XG-style banks, so the main bank is never taken twice.
    for (int i = 0; i < 2; ++i)
    {
        auto files = folders[i].findChildFiles (juce::File::findFiles, false, "*.sf2");
        files.sort();
        std::stable_partition (files.begin(), files.end(), [] (const juce::File& f)
        {
            return f.getFileNameWithoutExtension().containsIgnoreCase ("GS");
        });

        for (const auto& f : files)
            if (f.getFileNameWithoutExtension() != engine.getSoundFontName() && engine.loadGs (f))
                return;
    }
}

juce::String MU50EmuProcessor::getSoundFontStatus() const
{
    if (engine.isLoaded())
        return "Sound bank: " + engine.getSoundFontName()
             + (engine.hasGsSoundFont() ? "   -   TG300B and C/M modes (GS): " + engine.getGsSoundFontName()
                                        : juce::String ("   -   no GS bank for TG300B and C/M: put one with \"GS\" in its name next to it"));

    return "No sound bank: put a .sf2 file in " + getSoundFontFolder().getFullPathName();
}

void MU50EmuProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    // From now on, half a second without audio counts as "paused by the host"
    // (also when Logic prepares the plugin but never runs it).
    lastProcessMs = juce::jmax ((juce::uint32) 1, juce::Time::getMillisecondCounter());
    inputCopy.setSize (2, juce::jmax (samplesPerBlock, 4096));
    inputCopy.clear();
}

MU50EmuProcessor::~MU50EmuProcessor()
{
    idleApply.stopTimer();
    closeVirtualPorts();

    for (auto& in : iacInputs)
        in->stop();
}

namespace
{
    // The port numbers taken by the MU50 open in this process (Logic loads
    // every instance in the same process, or in one per plugin type).
    std::mutex portNumbersLock;
    std::set<int> portNumbersInUse;
}

void MU50EmuProcessor::closeVirtualPorts()
{
    const juce::ScopedLock sl (portLock);

    if (virtualInput != nullptr)
        virtualInput->stop();

    virtualInput.reset();
    virtualOutput.reset();

    if (portNumber > 0)
    {
        const std::lock_guard<std::mutex> lock (portNumbersLock);
        portNumbersInUse.erase (portNumber);
    }

    portNumber = 0;
}

void MU50EmuProcessor::openVirtualPorts (int wanted)
{
    const juce::ScopedLock sl (portLock);
    closeVirtualPorts();

    {
        // the number asked for if it is free, otherwise the first free one
        const std::lock_guard<std::mutex> lock (portNumbersLock);
        int n = wanted >= 1 && portNumbersInUse.count (wanted) == 0 ? wanted : 1;

        while (portNumbersInUse.count (n) != 0)
            ++n;

        portNumbersInUse.insert (n);
        portNumber = n;
    }

    // A virtual MIDI input that appears in Logic's MIDI port lists as "MU50" (n)...
    virtualInput = juce::MidiInput::createNewDevice (getPortName(), this);

    if (virtualInput != nullptr)
        virtualInput->start();

    // ... and a virtual MIDI output, "MU50 Out" (n), for UTIL > DumpOut and MIDI OUT.
    virtualOutput = juce::MidiOutput::createNewDevice (getOutPortName());
}

void MU50EmuProcessor::openMidiPorts()
{
    openPortsLater.startTimer (400);   // the virtual ports: see openPortsLater
    idleApply.startTimer (100);

    // Every IAC bus ("Gestionnaire IAC" / "IAC Driver") that is enabled on the Mac.
    for (const auto& info : juce::MidiInput::getAvailableDevices())
    {
        if (! info.name.containsIgnoreCase ("IAC"))
            continue;

        if (auto in = juce::MidiInput::openDevice (info.identifier, this))
        {
            in->start();
            iacInputs.push_back (std::move (in));
        }
    }
}

juce::StringArray MU50EmuProcessor::getListeningPorts() const
{
    juce::StringArray names;
    const juce::ScopedLock sl (portLock);

    if (virtualInput != nullptr)
        names.add (virtualInput->getName() + " (virtual input)");

    for (const auto& in : iacInputs)
        names.add (in->getName());

    return names;
}

bool MU50EmuProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in  = layouts.getMainInputChannelSet();

    const bool outOk = out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
    const bool inOk  = in.isDisabled() || in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono();
    return outOk && inOk;
}

void MU50EmuProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    lastProcessMs = juce::jmax ((juce::uint32) 1, juce::Time::getMillisecondCounter());

    // INPUT jack: keep the incoming audio before the buffer is cleared
    // (input and output share the same buffer).
    const int numSamples = buffer.getNumSamples();
    int inputChannels = 0;

    if (getBusCount (true) > 0 && getBus (true, 0)->isEnabled())
    {
        auto in = getBusBuffer (buffer, true, 0);
        inputChannels = juce::jmin (in.getNumChannels(), inputCopy.getNumChannels());

        if (numSamples > inputCopy.getNumSamples())
            inputChannels = 0; // larger block than announced: skip rather than allocate

        float peak = 0.0f;

        for (int ch = 0; ch < inputChannels; ++ch)
        {
            inputCopy.copyFrom (ch, 0, in, ch, 0, numSamples);
            peak = juce::jmax (peak, in.getMagnitude (ch, 0, numSamples));
        }

        inputLevel = juce::jmax (peak, inputLevel.load() * 0.9f);
    }
    else
    {
        inputLevel = 0.0f;
    }

    // Plugged: Logic feeds the Side Chain input with something that is not
    // flagged as silence, or sound arrived in the last 2 seconds.
    if (inputLevel.load() > 0.0003f)
        samplesSinceInputSignal = 0;
    else
        samplesSinceInputSignal = juce::jmin (samplesSinceInputSignal + numSamples, 1 << 30);

    const bool recentSignal = samplesSinceInputSignal < (int) (2.0 * getSampleRate());

    if (auInputKnown)
    {
        sideChainPullOk = auInputPulled;
        sideChainSilentFlag = auInputSilent;
    }

    // In Logic (AU) the host says it directly, so the plug follows the Side Chain
    // menu at once; elsewhere, use the sound itself.
    inputConnected = auInputKnown ? (auInputPulled && ! auInputSilent) : recentSignal;
    auInputKnown = false;

    buffer.clear();

    // A restored project applies even while the unit is off (it is its memory).
    applyPendingSetup();

    if (! powered.load())
    {
        // Switched off: no sound, and incoming MIDI is lost, like on the real unit.
        portMidi.drain  ([] (const juce::uint8*, int) {});
        panelMidi.drain ([] (const juce::uint8*, int) {});
        return;
    }

    engine.applyMutes();

    // Messages from the MIDI port and the front panel apply at the start of the block.
    portMidi.drain  ([this] (const juce::uint8* data, int size) { engine.handleMidi (data, size); });
    panelMidi.drain ([this] (const juce::uint8* data, int size) { engine.handleMidi (data, size, true); });

    // Messages from Logic apply at their exact position in the block.
    int position = 0;

    // UTIL > Demo
    runDemo (buffer, position);

    for (const auto metadata : midi)
    {
        hostMidiEvents.fetch_add (1, std::memory_order_relaxed);

        const int eventPos = juce::jlimit (0, buffer.getNumSamples(), metadata.samplePosition);
        engine.render (buffer, position, eventPos - position);
        position = eventPos;

        const auto* data = metadata.data;
        const int size = metadata.numBytes;

        if (size > 0)
            monitor.push (SysExMonitor::Source::host, data, size);

        // Local Control from Logic: for our on-screen keyboard (the MU50 itself ignores it)
        if (size >= 3 && (data[0] & 0xF0) == 0xB0 && data[1] == 122)
            localOn = data[2] >= 64;

        engine.handleMidi (data, size);
    }

    engine.render (buffer, position, buffer.getNumSamples() - position);

    // Safety: a sound gone wild (inf / NaN) would silence Logic's channel:
    // drop this block and empty the effects.
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        const auto* d = buffer.getReadPointer (ch);
        bool bad = false;

        for (int i = 0; i < numSamples && ! bad; ++i)
            bad = ! std::isfinite (d[i]) || std::abs (d[i]) > 64.0f;

        if (bad)
        {
            buffer.clear();
            engine.clearEffects();
            break;
        }
    }

    // INPUT jack mixed in, before POWER/VOL like on the real unit.
    if (inputChannels > 0)
    {
        const float ig = inputGain.load();
        const float gainIn = ig * ig * 2.0f;

        for (int ch = 0; ch < buffer.getNumChannels() && ch < getMainBusNumOutputChannels(); ++ch)
            buffer.addFrom (ch, 0, inputCopy, juce::jmin (ch, inputChannels - 1), 0, numSamples, gainIn);
    }

    // POWER/VOL knob (square law, like a volume pot).
    const float g = outputGain.load();
    buffer.applyGain (g * g * 1.5f);
}

void MU50EmuProcessor::applyWhileIdle()
{
    // Logic holds this lock while it calls processBlock: never both at once.
    const juce::ScopedLock sl (getCallbackLock());

    if (! audioIdle() || engine.getSoundFontName().isEmpty())
        return;

    applyPendingSetup();

    if (! powered.load())
    {
        portMidi.drain  ([] (const juce::uint8*, int) {});
        panelMidi.drain ([] (const juce::uint8*, int) {});
        return;
    }

    engine.applyMutes();   // mutes, and the resets asked by MODE / UTIL > Init

    auto apply = [this] (const juce::uint8* data, int size, bool fromPanel)
    {
        if (size >= 3 && (data[0] & 0xF0) == 0x90 && data[2] > 0)
            return; // a new note: no sound without audio, and no burst of notes when it comes back

        engine.handleMidi (data, size, fromPanel);
    };

    portMidi.drain  ([&apply] (const juce::uint8* data, int size) { apply (data, size, false); });
    panelMidi.drain ([&apply] (const juce::uint8* data, int size) { apply (data, size, true); });
}

void MU50EmuProcessor::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& msg)
{
    portMidiEvents.fetch_add (1, std::memory_order_relaxed);

    if (msg.getRawDataSize() > 0)
        monitor.push (SysExMonitor::Source::midiPort, msg.getRawData(), msg.getRawDataSize());

    portMidi.push (msg.getRawData(), msg.getRawDataSize());
}

juce::AudioProcessorEditor* MU50EmuProcessor::createEditor()
{
    return new MU50EmuEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MU50EmuProcessor();
}

//==============================================================================
std::vector<std::vector<juce::uint8>> MU50EmuProcessor::buildSetupMessages() const
{
    using Bytes = std::vector<juce::uint8>;
    std::vector<Bytes> out;

    const int dev = engine.deviceNumber.load();
    const auto devByte = (juce::uint8) (0x10 | (dev >= 16 ? 0 : dev));

    auto xg = [&] (int hh, int mm, int ll, std::initializer_list<int> data)
    {
        Bytes b { 0xF0, 0x43, devByte, 0x4C, (juce::uint8) hh, (juce::uint8) mm, (juce::uint8) ll };
        for (auto d : data) b.push_back ((juce::uint8) (d & 0x7F));
        b.push_back (0xF7);
        out.push_back (std::move (b));
    };

    xg (0x00, 0x00, 0x7E, { 0x00 }); // XG System On: start from the defaults

    // System
    xg (0x00, 0x00, 0x00, { engine.getSystemRaw (0), engine.getSystemRaw (1), engine.getSystemRaw (2), engine.getSystemRaw (3) });
    xg (0x00, 0x00, 0x04, { engine.getMasterVolume() });
    xg (0x00, 0x00, 0x06, { engine.getMasterTranspose() });

    // Effects
    for (int ll : { 0x00, 0x20, 0x40 })
        xg (0x02, 0x01, ll, { engine.getEffectRaw (ll), engine.getEffectRaw (ll + 1) });

    for (int ll : { 0x0C, 0x0D, 0x2C, 0x2D, 0x2E, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x5B })
        xg (0x02, 0x01, ll, { engine.getEffectRaw (ll) });

    // Effect type parameters (after the types, which load each type's defaults)
    auto effectRange = [&] (int first, int last)
    {
        for (int ll = first; ll <= last; ++ll)
            xg (0x02, 0x01, ll, { engine.getEffectRaw (ll) });
    };

    effectRange (0x02, 0x0B); effectRange (0x10, 0x15);   // reverb
    effectRange (0x22, 0x2B); effectRange (0x30, 0x35);   // chorus
    effectRange (0x42, 0x55); effectRange (0x70, 0x75);   // variation

    // Parts
    for (int p = 0; p < Mu50Engine::numParts; ++p)
    {
        const auto& pt = engine.getPart (p);

        xg (0x08, p, 0x07, { pt.partMode.load() });
        xg (0x08, p, 0x01, { pt.bankMsb.load() });
        xg (0x08, p, 0x02, { pt.bankLsb.load() });
        xg (0x08, p, 0x03, { pt.program.load() });
        xg (0x08, p, 0x04, { pt.receiveChannel.load() });
        xg (0x08, p, 0x05, { pt.monoPoly.load() });
        xg (0x08, p, 0x08, { pt.noteShift.load() });
        xg (0x08, p, 0x0B, { pt.volume.load() });
        xg (0x08, p, 0x0E, { pt.pan.load() });
        xg (0x08, p, 0x11, { pt.dryLevel.load() });
        xg (0x08, p, 0x12, { pt.chorusSend.load() });
        xg (0x08, p, 0x13, { pt.reverbSend.load() });
        xg (0x08, p, 0x14, { pt.variationSend.load() });
        xg (0x08, p, 0x09, { engine.getPartRaw (p, 0x09), engine.getPartRaw (p, 0x0A) });

        // Every other part parameter, in one message per run of addresses
        // (the bytes go to consecutive addresses): filter, EG, vibrato, MW,
        // pitch bend, aftertouch, AC1 / AC2, portamento, pitch EG, limits...
        auto rawRange = [&] (int first, int last)
        {
            Bytes b { 0xF0, 0x43, devByte, 0x4C, 0x08, (juce::uint8) p, (juce::uint8) first };
            for (int ll = first; ll <= last; ++ll)
                b.push_back ((juce::uint8) (engine.getPartRaw (p, ll) & 0x7F));
            b.push_back (0xF7);
            out.push_back (std::move (b));
        };

        rawRange (0x00, 0x00);
        rawRange (0x06, 0x06);
        rawRange (0x0C, 0x0D);
        rawRange (0x0F, 0x10);
        rawRange (0x15, 0x6E);

        // Expression is a controller of the part's MIDI channel
        const int ch = pt.receiveChannel.load();

        if (ch < 16 && engine.soundMode.load() != Mu50Engine::performMode)
            out.push_back ({ (juce::uint8) (0xB0 | ch), 0x0B, (juce::uint8) pt.expression.load() });
    }

    // Drum Setup: only the drum notes settings that were changed.
    for (int setup = 0; setup < 2; ++setup)
        for (int note = 0; note < 128; ++note)
            for (int ll = 0; ll < Mu50Engine::numDrumParams; ++ll)
                if (const int v = engine.getDrumRaw (setup, note, ll); v != Mu50Engine::drumDefault (note, ll))
                    xg (0x30 + setup, note, ll, { v });

    return out;
}

const char* MU50EmuProcessor::uiTextAttribute (int i)
{
    static const char* const names[numUiTexts] = { "chordScale", "quickSysex", "keyboardUi", "mixerUi", "rpnUi", "monitorUi" };
    return names[juce::jlimit (0, (int) numUiTexts - 1, i)];
}

void MU50EmuProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::XmlElement xml ("MU50Emu");
    xml.setAttribute ("version", JucePlugin_VersionString);
    xml.setAttribute ("outputGain", (double) outputGain.load());
    xml.setAttribute ("inputGain", (double) inputGain.load());
    xml.setAttribute ("powered", powered.load());
    xml.setAttribute ("monitorVisible", monitorVisible.load());
    xml.setAttribute ("keyboardVisible", keyboardVisible.load());
    xml.setAttribute ("mixerVisible", mixerVisible.load());
    xml.setAttribute ("rpnVisible", rpnVisible.load());
    xml.setAttribute ("midiOut", midiOutOn.load());
    for (int i = 0; i < numUiTexts; ++i)
        xml.setAttribute (uiTextAttribute (i), getUiText ((UiText) i));
    xml.setAttribute ("portNumber", portNumber);
    xml.setAttribute ("uiScale", (double) uiScale);
    xml.setAttribute ("deviceNumber", engine.deviceNumber.load());
    xml.setAttribute ("muteMask", (int) engine.muteMask.load());
    xml.setAttribute ("soundModuleMode", panel.getSoundModuleMode());
    xml.setAttribute ("performBank", panel.getPerformBank());
    xml.setAttribute ("performNumber", panel.getPerformNumber());
    xml.setAttribute ("performName", panel.getPerformName());
    xml.setAttribute ("performChannel", engine.performChannel.load());

    static const char* const settingNames[] = { "muteLock", "rcvGmExcl", "rcvSysExcl", "rcvBankSel", "contrast" };

    for (int id = 0; id < Mu50Engine::numSettings; ++id)
        xml.setAttribute (settingNames[id], engine.settings[(size_t) id].load());

    // A project just restored but not applied to the engine yet (no audio
    // since): save its setup as it came, not the engine's defaults.
    juce::String setupText;
    {
        const juce::SpinLock::ScopedLockType sl (setupLock);

        if (setupPending() && restoredSetupText.isNotEmpty())
            setupText = restoredSetupText;
    }

    if (setupText.isEmpty())
    {
        auto build = [this]
        {
            juce::StringArray lines;

            for (const auto& m : buildSetupMessages())
                lines.add (Mu50Panel::toHex (m));

            return lines.joinIntoString ("\n");
        };

        // The engine must not be replaying a recall while it is read: check
        // before and after, and as a last resort hold the audio a moment.
        bool consistent = false;

        for (int attempt = 0; attempt < 3 && ! consistent; ++attempt)
        {
            const int before = appliedSetupGeneration.load();
            const bool busyBefore = applyingSetupNow.load();
            setupText = build();
            consistent = ! busyBefore && ! applyingSetupNow.load() && before == appliedSetupGeneration.load();
        }

        if (! consistent)
        {
            const juce::ScopedLock cl (getCallbackLock());
            setupText = build();
        }
    }

    xml.createNewChildElement ("Setup")->addTextElement (setupText);
    copyXmlToBinary (xml, dest);
}

void MU50EmuProcessor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);

    if (xml == nullptr || ! xml->hasTagName ("MU50Emu"))
        return;

    outputGain = (float) xml->getDoubleAttribute ("outputGain", 0.8);
    inputGain = (float) xml->getDoubleAttribute ("inputGain", 0.7);
    powered = xml->getBoolAttribute ("powered", true);
    monitorVisible = xml->getBoolAttribute ("monitorVisible", false);
    keyboardVisible = xml->getBoolAttribute ("keyboardVisible", false);
    mixerVisible = xml->getBoolAttribute ("mixerVisible", false);
    rpnVisible = xml->getBoolAttribute ("rpnVisible", false);
    midiOutOn = xml->getBoolAttribute ("midiOut", false);
    // (the older "chords" attribute, the chord memory, is gone)
    for (int i = 0; i < numUiTexts; ++i)
        setUiText ((UiText) i, xml->getStringAttribute (uiTextAttribute (i)));

    // the project's ports: the same name as when it was saved, if it is free
    if (const int savedPort = xml->getIntAttribute ("portNumber", 0); savedPort > 0 && savedPort != portNumber)
    {
        openPortsLater.stopTimer();
        openVirtualPorts (savedPort);
    }
    uiScale = juce::jlimit (0.5f, 1.5f, (float) xml->getDoubleAttribute ("uiScale", 1.0));
    engine.deviceNumber = juce::jlimit (0, 16, xml->getIntAttribute ("deviceNumber", 16));
    engine.muteMask = (juce::uint32) xml->getIntAttribute ("muteMask", 0);
    panel.setSoundModuleMode (xml->getIntAttribute ("soundModuleMode", 0));
    panel.setPerformState (xml->getIntAttribute ("performBank", 0), xml->getIntAttribute ("performNumber", 0),
                           xml->getStringAttribute ("performName", "Pno&Str"));
    engine.performChannel = juce::jlimit (0, 16, xml->getIntAttribute ("performChannel", 0));

    static const char* const settingNames[] = { "muteLock", "rcvGmExcl", "rcvSysExcl", "rcvBankSel", "contrast" };

    for (int id = 0; id < Mu50Engine::numSettings; ++id)
        engine.settings[(size_t) id] = xml->getIntAttribute (settingNames[id], Mu50Engine::settingDefault (id));

    // Replay the setup through the engine, in order, on the audio thread.
    // (A state without one still replaces a setup not applied yet.)
    {
        std::vector<std::vector<juce::uint8>> messages;
        const auto* setup = xml->getChildByName ("Setup");
        const auto text = setup != nullptr ? setup->getAllSubText() : juce::String();

        for (const auto& line : juce::StringArray::fromLines (text))
        {
            juce::MemoryBlock bytes;
            bytes.loadFromHexString (line);

            if (bytes.getSize() > 0)
            {
                const auto* b = static_cast<const juce::uint8*> (bytes.getData());
                messages.emplace_back (b, b + bytes.getSize());
            }
        }

        // Panel edits queued before this recall must not override it (the
        // audio thread holds this lock while it reads the queue).
        {
            const juce::ScopedLock cl (getCallbackLock());
            panelMidi.drain ([] (const juce::uint8*, int) {});
        }

        const juce::SpinLock::ScopedLockType sl (setupLock);
        pendingSetup.swap (messages);   // the replaced one is freed here, not on the audio thread
        restoredSetupText = text;
        ++setupGeneration;
    }
}

void MU50EmuProcessor::applyPendingSetup() noexcept
{
    if (! setupPending())
        return;

    int generation = 0;
    {
        const juce::SpinLock::ScopedTryLockType tl (setupLock);

        if (! tl.isLocked())
            return;   // setState is writing it: next block

        applyingSetup.swap (pendingSetup);   // no allocation: the vectors trade their buffers
        generation = setupGeneration.load();
        applyingSetupNow = true;
    }

    for (const auto& m : applyingSetup)
        engine.handleMidi (m.data(), (int) m.size(), true);

    appliedSetupGeneration = generation;   // only now does a save read the engine
    applyingSetupNow = false;

    // emptied later on the message thread (setState), never freed here
    for (auto& m : applyingSetup)
        m.resize (0);
}

//==============================================================================
// UTIL > Demo
void MU50EmuProcessor::runDemo (juce::AudioBuffer<float>& buffer, int& position)
{
    const int request = demoRequest.exchange (0);
    const auto xgOn = Mu50Demo::xg (0x00, 0x00, 0x7E, { 0x00 });

    if (request == 1)
    {
        demoBeat = 0.0;
        demoIndex = 0;
        demoActive = true;
    }
    else if (request == 2 && demoActive.load())
    {
        demoActive = false;
        engine.handleMidi (xgOn.data(), (int) xgOn.size(), true);   // silence, back to XG defaults
    }

    if (! demoActive.load())
        return;

    const double samplesPerBeat = getSampleRate() * 60.0 / Mu50Demo::tempo;
    const int numSamples = buffer.getNumSamples();
    const double endBeat = demoBeat + numSamples / samplesPerBeat;

    // Events at their exact place in the block
    while (demoIndex < demoEvents.size() && demoEvents[demoIndex].beat < endBeat)
    {
        const auto& e = demoEvents[demoIndex++];
        const int at = juce::jlimit (position, numSamples,
                                     (int) ((e.beat - demoBeat) * samplesPerBeat));
        engine.render (buffer, position, at - position);
        position = at;
        engine.handleMidi (e.message.data(), (int) e.message.size(), true);
    }

    demoBeat = endBeat;

    if (demoBeat >= Mu50Demo::lengthInBeats())
    {
        demoActive = false;
        engine.render (buffer, position, numSamples - position);
        position = numSamples;
        engine.handleMidi (xgOn.data(), (int) xgOn.size(), true);
    }
}

//==============================================================================
// UTIL > DumpOut
std::vector<std::vector<juce::uint8>> MU50EmuProcessor::buildBulkDump() const
{
    using Bytes = std::vector<juce::uint8>;
    std::vector<Bytes> out;
    const int dev = engine.deviceNumber.load();
    const auto devByte = (juce::uint8) (dev >= 16 ? 0 : dev);

    auto block = [&] (int hh, int mm, int ll, const std::vector<int>& data)
    {
        const int count = (int) data.size();
        Bytes b { 0xF0, 0x43, devByte, 0x4C, (juce::uint8) ((count >> 7) & 0x7F), (juce::uint8) (count & 0x7F),
                  (juce::uint8) hh, (juce::uint8) mm, (juce::uint8) ll };
        int sum = b[4] + b[5] + hh + mm + ll;

        for (int d : data)
        {
            b.push_back ((juce::uint8) (d & 0x7F));
            sum += d & 0x7F;
        }

        b.push_back ((juce::uint8) ((128 - (sum & 0x7F)) & 0x7F));
        b.push_back (0xF7);
        out.push_back (std::move (b));
    };

    // System: master tune, volume, transpose
    {
        std::vector<int> d;
        for (int ll = 0; ll <= 0x06; ++ll)
            d.push_back (engine.getSystemRaw (ll));
        block (0x00, 0x00, 0x00, d);
    }

    // Effect 1: types, parameters, returns, sends, variation connection
    {
        std::vector<int> d;
        for (int ll = 0; ll < 0x76; ++ll)
            d.push_back (engine.getEffectRaw (ll));
        block (0x02, 0x01, 0x00, d);
    }

    // Multi Part, with the values that MIDI controllers change live
    for (int p = 0; p < Mu50Engine::numParts; ++p)
    {
        const auto& pt = engine.getPart (p);
        std::vector<int> d;

        for (int ll = 0; ll < 0x6F; ++ll)
            d.push_back (engine.getPartRaw (p, ll));

        d[0x01] = pt.bankMsb.load();  d[0x02] = pt.bankLsb.load();  d[0x03] = pt.program.load();
        d[0x04] = pt.receiveChannel.load();  d[0x05] = pt.monoPoly.load();  d[0x07] = pt.partMode.load();
        d[0x08] = pt.noteShift.load();  d[0x0B] = pt.volume.load();  d[0x0E] = pt.pan.load();
        d[0x11] = pt.dryLevel.load();  d[0x12] = pt.chorusSend.load();  d[0x13] = pt.reverbSend.load();
        d[0x14] = pt.variationSend.load();
        block (0x08, p, 0x00, d);
    }

    // Drum Setup 1 and 2: the notes that differ from the kit's defaults
    for (int setup = 0; setup < 2; ++setup)
        for (int note = 0; note < 128; ++note)
        {
            bool changed = false;
            std::vector<int> d;

            for (int ll = 0; ll < Mu50Engine::numDrumParams; ++ll)
            {
                const int v = engine.getDrumRaw (setup, note, ll);
                changed = changed || v != Mu50Engine::drumDefault (note, ll);
                d.push_back (v);
            }

            if (changed)
                block (0x30 + setup, note, 0x00, d);
        }

    return out;
}

juce::String MU50EmuProcessor::sendBulkDump()
{
    const auto dump = buildBulkDump();

    // MIDI out: Logic can record it from "MU50 Out" on a MIDI track.
    const juce::ScopedLock sl (portLock);

    if (virtualOutput != nullptr)
        for (const auto& m : dump)
            virtualOutput->sendMessageNow (juce::MidiMessage (m.data(), (int) m.size()));

    // ... and a .syx file, to keep or to send to another XG unit.
    const auto folder = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("MU50 Dumps");
    folder.createDirectory();
    const auto file = folder.getChildFile ("MU50 " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ".syx");

    juce::MemoryOutputStream data;

    for (const auto& m : dump)
        data.write (m.data(), m.size());

    file.replaceWithData (data.getData(), data.getDataSize());

    // The monitor shows the first block.
    if (! dump.empty())
        monitor.push (SysExMonitor::Source::panel, dump.front().data(), (int) dump.front().size());

    return juce::String ((int) dump.size()) + " blocks -> " + (virtualOutput != nullptr ? getOutPortName() : juce::String ("file")) + "\n"
         + "Documents/MU50 Dumps";
}
