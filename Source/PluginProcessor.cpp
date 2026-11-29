#include "PluginProcessor.h"
#include "PluginEditor.h"

MU50EmuProcessor::MU50EmuProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    openMidiPorts();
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
    buffer.clear(); // no sound yet in step 1

    for (const auto metadata : midi)
    {
        hostMidiEvents.fetch_add (1, std::memory_order_relaxed);
        const auto msg = metadata.getMessage();

        if (msg.isSysEx())
            monitor.push (SysExMonitor::Source::host, msg.getRawData(), msg.getRawDataSize());
    }
}

void MU50EmuProcessor::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& msg)
{
    portMidiEvents.fetch_add (1, std::memory_order_relaxed);

    if (msg.isSysEx())
        monitor.push (SysExMonitor::Source::midiPort, msg.getRawData(), msg.getRawDataSize());
}

juce::AudioProcessorEditor* MU50EmuProcessor::createEditor()
{
    return new MU50EmuEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MU50EmuProcessor();
}
