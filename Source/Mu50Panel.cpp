#include "Mu50Panel.h"

namespace
{
    constexpr int channelOff = 16;
    constexpr int deviceAll = 16;
    constexpr juce::uint32 doublePressMs = 400;
    constexpr juce::uint32 pendingMs = 250;

    // MU50 voice names are 8 characters: "Grand Piano" -> "GrandPia".
    juce::String lcdVoiceName (const juce::String& name)
    {
        return name.removeCharacters (" ").substring (0, 8);
    }

    juce::String signedValue (int v)
    {
        return v > 0 ? "+" + juce::String (v) : juce::String (v);
    }
}

Mu50Panel::Mu50Panel (Mu50Engine& e, std::function<void (const Bytes&)> sendToEngine)
    : engine (e), send (std::move (sendToEngine))
{
}

//==============================================================================
const std::vector<Mu50Panel::Param>& Mu50Panel::currentParams() const
{
    static const std::vector<Param> single { Param::rcvCh, Param::bank, Param::program, Param::volume,
                                             Param::expression, Param::pan, Param::revSend, Param::choSend,
                                             Param::varSend, Param::noteShift };

    static const std::vector<Param> all { Param::devNo, Param::masterVolume, Param::revReturn,
                                          Param::choReturn, Param::varReturn, Param::transpose };

    return allPart ? all : single;
}

Mu50Panel::Param Mu50Panel::currentParam() const
{
    const auto& params = currentParams();
    const int index = allPart ? allParamIndex : singleParamIndex;
    return params[(size_t) juce::jlimit (0, (int) params.size() - 1, index)];
}

int Mu50Panel::minValue (Param p)
{
    switch (p)
    {
        case Param::noteShift:
        case Param::transpose: return 0x28;
        default:               return 0;
    }
}

int Mu50Panel::maxValue (Param p)
{
    switch (p)
    {
        case Param::rcvCh:
        case Param::devNo:     return 16;
        case Param::noteShift:
        case Param::transpose: return 0x58;
        default:               return 127;
    }
}

juce::String Mu50Panel::nameOf (Param p)
{
    switch (p)
    {
        case Param::rcvCh:        return "Rcv CH";
        case Param::bank:         return "BANK";
        case Param::program:      return "PGM#";
        case Param::volume:       return "Volume";
        case Param::expression:   return "Expresn";
        case Param::pan:          return "Pan";
        case Param::revSend:      return "RevSend";
        case Param::choSend:      return "ChoSend";
        case Param::varSend:      return "VarSend";
        case Param::noteShift:    return "NoteSft";
        case Param::devNo:        return "DevNo.";
        case Param::masterVolume: return "M.Volum";
        case Param::revReturn:    return "RevRtn";
        case Param::choReturn:    return "ChoRtn";
        case Param::varReturn:    return "VarRtn";
        case Param::transpose:    return "Trans";
    }

    return {};
}

juce::String Mu50Panel::format (Param p, int v) const
{
    switch (p)
    {
        case Param::rcvCh:     return v >= channelOff ? "off" : juce::String (v + 1);
        case Param::devNo:     return v >= deviceAll ? "all" : juce::String (v + 1);
        case Param::bank:      return juce::String (v).paddedLeft ('0', 3);
        case Param::program:   return juce::String (v + 1).paddedLeft ('0', 3);
        case Param::noteShift:
        case Param::transpose: return signedValue (v - 0x40);
        case Param::pan:
            if (v == 0)  return "Rnd";
            if (v == 64) return "C";
            return v < 64 ? "L" + juce::String (64 - v) : "R" + juce::String (v - 64);
        default:               return juce::String (v);
    }
}

//==============================================================================
int Mu50Panel::getValue (Param p) const
{
    if (pending.param == p && (pending.part == part || allPart)
        && juce::Time::getMillisecondCounter() - pending.time < pendingMs)
        return pending.value;

    const auto& pt = engine.getPart (part);

    switch (p)
    {
        case Param::rcvCh:        return juce::jmin (channelOff, pt.receiveChannel.load());
        case Param::bank:         return pt.bankMsb.load() != 0 ? pt.bankMsb.load() : pt.bankLsb.load();
        case Param::program:      return pt.program.load();
        case Param::volume:       return pt.volume.load();
        case Param::expression:   return pt.expression.load();
        case Param::pan:          return pt.pan.load();
        case Param::revSend:      return pt.reverbSend.load();
        case Param::choSend:      return pt.chorusSend.load();
        case Param::varSend:      return pt.variationSend.load();
        case Param::noteShift:    return pt.noteShift.load();
        case Param::devNo:        return engine.deviceNumber.load();
        case Param::masterVolume: return engine.getMasterVolume();
        case Param::revReturn:    return engine.getReverbReturn();
        case Param::choReturn:    return engine.getChorusReturn();
        case Param::varReturn:    return engine.getVariationReturn();
        case Param::transpose:    return engine.getMasterTranspose();
    }

    return 0;
}

