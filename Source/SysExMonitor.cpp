#include "SysExMonitor.h"

void SysExMonitor::push (Source source, const juce::uint8* bytes, int numBytes) noexcept
{
    auto& q = queues[(int) source];
    const auto scope = q.fifo.write (1);

    if (scope.blockSize1 + scope.blockSize2 == 0)
        return; // queue full: drop the message rather than block

    auto& slot = q.slots[(size_t) (scope.blockSize1 > 0 ? scope.startIndex1 : scope.startIndex2)];
    slot.source = source;
    slot.timeMs = juce::Time::getMillisecondCounterHiRes();
    slot.originalSize = numBytes;
    slot.size = juce::jmin (numBytes, Entry::maxBytes);
    std::copy (bytes, bytes + slot.size, slot.data.begin());
}

bool SysExMonitor::pop (Entry& out) noexcept
{
    for (auto& q : queues)
    {
        const auto scope = q.fifo.read (1);

        if (scope.blockSize1 + scope.blockSize2 > 0)
        {
            out = q.slots[(size_t) (scope.blockSize1 > 0 ? scope.startIndex1 : scope.startIndex2)];
            return true;
        }
    }

    return false;
}

juce::String SysExMonitor::toHex (const Entry& e)
{
    juce::String s;

    for (int i = 0; i < e.size; ++i)
        s << juce::String::toHexString ((int) e.data[(size_t) i]).paddedLeft ('0', 2).toUpperCase() << ' ';

    if (e.originalSize > e.size)
        s << "... (" << e.originalSize << " octets)";

    return s.trimEnd();
}

namespace
{
    juce::String multiPartParamName (int addrLow)
    {
        switch (addrLow)
        {
            case 0x01: return "Bank MSB";
            case 0x02: return "Bank LSB";
            case 0x03: return "Programme";
            case 0x04: return "Canal de reception";
            case 0x05: return "Mono/Poly";
            case 0x07: return "Part Mode";
            case 0x08: return "Transposition (Note Shift)";
            case 0x0B: return "Volume";
            case 0x0E: return "Pan";
            case 0x11: return "Dry Level";
            case 0x12: return "Envoi Chorus";
            case 0x13: return "Envoi Reverb";
            case 0x14: return "Envoi Variation";
            case 0x15: return "Vibrato Rate";
            case 0x16: return "Vibrato Depth";
            case 0x17: return "Vibrato Delay";
            case 0x18: return "Filtre Cutoff";
            case 0x19: return "Filtre Resonance";
            case 0x1A: return "EG Attack";
            case 0x1B: return "EG Decay";
            case 0x1C: return "EG Release";
            default:   return {};
        }
    }
}

juce::String SysExMonitor::describe (const Entry& e)
{
    const auto* d = e.data.data();
    const int n = e.size;

    if (n < 2 || d[0] != 0xF0)
        return {};

    // GM System On: F0 7E <dev> 09 01 F7
    if (n >= 6 && d[1] == 0x7E && d[3] == 0x09 && d[4] == 0x01)
        return "GM System On";

    // XG parameter change: F0 43 1n 4C hh mm ll dd... F7
    if (n >= 9 && d[1] == 0x43 && (d[2] & 0xF0) == 0x10 && d[3] == 0x4C)
    {
        const int hh = d[4], mm = d[5], ll = d[6];
        const int value = d[7];
        const juce::String dev = "app. " + juce::String ((d[2] & 0x0F) + 1);

        if (hh == 0x00 && mm == 0x00 && ll == 0x7E)
            return "XG System On (" + dev + ")";

        if (hh == 0x00 && mm == 0x00 && ll == 0x04)
            return "Master Volume = " + juce::String (value);

        if (hh == 0x00 && mm == 0x00 && ll == 0x06)
            return "Master Transpose = " + juce::String (value - 0x40);

        if (hh == 0x02 && mm == 0x01)
        {
            if (ll == 0x00) return "Type de Reverb";
            if (ll == 0x20) return "Type de Chorus";
            if (ll == 0x40) return "Type de Variation";
            return "Parametre d'effet";
        }

        if (hh == 0x08 && mm < 0x10)
        {
            const auto name = multiPartParamName (ll);
            const juce::String part = "Partie " + juce::String (mm + 1);
            return name.isEmpty() ? part + " : parametre " + juce::String::toHexString (ll).toUpperCase()
                                  : part + " : " + name + " = " + juce::String (value);
        }

        if (hh == 0x30 || hh == 0x31)
            return "Drum Setup " + juce::String (hh - 0x2F) + ", note " + juce::String (mm);

        return "Parametre XG " + juce::String::toHexString (hh).toUpperCase() + " "
             + juce::String::toHexString (mm).toUpperCase() + " "
             + juce::String::toHexString (ll).toUpperCase();
    }

    if (d[1] == 0x43)
        return "Message Yamaha";

    return {};
}

