#pragma once
#include <array>

#include "Mu50Demo.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include "SysExMonitor.h"
#include "Mu50Engine.h"
#include "RawMidiFifo.h"
#include "Mu50Panel.h"
#include <limits>

// The MU50 emulator plugin.
//
// MIDI arrives two ways: from Logic (the instrument track) and from a MIDI port
// on the Mac (the plugin's own virtual "MU50" input, or the IAC bus).
// Logic does not pass region SysEx to instruments, so an External MIDI track
// sending to "MU50" is the way to drive the emulator with XG SysEx.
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

    const juce::String getName() const override { return "MU50"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    // Infinite tail: Logic must never put the plugin to sleep, because MIDI and
    // SysEx can arrive at any time through the "MU50" port, even when the
    // plugin is silent and its own track receives nothing.
    double getTailLengthSeconds() const override { return std::numeric_limits<double>::infinity(); }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    // Saved with the Logic project: the whole MU50 setup, stored as the XG
    // SysEx messages that rebuild it (like a MIDI setup dump), plus the
    // front panel settings.
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    SysExMonitor& getMonitor() noexcept { return monitor; }

    // The master keyboard plays the MU50 like the front panel does (message thread).
    // CC122 (Local Control) cuts or restores that link, like on a synth with a
    // keyboard: with Local Off, the on-screen controls only show in the monitor.
    // Note offs still go through, so no note is left hanging.
    void sendFromKeyboard (const juce::uint8* bytes, int size)
    {
        monitor.push (SysExMonitor::Source::keyboard, bytes, size);

        // MIDI OUT: a copy to the "MU50 Out" port, to play another plugin or synth
        if (midiOutOn.load() && size > 0)
        {
            const juce::ScopedLock sl (portLock);
            if (virtualOutput != nullptr)
                virtualOutput->sendMessageNow (juce::MidiMessage (bytes, size));
        }

        if (size >= 3 && (bytes[0] & 0xF0) == 0xB0 && bytes[1] == 122)
        {
            localOn = bytes[2] >= 64;
            return;
        }

        const int type = size > 0 ? (bytes[0] & 0xF0) : 0;
        const bool noteOff = size >= 3 && (type == 0x80 || (type == 0x90 && bytes[2] == 0));

        if (localOn || noteOff)
            panelMidi.push (bytes, size);
    }

    // Local Control (CC122): the on-screen keyboard and controls play the MU50.
    std::atomic<bool> localOn { true };

    // MIDI OUT (off by default): what the on-screen controls play is also sent
    // to the virtual port "MU50 Out".
    std::atomic<bool> midiOutOn { false };
    // Settings of the window's panels, kept here so that closing the window
    // or saving the project keeps them. Read and written under a lock: a host
    // may restore a project from another thread while the window shows them.
    // Empty text = the panel's defaults.
    enum UiText { chordScale,      // CLAVIER MAITRE > degree chords "tonic,mode,sevenths"
                  quickSysex,      // MIXEUR > Quick SysEx
                  keyboardUi,      // CLAVIER MAITRE: channel, velocity, octave, POLY
                  mixerUi,         // MIXEUR: channel, CC of each control
                  rpnUi,           // RPN / NRPN: channels, RPN NUL, drum strips
                  monitorUi,       // MONITEUR MIDI: filters
                  numUiTexts };
    juce::String getUiText (UiText which) const
    {
        const juce::SpinLock::ScopedLockType sl (uiTextLock);
        return uiTexts[(size_t) which];
    }
    static const char* uiTextAttribute (int which);   // its attribute in the saved state
    void setUiText (UiText which, const juce::String& text)
    {
        const juce::SpinLock::ScopedLockType sl (uiTextLock);
        uiTexts[(size_t) which] = text;
    }
private:
    mutable juce::SpinLock uiTextLock;
    std::array<juce::String, numUiTexts> uiTexts;
public:
    // Logic may stop calling processBlock (transport stopped, track not
    // selected): the panel, keyboard and mixer messages would then wait,
    // and the screen and the motorised faders would fall back to the old
    // values. audioIdle(): no audio block for half a second.
    // applyWhileIdle() (message thread) then applies the waiting messages
    // itself, except new notes, which could not sound anyway.
    bool audioIdle() const noexcept
    {
        const auto last = lastProcessMs.load();
        return last != 0 && juce::Time::getMillisecondCounter() - last > 500;
    }
    void applyWhileIdle();

    bool hasMidiOut() const { const juce::ScopedLock sl (portLock); return virtualOutput != nullptr; }
    juce::String getPortName() const { return portNumber <= 1 ? juce::String ("MU50") : "MU50 " + juce::String (portNumber); }
    juce::String getOutPortName() const { return portNumber <= 1 ? juce::String ("MU50 Out") : "MU50 Out " + juce::String (portNumber); }
    const Mu50Engine& getEngine() const noexcept { return engine; }
    Mu50Panel& getPanel() noexcept { return panel; }

    // POWER/VOL knob on the front panel: output gain, 0..1.
    std::atomic<float> outputGain { 0.8f };

    // INPUT jack: audio from Logic (the plugin's Side Chain input) mixed into
    // the output, like the MU50's analog input. Gain 0..1 from the INPUT knob,
    // and the input's recent peak level for the "plugged" look of the jack.
    std::atomic<float> inputGain { 0.7f };
    std::atomic<float> inputLevel { 0.0f };
    std::atomic<bool> inputConnected { false };  // a Side Chain source is chosen in Logic

    // What Logic tells about the Side Chain input at each render (shown in the
    // MIDI monitor, to check how Logic behaves).
    std::atomic<bool> sideChainPullOk { false }, sideChainSilentFlag { false };

    // POWER: a click on the POWER/VOL knob switches the MU50 on and off.
    // Off = silent, MIDI ignored, LCD dark. The settings are kept.
    std::atomic<bool> powered { true };

    // MIDI monitor under the front panel: folded by default.
    std::atomic<bool> monitorVisible { false };
    std::atomic<bool> keyboardVisible { false };   // master keyboard under the front panel
    std::atomic<bool> mixerVisible { false };      // assignable controls (MIXEUR)
    std::atomic<bool> rpnVisible { false };        // RPN / NRPN faders

    // Window zoom chosen from its corner (1 = native size).
    float uiScale = 1.0f;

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
    // The virtual ports of this instance: "MU50" / "MU50 Out" for the
    // first one, "MU50 2" / "MU50 Out 2"... for the next ones, so that
    // two MU50 in a project can be told apart. The number is kept with the project.
    void openVirtualPorts (int wanted);
    void closeVirtualPorts();
    int portNumber = 0;
    juce::CriticalSection portLock;   // the ports are replaced while MIDI OUT may use them

    // The ports open a moment after the instance is created, unless the
    // project's state names them first: so each MU50 of a project gets back
    // its own number, whatever order Logic creates them in.
    juce::TimedCallback openPortsLater { [this]
    {
        openPortsLater.stopTimer();
        if (portNumber == 0)
            openVirtualPorts (1);
    } };
    // While Logic pauses the audio, the waiting messages are applied from
    // here (message thread), even with the plugin's window closed.
    juce::TimedCallback idleApply { [this] { if (audioIdle()) applyWhileIdle(); } };

    void loadSoundFont();
    void loadGsSoundFont (const juce::File* folders);
    std::vector<std::vector<juce::uint8>> buildSetupMessages() const;

    // UTIL > DumpOut: the whole setup as XG Bulk Dump blocks, sent to the
    // virtual MIDI output "MU50 Out" and saved as a .syx file.
    std::vector<std::vector<juce::uint8>> buildBulkDump() const;
    juce::String sendBulkDump();
    std::unique_ptr<juce::MidiOutput> virtualOutput;

    // UTIL > Demo, played on the audio thread.
    std::vector<Mu50Demo::Event> demoEvents = Mu50Demo::build();
    std::atomic<int> demoRequest { 0 };     // 1 start, 2 stop (message thread -> audio thread)
    std::atomic<bool> demoActive { false };
    double demoBeat = 0.0;
    size_t demoIndex = 0;
    void runDemo (juce::AudioBuffer<float>&, int& position);

    SysExMonitor monitor;
    Mu50Engine engine;
    std::atomic<juce::uint32> lastProcessMs { 0 };   // time of the last processBlock

    // A project's saved setup (several hundred messages: too many for the
    // FIFO), replayed at the start of the next audio block. A newer state
    // replaces one not applied yet.
    juce::SpinLock setupLock;
    std::vector<std::vector<juce::uint8>> pendingSetup, applyingSetup;
    std::atomic<int> setupGeneration { 0 }, appliedSetupGeneration { 0 };   // restored / applied
    std::atomic<bool> applyingSetupNow { false };
    juce::String restoredSetupText;   // the restored <Setup>, saved as is until it is applied
    bool setupPending() const noexcept { return appliedSetupGeneration.load() != setupGeneration.load(); }
    void applyPendingSetup() noexcept;   // audio thread, or under the callback lock
    RawMidiFifo portMidi;
    RawMidiFifo panelMidi;   // messages generated by the front panel (message thread)
    juce::AudioBuffer<float> inputCopy;
    int samplesSinceInputSignal = 1 << 30;   // audio thread  // INPUT jack audio, kept before the buffer is cleared

    Mu50Panel panel { engine, [this] (const Mu50Panel::Bytes& bytes)
    {
        if (! bytes.empty())
            monitor.push (SysExMonitor::Source::panel, bytes.data(), (int) bytes.size());

        panelMidi.push (bytes.data(), (int) bytes.size());
    } };
    std::unique_ptr<juce::MidiInput> virtualInput;
    std::vector<std::unique_ptr<juce::MidiInput>> iacInputs;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MU50EmuProcessor)
};
