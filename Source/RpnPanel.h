#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "SysExMonitor.h"
#include <functional>
#include <memory>
#include <vector>

// The RPN / NRPN fold-out: one fader for each RPN and each XG part NRPN, and a
// drum NRPN section: four strips, each with its parameter, its instrument (note)
// and a fader. Each move sends the
// whole sequence: CC101/100 (RPN) or CC99/98 (NRPN), then CC6 Data Entry, and,
// when NUL is on, the null RPN (CC101 = 127, CC100 = 127).
class RpnPanel : public juce::Component
{
public:
    // send: one complete MIDI message, called on the message thread.
    explicit RpnPanel (std::function<void (const juce::uint8*, int)> send);
    ~RpnPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // RPN / NRPN received from outside on our channels move the faders.
    void showIncoming (const SysExMonitor::Entry&);

    static constexpr int preferredHeight = 240;
    static constexpr int margin = 36;   // left and right, inside the panel's rim
    // The panel's settings as text, saved with the project ("" = keep the current ones).
    juce::String getUiState() const;
    void setUiState (const juce::String&);

    // Motorised faders: kind 1 = RPN, 2 = NRPN, 3 = drum NRPN (a = parameter,
    // b = note); returns -1 when the value is not known.
    std::function<int (int kind, int channel, int a, int b)> readValue;
    void followEngine();   // called about 20 times a second

private:
    class Fader;
    struct Control
    {
        juce::String label;
        bool nrpn = false;
        int msb = 0, lsb = 0;
        std::unique_ptr<Fader> fader;
    };

    struct DrumParam { int msb; const char* name; };
    static const std::vector<DrumParam>& drumParams();

    void addControl (const juce::String& label, bool nrpn, int msb, int lsb, int lo, int hi, int def);
    void sendSequence (int ch, bool nrpn, int msb, int lsb, int value);
    void showChannelMenu (juce::TextButton& target, std::function<void (int)> done);
    void updateLabels();
    juce::Rectangle<int> faderSlot (int index) const;

    std::function<void (const juce::uint8*, int)> send;
    std::unique_ptr<juce::LookAndFeel_V4> look;

    // One drum strip: its own parameter, its own instrument (note), a fader.
    struct DrumStrip
    {
        int param = 0, note = 38;
        juce::TextButton paramButton, noteButton, noteDown, noteUp;
        std::unique_ptr<Fader> fader;
    };

    void addDrumStrip (int param, int note);
    void showDrumParamMenu (DrumStrip&);
    void showDrumNoteMenu (DrumStrip&);

    int channel = 0, drumChannel = 9;
    juce::TextButton channelButton, drumChannelButton, nullButton;
    std::vector<std::unique_ptr<DrumStrip>> drums;
    std::vector<std::unique_ptr<Control>> controls;   // 3 RPN, then 8 part NRPN
    juce::String lastSent;

    // what comes from outside: the parameter selected on each channel
    struct Selection { int msb = -1, lsb = -1; bool nrpn = false; };
    std::array<Selection, 16> incoming;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RpnPanel)
};