Mu50Panel::Bytes Mu50Panel::xg (int hh, int mm, int ll, int value) const
{
    const int dev = engine.deviceNumber.load();
    const auto deviceByte = (juce::uint8) (0x10 | (dev >= deviceAll ? 0 : dev));

    return { 0xF0, 0x43, deviceByte, 0x4C, (juce::uint8) hh, (juce::uint8) mm, (juce::uint8) ll,
             (juce::uint8) (value & 0x7F), 0xF7 };
}

Mu50Panel::Bytes Mu50Panel::messageFor (Param p, int v) const
{
    switch (p)
    {
        case Param::rcvCh:        return xg (0x08, part, 0x04, v >= channelOff ? 0x7F : v);
        case Param::bank:         return xg (0x08, part, 0x02, v);
        case Param::program:      return xg (0x08, part, 0x03, v);
        case Param::volume:       return xg (0x08, part, 0x0B, v);
        case Param::pan:          return xg (0x08, part, 0x0E, v);
        case Param::revSend:      return xg (0x08, part, 0x13, v);
        case Param::choSend:      return xg (0x08, part, 0x12, v);
        case Param::varSend:      return xg (0x08, part, 0x14, v);
        case Param::noteShift:    return xg (0x08, part, 0x08, v);
        case Param::masterVolume: return xg (0x00, 0x00, 0x04, v);
        case Param::transpose:    return xg (0x00, 0x00, 0x06, v);
        case Param::revReturn:    return xg (0x02, 0x01, 0x0C, v);
        case Param::choReturn:    return xg (0x02, 0x01, 0x2C, v);
        case Param::varReturn:    return xg (0x02, 0x01, 0x56, v);

        case Param::expression:
        {
            // Expression is not an XG part parameter: the MU50 shows the control change.
            const int ch = engine.getPart (part).receiveChannel.load();

            if (ch > 15)
                return {};

            return { (juce::uint8) (0xB0 | ch), 0x0B, (juce::uint8) v };
        }

        case Param::devNo:
            return {}; // a setting of the unit itself, not a MIDI message
    }

    return {};
}

void Mu50Panel::setValue (Param p, int v)
{
    v = juce::jlimit (minValue (p), maxValue (p), v);

    if (p == Param::devNo)
    {
        engine.deviceNumber = v;
        return;
    }

    if (p == Param::bank && engine.getPart (part).isDrum())
        return; // drum kits are chosen with PGM#

    const auto bytes = messageFor (p, v);

    if (bytes.empty())
        return;

    pending = { part, p, v, juce::Time::getMillisecondCounter() };
    send (bytes);
}

//==============================================================================
void Mu50Panel::pressPlay()
{
    page = Page::play;
}

void Mu50Panel::pressEdit()   { page = Page::notYet; notYetText = "EDIT"; }
void Mu50Panel::pressEffect() { page = Page::notYet; notYetText = "EFFECT"; }
void Mu50Panel::pressUtil()   { page = Page::notYet; notYetText = "UTIL"; }
void Mu50Panel::pressMode()   { page = Page::notYet; notYetText = "MODE"; }

void Mu50Panel::pressMuteSolo()
{
    if (page != Page::play || allPart)
        return;

    // Each press: mute the selected part -> solo it -> back to normal.
    if (muteMode == MuteMode::normal || mutePart != part)
    {
        muteMode = MuteMode::mute;
        mutePart = part;
    }
    else if (muteMode == MuteMode::mute)
    {
        muteMode = MuteMode::solo;
    }
    else
    {
        muteMode = MuteMode::normal;
    }

    const juce::uint32 bit = 1u << mutePart;
    engine.muteMask = muteMode == MuteMode::mute ? bit
                    : muteMode == MuteMode::solo ? (0xFFFFu & ~bit)
                    : 0u;
}