//==============================================================================
SysExMonitor::Kind SysExMonitor::kindOf (const Entry& e) noexcept
{
    if (e.size < 1)
        return Kind::other;

    switch (e.data[0] & 0xF0)
    {
        case 0x80: case 0x90: return Kind::note;
        case 0xB0:            return Kind::controller;
        case 0xC0:            return Kind::program;
        case 0xE0:            return Kind::pitchBend;
        case 0xA0: case 0xD0: return Kind::aftertouch;
        default:              return e.data[0] == 0xF0 ? Kind::sysex : Kind::other;
    }
}

int SysExMonitor::channelOf (const Entry& e) noexcept
{
    return (e.size > 0 && e.data[0] >= 0x80 && e.data[0] < 0xF0) ? (e.data[0] & 0x0F) : -1;
}

namespace
{
    juce::String noteName (int n)
    {
        static const char* const names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return juce::String (names[n % 12]) + juce::String (n / 12 - 2);   // Yamaha: C3 = 60
    }

    juce::String controllerName (int cc)
    {
        switch (cc)
        {
            case 0:   return "Bank MSB";
            case 1:   return "Modulation";
            case 5:   return "Porta Time";
            case 6:   return "Data Entry";
            case 7:   return "Volume";
            case 10:  return "Pan";
            case 11:  return "Expression";
            case 32:  return "Bank LSB";
            case 64:  return "Sustain";
            case 65:  return "Portamento";
            case 66:  return "Sostenuto";
            case 67:  return "Soft";
            case 71:  return "Resonance";
            case 72:  return "Release";
            case 73:  return "Attack";
            case 74:  return "Cutoff";
            case 84:  return "Porta Ctrl";
            case 91:  return "Reverb";
            case 93:  return "Chorus";
            case 94:  return "Variation";
            case 98:  return "NRPN LSB";
            case 99:  return "NRPN MSB";
            case 100: return "RPN LSB";
            case 101: return "RPN MSB";
            case 120: return "All Sound Off";
            case 121: return "Reset Ctrl";
            case 123: return "All Notes Off";
            case 126: return "Mono";
            case 127: return "Poly";
            default:  return {};
        }
    }
}

juce::String SysExMonitor::typeName (const Entry& e)
{
    if (e.size < 1)
        return {};

    const int status = e.data[0];

    switch (status & 0xF0)
    {
        case 0x80: return "Note Off";
        case 0x90: return e.size > 2 && e.data[2] == 0 ? "Note Off" : "Note On";
        case 0xA0: return "Poly AT";
        case 0xB0: return "CC";
        case 0xC0: return "Program";
        case 0xD0: return "Aftertouch";
        case 0xE0: return "Pitch Bend";
        default: break;
    }

    switch (status)
    {
        case 0xF0: return "SysEx";
        case 0xF8: return "Clock";
        case 0xFA: return "Start";
        case 0xFB: return "Continue";
        case 0xFC: return "Stop";
        case 0xFE: return "Act. Sense";
        case 0xF2: return "Song Pos";
        default:   return "System";
    }
}

juce::String SysExMonitor::details (const Entry& e)
{
    const auto* d = e.data.data();
    const int d1 = e.size > 1 ? d[1] : 0, d2 = e.size > 2 ? d[2] : 0;

    switch (e.size > 0 ? d[0] & 0xF0 : 0)
    {
        case 0x80:
        case 0x90: return noteName (d1).paddedRight (' ', 4) + " vel " + juce::String (d2);
        case 0xA0: return noteName (d1).paddedRight (' ', 4) + " " + juce::String (d2);
        case 0xB0:
        {
            const auto name = controllerName (d1);
            return juce::String (d1).paddedLeft (' ', 3) + (name.isNotEmpty() ? " " + name : juce::String()) + " = " + juce::String (d2);
        }
        case 0xC0: return juce::String (d1 + 1);
        case 0xD0: return juce::String (d1);
        case 0xE0:
        {
            const int bend = ((d2 << 7) | d1) - 8192;
            return (bend > 0 ? "+" : "") + juce::String (bend);
        }
        default: break;
    }

    if (e.size > 0 && d[0] == 0xF0)
    {
        const auto text = describe (e);
        return text.isNotEmpty() ? text + "   " + toHex (e) : toHex (e);
    }

    return toHex (e);
}
