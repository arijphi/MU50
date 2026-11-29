#include "PluginProcessor.h"
#include "PluginEditor.h"

MU50EmuProcessor::MU50EmuProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    loadSoundFont();
    openMidiPorts();
}

juce::File MU50EmuProcessor::getSoundFontFolder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Application Support/MU50Emu");
}

void MU50EmuProcessor::loadSoundFont()
{
    // First .sf2 found (alphabetical order) in the MU50Emu folder, then in the
    // standard macOS sound bank folder.
    const juce::File folders[] = {
        getSoundFontFolder(),
        juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Sounds/Banks")
    };

    for (const auto& folder : folders)
    {
        auto files = folder.findChildFiles (juce::File::findFiles, false, "*.sf2");
        files.sort();

        for (const auto& f : files)
            if (engine.load (f))
                return;
    }
}

juce::String MU50EmuProcessor::getSoundFontStatus() const
{
    if (engine.isLoaded())
        return "Banque de sons : " + engine.getSoundFontName();

    return "Aucune banque de sons : placez un fichier .sf2 dans " + getSoundFontFolder().getFullPathName();
}

void MU50EmuProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
}

MU50EmuProcessor::~MU50EmuProcessor()
{
    if (virtualInput != nullptr)
        virtualInput->stop();

    for (auto& in : iacInputs)
        in->stop();
}

void MU50EmuProcessor::openMidiPorts()
{
    // A virtual MIDI input that appears in Logic's MIDI port lists as "MU50 Emu".
    virtualInput = juce::MidiInput::createNewDevice ("MU50 Emu", this);

    if (virtualInput != nullptr)
        virtualInput->start();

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

    if (virtualInput != nullptr)
        names.add (virtualInput->getName() + " (entree virtuelle)");

    for (const auto& in : iacInputs)
        names.add (in->getName());

    return names;
}

bool MU50EmuProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void MU50EmuProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    engine.applyMutes();

    // Messages from the MIDI port and the front panel apply at the start of the block.
    portMidi.drain  ([this] (const juce::uint8* data, int size) { engine.handleMidi (data, size); });
    panelMidi.drain ([this] (const juce::uint8* data, int size) { engine.handleMidi (data, size); });

    // Messages from Logic apply at their exact position in the block.
    int position = 0;

    for (const auto metadata : midi)
    {
        hostMidiEvents.fetch_add (1, std::memory_order_relaxed);

        const int eventPos = juce::jlimit (0, buffer.getNumSamples(), metadata.samplePosition);
        engine.render (buffer, position, eventPos - position);
        position = eventPos;

        const auto* data = metadata.data;
        const int size = metadata.numBytes;

        if (size > 0 && data[0] == 0xF0)
            monitor.push (SysExMonitor::Source::host, data, size);

        engine.handleMidi (data, size);
    }

    engine.render (buffer, position, buffer.getNumSamples() - position);

    // POWER/VOL knob (square law, like a volume pot).
    const float g = outputGain.load();
    buffer.applyGain (g * g * 1.5f);
}

void MU50EmuProcessor::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& msg)
{
    portMidiEvents.fetch_add (1, std::memory_order_relaxed);

    if (msg.isSysEx())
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