void Mu50Panel::pressEnter()
{
    const auto now = juce::Time::getMillisecondCounter();

    if (page == Page::play && lastEnterTime != 0 && now - lastEnterTime < doublePressMs)
    {
        sysexPageHex = getCurrentMessageHex();
        page = Page::sysex;
        lastEnterTime = 0;
        return;
    }

    lastEnterTime = now;
}

void Mu50Panel::pressExit()
{
    if (page != Page::play)
    {
        page = Page::play;
        return;
    }

    allPart = ! allPart;
}

void Mu50Panel::pressPart (int delta)
{
    page = Page::play;

    if (allPart)
    {
        allPart = false;
        return;
    }

    part = juce::jlimit (0, Mu50Engine::numParts - 1, part + delta);
}

void Mu50Panel::pressBothParts()
{
    page = Page::play;
    allPart = ! allPart;
}

void Mu50Panel::pressSelect (int delta)
{
    if (page != Page::play)
        return;

    auto& index = allPart ? allParamIndex : singleParamIndex;
    index = juce::jlimit (0, (int) currentParams().size() - 1, index + delta);
}

void Mu50Panel::pressValue (int delta)
{
    if (page != Page::play)
        return;

    const auto p = currentParam();
    setValue (p, getValue (p) + delta);
}

//==============================================================================
juce::String Mu50Panel::toHex (const Bytes& bytes)
{
    juce::StringArray parts;

    for (auto b : bytes)
        parts.add (juce::String::toHexString ((int) b).paddedLeft ('0', 2).toUpperCase());

    return parts.joinIntoString (" ");
}

juce::String Mu50Panel::getCurrentMessageHex() const
{
    const auto p = currentParam();
    return toHex (messageFor (p, getValue (p)));
}

Mu50Panel::Screen Mu50Panel::getScreen() const
{
    Screen s;
    s.page = page;
    s.allPart = allPart;
    s.part = part;

    const auto& pt = engine.getPart (part);
    s.receiveChannel = juce::jmin (channelOff, pt.receiveChannel.load());
    s.bank = format (Param::bank, getValue (Param::bank));
    s.program = format (Param::program, getValue (Param::program));
    s.voiceName = lcdVoiceName (engine.getVoiceName (part));

    const auto p = currentParam();
    const int v = getValue (p);
    s.cursorOnBank = ! allPart && p == Param::bank;
    s.cursorOnProgram = ! allPart && p == Param::program;
    s.paramName = nameOf (p);
    s.paramValue = format (p, v);
    s.paramBar = (float) (v - minValue (p)) / (float) (maxValue (p) - minValue (p));
    s.paramIsCentred = p == Param::pan || p == Param::noteShift || p == Param::transpose;

    s.volume = getValue (Param::volume);
    s.expression = getValue (Param::expression);
    s.pan = getValue (Param::pan);
    s.reverb = getValue (Param::revSend);
    s.chorus = getValue (Param::choSend);
    s.variation = getValue (Param::varSend);
    s.noteShift = getValue (Param::noteShift) - 0x40;
    s.isDrum = pt.isDrum();

    if (! allPart)
    {
        switch (p)
        {
            case Param::rcvCh:      s.selectedIcon = "MIDI"; break;
            case Param::bank:
            case Param::program:    s.selectedIcon = "BANK"; break;
            case Param::volume:     s.selectedIcon = "VOL"; break;
            case Param::expression: s.selectedIcon = "EXP"; break;
            case Param::pan:        s.selectedIcon = "PAN"; break;
            case Param::revSend:    s.selectedIcon = "REV"; break;
            case Param::choSend:    s.selectedIcon = "CHO"; break;
            case Param::varSend:    s.selectedIcon = "VAR"; break;
            case Param::noteShift:  s.selectedIcon = "KEY"; break;
            default: break;
        }
    }

    if (muteMode != MuteMode::normal && mutePart == part)
        s.muteState = muteMode == MuteMode::mute ? "MUTE" : "SOLO";

    if (page == Page::sysex)
    {
        s.messageTitle = nameOf (p);
        s.message = sysexPageHex.isNotEmpty() ? sysexPageHex : juce::String ("(pas de message MIDI)");
    }
    else if (page == Page::notYet)
    {
        s.messageTitle = notYetText;
        s.message = "Arrive a l'etape 4";
    }

    return s;
}
