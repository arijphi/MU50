#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include "SysExMonitor.h"
#include "Mu50Engine.h"
#include "RawMidiFifo.h"
#include <limits>

// The MU50 emulator plugin.
//
// MIDI arrives two ways: from Logic (the instrument track) and from a MIDI port
// on the Mac (the plugin's own virtual "MU50 Emu" input, or the IAC bus).
// Logic does not pass region SysEx to instruments, so an External MIDI track
// sending to "MU50 Emu" is the way to drive the emulator with XG SysEx.
class MU50EmuProcessor : public juce::AudioProcessor,
                         private juce::MidiInputCallback
{
public:
    MU50EmuProcessor();
    ~MU50EmuProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "MU50 Emu"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    // Infinite tail: Logic must never put the plugin to sleep, because MIDI and
    // SysEx can arrive at any time through the "MU50 Emu" port, even when the
    // plugin is silent and its own track receives nothing.
    double getTailLengthSeconds() const override { return std::numeric_limits<double>::infinity(); }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    SysExMonitor& getMonitor() noexcept { return monitor; }
    const Mu50Engine& getEngine() const noexcept { return engine; }

    // Where the plugin looks for a General MIDI SoundFont (.sf2).
    static juce::File getSoundFontFolder();
    juce::String getSoundFontStatus() const;

    // Counters shown in the editor, to tell "no MIDI at all" from "MIDI but no SysEx".
    std::atomic<int> hostMidiEvents { 0 };
    std::atomic<int> portMidiEvents { 0 };

    // Names of the MIDI ports the plugin listens to (for display).
    juce::StringArray getListeningPorts() const;

private:
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void openMidiPorts();
    void loadSoundFont();

    SysExMonitor monitor;
    Mu50Engine engine;
    RawMidiFifo portMidi;
    std::unique_ptr<juce::MidiInput> virtualInput;
    std::vector<std::unique_ptr<juce::MidiInput>> iacInputs;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MU50EmuProcessor)
};
