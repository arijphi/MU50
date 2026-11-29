#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include "SysExMonitor.h"

// Step 1 of the MU50 emulator: a silent instrument that shows every SysEx
// message it receives, either from Logic (the track's MIDI) or from a MIDI
// port on the Mac (its own virtual "MU50 Emu" input, or the IAC bus).
class MU50EmuProcessor : public juce::AudioProcessor,
                         private juce::MidiInputCallback
{
public:
    MU50EmuProcessor();
    ~MU50EmuProcessor() override;

    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "MU50 Emu"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    SysExMonitor& getMonitor() noexcept { return monitor; }

    // Counters shown in the editor, to tell "no MIDI at all" from "MIDI but no SysEx".
    std::atomic<int> hostMidiEvents { 0 };
    std::atomic<int> portMidiEvents { 0 };

    // Names of the MIDI ports the plugin listens to (for display).
    juce::StringArray getListeningPorts() const;

private:
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void openMidiPorts();

    SysExMonitor monitor;
    std::unique_ptr<juce::MidiInput> virtualInput;
    std::vector<std::unique_ptr<juce::MidiInput>> iacInputs;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MU50EmuProcessor)
};
