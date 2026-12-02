#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "SysExMonitor.h"
#include <array>
#include <bitset>
#include <deque>
#include <functional>
#include <vector>

// A small master keyboard, under the MU50 in the same case: three octaves to
// play with the mouse, the MIDI channel, the octave, the velocity, and a
// horizontal aftertouch slider (channel or polyphonic), with a little LCD on
// the right listing the messages it sends. For teaching: you see the MIDI
// that each gesture produces, and you hear what the MU50 does with it.
class MasterKeyboard : public juce::Component,
                       private juce::Timer
{
public:
    // send: one complete MIDI message, called on the message thread.
    explicit MasterKeyboard (std::function<void (const juce::uint8*, int)> send);
    ~MasterKeyboard() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

    // Every note off, e.g. when the keyboard is folded away.
    void releaseAll();

    // MIDI received from Logic or a MIDI port (an external master keyboard,
    // a track...): its keys light up, the aftertouch slider follows, and the
    // little LCD lists it. Message thread.
    void showIncoming (const SysExMonitor::Entry&);

    static constexpr int preferredHeight = 240;
    static constexpr int margin = 36;   // left and right, inside the panel's rim

    // Local Control off (CC122 = 0): shown next to the title.
    void setLocalOff (bool off) { if (off != localOff) { localOff = off; repaint(); } }

    // Degree chords: 7 pads over the keys, the chords built on each degree of
    // a scale chosen by its tonic and mode (triads or sevenths). State as
    // text "tonic,mode,sevenths" saved with the project; empty = C ionian triads.
    static constexpr int numDegrees = 7;
    static constexpr int numModes = 9;
    juce::String getChordsState() const;
    void setChordsState (const juce::String&);
    std::function<void()> onChordsChanged;
    // The panel's settings as text, saved with the project ("" = keep the current ones).
    juce::String getUiState() const;
    void setUiState (const juce::String&);

    // For tests: the notes of a degree (0-6) and its chord symbol ("Dm7").
    std::vector<int> degreeNotes (int degree) const;
    juce::String degreeChordName (int degree) const;
    void setScale (int tonic, int mode, bool sevenths);

private:
    class Keys;
    class ChordPads;
    friend class ChordPads;
    bool localOff = false;

    void sendMessage (std::initializer_list<int> bytes);
    void noteOn (int note);
    void noteOff (int note);
    void sendAftertouch();
    void showChannelMenu();
    void updateLabels();

    std::function<void (const juce::uint8*, int)> send;
    std::unique_ptr<juce::LookAndFeel_V4> look;
    std::unique_ptr<Keys> keys;

    int channel = 0;             // 0-15
    int lowestNote = 48;         // C2 (Yamaha: C3 = 60)
    static constexpr int numWhiteKeys = 22;   // three octaves and the top C
    std::bitset<128> held;       // notes we sent a Note On for
    std::array<int, 128> chordCount {};   // pads holding each note (a note ends with its last pad)
    int tonic = 0;               // 0-11, C = 0
    int mode = 0;                // 0-8: ionian ... locrian, harmonic minor, melodic minor
    bool sevenths = false;       // triads or seventh chords
    int playingPad = -1;         // pad held by the mouse, or latched with HOLD
    std::vector<int> playingNotes;   // the notes it started (released from this copy)
    void padDown (int pad);
    void padUp();
    void stopPad();
    void scaleChanged();
    juce::String noteSpelling (int degree) const;   // "Eb": by the scale's letters
    int tonicLetter() const;                        // 0-6 (C-B), flats or sharps chosen for fewer accidentals
    std::unique_ptr<ChordPads> pads;
    juce::Rectangle<int> padsArea;
    std::bitset<128> externalHeld;                 // notes received from outside
    std::array<double, 128> externalOnAt {};       // when they started (ms)
    std::array<double, 128> externalOffAt {};      // a short note stays lit a moment
    void timerCallback() override;
    void addLine (const juce::String& source, const SysExMonitor::Entry&);

    juce::TextButton channelButton, octaveDown { juce::String::fromUTF8 ("\xe2\x88\x92") }, octaveUp { "+" };
    juce::TextButton holdButton { "HOLD" }, polyButton { "POLY" };
    juce::Slider velocity, aftertouch;

    // The little monitor: what the keyboard sent, newest first.
    std::deque<juce::String> sent;
    static constexpr int maxSent = 8;

    juce::Rectangle<int> controlsArea, keysArea, lcdArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterKeyboard)
};
