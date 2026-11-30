#include <algorithm>
#include "Mu50Panel.h"
#include "Mu50EffectParams.h"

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

    struct EffectType { int msb, lsb; const char* name; };

    const std::vector<EffectType> reverbTypes {
        { 0x00, 0, "NoEffect" }, { 0x01, 0, "Hall1" }, { 0x01, 1, "Hall2" }, { 0x02, 0, "Room1" },
        { 0x02, 1, "Room2" }, { 0x02, 2, "Room3" }, { 0x03, 0, "Stage1" }, { 0x03, 1, "Stage2" },
        { 0x04, 0, "Plate" }, { 0x10, 0, "WhiteRm" }, { 0x11, 0, "Tunnel" }, { 0x13, 0, "Basement" } };

    const std::vector<EffectType> chorusTypes {
        { 0x00, 0, "NoEffect" }, { 0x41, 0, "Chorus1" }, { 0x41, 1, "Chorus2" }, { 0x41, 2, "Chorus3" },
        { 0x42, 0, "Celeste1" }, { 0x42, 1, "Celeste2" }, { 0x42, 2, "Celeste3" },
        { 0x43, 0, "Flanger1" }, { 0x43, 1, "Flanger2" } };

    const std::vector<EffectType> variationTypes {
        { 0x00, 0, "NoEffect" }, { 0x01, 0, "Hall1" }, { 0x01, 1, "Hall2" }, { 0x02, 0, "Room1" },
        { 0x02, 1, "Room2" }, { 0x02, 2, "Room3" }, { 0x03, 0, "Stage1" }, { 0x03, 1, "Stage2" },
        { 0x04, 0, "Plate" }, { 0x05, 0, "DelayLCR" }, { 0x06, 0, "DelayLR" }, { 0x07, 0, "Echo" },
        { 0x08, 0, "CrossDly" }, { 0x09, 0, "ER1" }, { 0x09, 1, "ER2" }, { 0x0A, 0, "GateRev" },
        { 0x0B, 0, "RevsGate" }, { 0x14, 0, "Karaoke1" }, { 0x14, 1, "Karaoke2" }, { 0x14, 2, "Karaoke3" },
        { 0x41, 0, "Chorus1" }, { 0x41, 1, "Chorus2" }, { 0x41, 2, "Chorus3" }, { 0x42, 0, "Celeste1" },
        { 0x42, 1, "Celeste2" }, { 0x42, 2, "Celeste3" }, { 0x43, 0, "Flanger1" }, { 0x43, 1, "Flanger2" },
        { 0x44, 0, "Symphonc" }, { 0x45, 0, "Rotary" }, { 0x46, 0, "Tremolo" }, { 0x47, 0, "AutoPan" },
        { 0x48, 0, "Phaser" }, { 0x49, 0, "Distortn" }, { 0x4A, 0, "OverDrv" }, { 0x4B, 0, "AmpSim" },
        { 0x4C, 0, "3BandEQ" }, { 0x4D, 0, "2BandEQ" }, { 0x4E, 0, "AutoWah" }, { 0x40, 0, "Thru" } };

    const std::vector<EffectType>* typeList (Mu50Panel::Fmt f)
    {
        switch (f)
        {
            case Mu50Panel::Fmt::revType: return &reverbTypes;
            case Mu50Panel::Fmt::choType: return &chorusTypes;
            case Mu50Panel::Fmt::varType: return &variationTypes;
            default:                      return nullptr;
        }
    }

    juce::String noteName (int n)
    {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return juce::String (names[n % 12]) + juce::String (n / 12 - 2);
    }

    juce::String tenths (int v)  // -12.8 / +0.0 / +12.7
    {
        const juce::String sign = v < 0 ? "-" : "+";
        const int a = std::abs (v);
        return sign + juce::String (a / 10) + "." + juce::String (a % 10);
    }

    const char* const modeNames[] = { "XG", "TG300B", "C/M", "DOC", "PERFORM" };
    constexpr int numModes = 5;
}

//==============================================================================
// Menus of the EDIT, EFFECT and UTIL modes, after the MU50 owner's manual.
// Addresses and ranges follow the XG specification.
const std::vector<Mu50Panel::MenuItem>& Mu50Panel::menuFor (Area a) const
{
    if (a == Area::effect && ! effectMenu.empty())
        return effectMenu;

    if (a == Area::edit && performing())
    {
        // Performance Edit: Common (the name), the part settings, Copy and Store.
        static const std::vector<MenuItem> perform = []
        {
            std::vector<MenuItem> items;
            MenuItem common { "Common", ItemKind::params, {} };
            static const char* const letters[] = { "Name 1", "Name 2", "Name 3", "Name 4", "Name 5", "Name 6", "Name 7", "Name 8" };

            for (int i = 0; i < Mu50Pfm::nameLength; ++i)
                common.params.push_back ({ letters[i], pfmNameChar, 0, i, 32, 126, Fmt::pfmChar });

            items.push_back (common);

            for (const auto& item : menuTable (Area::edit, false))
                items.push_back (item);

            items.push_back ({ "Copy", ItemKind::params, {
                { "From",    pfmJob, 0, copySrcBank, 0, 1, Fmt::pfmBank },
                { "From No", pfmJob, 0, copySrcNo, 0, Mu50Pfm::numPerformances - 1, Fmt::pfmNo },
                { "To Int",  pfmJob, 0, copyDest, 0, Mu50Pfm::numPerformances - 1, Fmt::pfmNo } } });
            items.push_back ({ "Store", ItemKind::params, {
                { "To Int",  pfmJob, 0, storeDest, 0, Mu50Pfm::numPerformances - 1, Fmt::pfmNo } } });
            return items;
        }();

        return perform;
    }

    return menuTable (a, engine.getPart (part).isDrum());
}

//==============================================================================
// PERFORM mode
void Mu50Panel::sendPerformance (const Mu50Pfm::Performance& pf)
{
    const int dev = engine.deviceNumber.load();
    const auto deviceByte = (juce::uint8) (0x10 | (dev >= deviceAll ? 0 : dev));

    auto block = [&] (int hh, int mm, int ll, const juce::uint8* data, int count)
    {
        Bytes b { 0xF0, 0x43, deviceByte, 0x4C, (juce::uint8) hh, (juce::uint8) mm, (juce::uint8) ll };

        for (int i = 0; i < count; ++i)
            b.push_back ((juce::uint8) (data[i] & 0x7F));

        b.push_back (0xF7);
        send (b);
    };

    // Effects first: a type loads its default parameters, then a stored
    // performance's own parameters follow it in the same block.
    if (pf.fullEffects)
        block (0x02, 0x01, 0x00, pf.effects.data(), Mu50Pfm::effectBytes);
    else
        for (auto [first, last] : { std::pair { 0x00, 0x01 }, { 0x0C, 0x0D }, { 0x20, 0x21 }, { 0x2C, 0x2E }, { 0x40, 0x41 }, { 0x56, 0x5B } })
            block (0x02, 0x01, first, pf.effects.data() + first, last - first + 1);

    for (int p = 0; p < Mu50Pfm::numParts; ++p)
        block (0x08, p, 0x00, pf.parts[(size_t) p].data(), Mu50Pfm::partBytes);
}

void Mu50Panel::loadPerformance (int bank, int number)
{
    perfBank = juce::jlimit (0, 1, bank);
    perfNumber = juce::jlimit (0, Mu50Pfm::numPerformances - 1, number);

    const auto& pf = perfBank == 0 ? Mu50Pfm::presets()[(size_t) perfNumber] : internalMemory.get (perfNumber);
    perfName = pf.name;
    sendPerformance (pf);
}

Mu50Pfm::Performance Mu50Panel::capturePerformance() const
{
    Mu50Pfm::Performance pf;
    pf.name = perfName;
    pf.fullEffects = true;

    for (int ll = 0; ll < Mu50Pfm::effectBytes; ++ll)
        pf.effects[(size_t) ll] = (juce::uint8) engine.getEffectRaw (ll);

    for (int p = 0; p < Mu50Pfm::numParts; ++p)
    {
        const auto& pt = engine.getPart (p);
        auto& d = pf.parts[(size_t) p];

        for (int ll = 0; ll < Mu50Pfm::partBytes; ++ll)
            d[(size_t) ll] = (juce::uint8) (engine.getPartRaw (p, ll) & 0x7F);

        // Values that MIDI controllers change live
        d[0x01] = (juce::uint8) pt.bankMsb.load();
        d[0x02] = (juce::uint8) pt.bankLsb.load();
        d[0x03] = (juce::uint8) pt.program.load();
        d[0x04] = (juce::uint8) (pt.receiveChannel.load() == 0x7F ? 0x7F : 0);
        d[0x05] = (juce::uint8) pt.monoPoly.load();
        d[0x07] = 0;
        d[0x08] = (juce::uint8) pt.noteShift.load();
        d[0x0B] = (juce::uint8) pt.volume.load();
        d[0x0E] = (juce::uint8) pt.pan.load();
        d[0x11] = (juce::uint8) pt.dryLevel.load();
        d[0x12] = (juce::uint8) pt.chorusSend.load();
        d[0x13] = (juce::uint8) pt.reverbSend.load();
        d[0x14] = (juce::uint8) pt.variationSend.load();
    }

    return pf;
}

void Mu50Panel::runPerformanceJob (bool store)
{
    if (store)
    {
        const int dest = pfmJobValues[storeDest];
        internalMemory.set (dest, capturePerformance());
        perfBank = 1;
        perfNumber = dest;
        showInfo ("Store", "Int" + juce::String (dest + 1).paddedLeft ('0', 3) + " " + perfName);
        return;
    }

    const int srcBank = pfmJobValues[copySrcBank], src = pfmJobValues[copySrcNo], dest = pfmJobValues[copyDest];
    internalMemory.set (dest, srcBank == 0 ? Mu50Pfm::presets()[(size_t) src] : internalMemory.get (src));
    showInfo ("Copy", "Termine !");
}

juce::int64 Mu50Panel::effectTypesKey() const
{
    juce::int64 key = 0;   // 6 x 7 bits: does not fit an int

    for (int ll : { 0x00, 0x01, 0x20, 0x21, 0x40, 0x41 })
        key = key * 128 + engine.getEffectRaw (ll);

    return key;
}

void Mu50Panel::rebuildEffectMenu()
{
    using namespace Mu50FxParams;
    effectMenuKey = effectTypesKey();
    effectMenu = menuTable (Area::effect, false);
    pendingEdit.param = nullptr;   // it may point into the old menu

    const Block blocks[] = { Block::reverb, Block::chorus, Block::variation };

    for (int i = 0; i < 3; ++i)
    {
        const int typeAddress = i * 0x20;

        for (const auto& prm : paramsFor (blocks[i], engine.getEffectRaw (typeAddress), engine.getEffectRaw (typeAddress + 1)))
        {
            const bool two = isTwoByte (blocks[i], prm.number);
            effectMenu[(size_t) i].params.push_back ({ prm.name, 0x02, 0x01, address (blocks[i], prm.number),
                                                       prm.min, prm.max, two ? Fmt::fxParam2 : Fmt::fxParam, (int) prm.unit });
        }
    }
}

std::vector<Mu50Panel::EffectTypeEntry> Mu50Panel::effectTypesAt (int ll)
{
    const auto* list = ll == 0x00 ? &reverbTypes : ll == 0x20 ? &chorusTypes : ll == 0x40 ? &variationTypes : nullptr;
    std::vector<EffectTypeEntry> out;

    if (list != nullptr)
        for (const auto& t : *list)
            out.push_back ({ t.msb, t.lsb, t.name });

    return out;
}

bool Mu50Panel::onDrumSetup() const
{
    return (page == Page::params || page == Page::menu || (page == Page::sysex && sysexReturnPage == Page::params))
        && area == Area::edit && engine.getPart (part).isDrum()
        && juce::String (currentItem().name) == "DrumSetup";
}

void Mu50Panel::followPlayedNotes()
{
    if (effectTypesKey() != effectMenuKey)
        rebuildEffectMenu();

    const int count = engine.noteOnCount[(size_t) part].load();

    if (count != seenNoteCount[(size_t) part])
    {
        seenNoteCount[(size_t) part] = count;

        if (onDrumSetup())
            drumNote = juce::jlimit (13, 84, engine.lastNoteOn[(size_t) part].load());
    }

    // A GM / XG System On received with Mute Lock off cleared the mutes.
    if (engine.muteMask.load() == 0)
        muteMode = MuteMode::normal;

    // Display Letter / Bitmap from a song: shown for a few seconds.
    const auto now = juce::Time::getMillisecondCounter();

    if (const int c = engine.displayLetterCount.load(); c != seenLetterCount)
    {
        seenLetterCount = c;
        lettersUntil = now + 4000;
    }

    if (const int c = engine.displayBitmapCount.load(); c != seenBitmapCount)
    {
        seenBitmapCount = c;
        bitmapUntil = now + 4000;
    }

    if (const int c = engine.resetCount.load(); c != seenResetCount)
    {
        if (seenResetCount >= 0)   // not the resets made while the plugin loads
            resetShownAt = now == 0 ? 1 : now;

        seenResetCount = c;
    }
}

const std::vector<Mu50Panel::MenuItem>& Mu50Panel::menuTable (Area a, bool drumPart)
{
    using F = Fmt;
    constexpr int sel = -1;  // the selected part
    constexpr int note = -2; // the selected drum note

    static const std::vector<MenuItem> edit {
        { "Filter", ItemKind::params, {
            { "Cutoff",   0x08, sel, 0x18, 0, 127, F::signed64 },
            { "Resonanc", 0x08, sel, 0x19, 0, 127, F::signed64 } } },
        { "EG", ItemKind::params, {
            { "Attack",   0x08, sel, 0x1A, 0, 127, F::signed64 },
            { "Decay",    0x08, sel, 0x1B, 0, 127, F::signed64 },
            { "Release",  0x08, sel, 0x1C, 0, 127, F::signed64 },
            { "PEGInLvl", 0x08, sel, 0x69, 0, 127, F::signed64 },
            { "PEGAtkTm", 0x08, sel, 0x6A, 0, 127, F::signed64 },
            { "PEGRlLvl", 0x08, sel, 0x6B, 0, 127, F::signed64 },
            { "PEGRlTm",  0x08, sel, 0x6C, 0, 127, F::signed64 } } },
        { "Vibrato", ItemKind::params, {
            { "VibRate",  0x08, sel, 0x15, 0, 127, F::signed64 },
            { "VibDepth", 0x08, sel, 0x16, 0, 127, F::signed64 },
            { "VibDelay", 0x08, sel, 0x17, 0, 127, F::signed64 } } },
        { "Others", ItemKind::params, {
            { "Detune",   0x08, sel, 0x09, 0, 255, F::detune },
            { "PartMode", 0x08, sel, 0x07, 0, 3,   F::partMode },
            { "Mono/Pol", 0x08, sel, 0x05, 0, 1,   F::monoPoly },
            { "ElemRsv",  0x08, sel, 0x00, 0, 32,  F::plain },
            { "VelDepth", 0x08, sel, 0x0C, 0, 127, F::plain },
            { "VelOfst",  0x08, sel, 0x0D, 0, 127, F::plain },
            { "NoteLmtL", 0x08, sel, 0x0F, 0, 127, F::note },
            { "NoteLmtH", 0x08, sel, 0x10, 0, 127, F::note },
            { "PortaSw",  0x08, sel, 0x67, 0, 1,   F::onOff },
            { "PortaTm",  0x08, sel, 0x68, 0, 127, F::plain },
            { "VelLmtL",  0x08, sel, 0x6D, 1, 127, F::plain },
            { "VelLmtH",  0x08, sel, 0x6E, 1, 127, F::plain },
            { "DryLevel", 0x08, sel, 0x11, 0, 127, F::plain },
            { "PB Pitch", 0x08, sel, 0x23, 0x28, 0x58, F::semis },
            { "MW PMod",  0x08, sel, 0x20, 0, 127, F::plain },
            { "MW FMod",  0x08, sel, 0x21, 0, 127, F::plain },
            { "MW AMod",  0x08, sel, 0x22, 0, 127, F::plain } } },
        // What aftertouch controls on this part: channel (CAT) and poly (PAT)
        { "AftTouch", ItemKind::params, {
            { "CAT Ptch", 0x08, sel, 0x4D, 0x28, 0x58, F::semis },
            { "CAT Filt", 0x08, sel, 0x4E, 0, 127, F::signed64 },
            { "CAT Amp",  0x08, sel, 0x4F, 0, 127, F::signed64 },
            { "CAT PMod", 0x08, sel, 0x50, 0, 127, F::plain },
            { "CAT FMod", 0x08, sel, 0x51, 0, 127, F::plain },
            { "CAT AMod", 0x08, sel, 0x52, 0, 127, F::plain },
            { "PAT Ptch", 0x08, sel, 0x53, 0x28, 0x58, F::semis },
            { "PAT Filt", 0x08, sel, 0x54, 0, 127, F::signed64 },
            { "PAT Amp",  0x08, sel, 0x55, 0, 127, F::signed64 },
            { "PAT PMod", 0x08, sel, 0x56, 0, 127, F::plain },
            { "PAT FMod", 0x08, sel, 0x57, 0, 127, F::plain },
            { "PAT AMod", 0x08, sel, 0x58, 0, 127, F::plain } } },
        // Assignable controller AC1: which CC (default 16), and what it controls
        { "AC1", ItemKind::params, {
            { "AC1 CC",   0x08, sel, 0x59, 0, 0x5F, F::plain },
            { "AC1 Ptch", 0x08, sel, 0x5A, 0x28, 0x58, F::semis },
            { "AC1 Filt", 0x08, sel, 0x5B, 0, 127, F::signed64 },
            { "AC1 Amp",  0x08, sel, 0x5C, 0, 127, F::signed64 },
            { "AC1 PMod", 0x08, sel, 0x5D, 0, 127, F::plain },
            { "AC1 FMod", 0x08, sel, 0x5E, 0, 127, F::plain },
            { "AC1 AMod", 0x08, sel, 0x5F, 0, 127, F::plain } } },
        // Assignable controller AC2: which CC (default 17), and what it controls
        { "AC2", ItemKind::params, {
            { "AC2 CC",   0x08, sel, 0x60, 0, 0x5F, F::plain },
            { "AC2 Ptch", 0x08, sel, 0x61, 0x28, 0x58, F::semis },
            { "AC2 Filt", 0x08, sel, 0x62, 0, 127, F::signed64 },
            { "AC2 Amp",  0x08, sel, 0x63, 0, 127, F::signed64 },
            { "AC2 PMod", 0x08, sel, 0x64, 0, 127, F::plain },
            { "AC2 FMod", 0x08, sel, 0x65, 0, 127, F::plain },
            { "AC2 AMod", 0x08, sel, 0x66, 0, 127, F::plain } } } };

    // On a drum part, EDIT also has the Drum Setup: settings for each drum note
    // (XG 3n rr ll, rr = the note). Choose the note first, or just play it.
    static const std::vector<MenuItem> editDrum = []
    {
        auto items = edit;
        items.push_back ({ "DrumSetup", ItemKind::params, {
            { "Note",     -2,   note, 0x00, 13, 84,  F::drumNote },
            { "PtchCrs",  0x30, note, 0x00, 0, 127, F::signed64 },
            { "PtchFine", 0x30, note, 0x01, 0, 127, F::signed64 },
            { "Level",    0x30, note, 0x02, 0, 127, F::plain },
            { "AltGroup", 0x30, note, 0x03, 0, 127, F::altGroup },
            { "Pan",      0x30, note, 0x04, 0, 127, F::drumPan },
            { "RevSend",  0x30, note, 0x05, 0, 127, F::plain },
            { "ChoSend",  0x30, note, 0x06, 0, 127, F::plain },
            { "VarSend",  0x30, note, 0x07, 0, 127, F::plain },
            { "KeyAssgn", 0x30, note, 0x08, 0, 1,   F::keyAssign },
            { "RcvNtOff", 0x30, note, 0x09, 0, 1,   F::onOff },
            { "RcvNtOn",  0x30, note, 0x0A, 0, 1,   F::onOff },
            { "Cutoff",   0x30, note, 0x0B, 0, 127, F::signed64 },
            { "Resonanc", 0x30, note, 0x0C, 0, 127, F::signed64 },
            { "Attack",   0x30, note, 0x0D, 0, 127, F::signed64 },
            { "Decay1",   0x30, note, 0x0E, 0, 127, F::signed64 },
            { "Decay2",   0x30, note, 0x0F, 0, 127, F::signed64 } } });
        return items;
    }();

    static const std::vector<MenuItem> effect {
        { "Reverb", ItemKind::params, {
            { "RevType",  0x02, 0x01, 0x00, 0, (int) reverbTypes.size() - 1, F::revType },
            { "RevRtn",   0x02, 0x01, 0x0C, 0, 127, F::plain },
            { "RevPan",   0x02, 0x01, 0x0D, 1, 127, F::pan } } },
        { "Chorus", ItemKind::params, {
            { "ChoType",  0x02, 0x01, 0x20, 0, (int) chorusTypes.size() - 1, F::choType },
            { "ChoRtn",   0x02, 0x01, 0x2C, 0, 127, F::plain },
            { "ChoPan",   0x02, 0x01, 0x2D, 1, 127, F::pan },
            { "Cho>Rev",  0x02, 0x01, 0x2E, 0, 127, F::plain } } },
        { "Variatn", ItemKind::params, {
            { "VarType",  0x02, 0x01, 0x40, 0, (int) variationTypes.size() - 1, F::varType },
            { "VarConn",  0x02, 0x01, 0x5A, 0, 1,   F::varConnect },
            { "VarPart",  0x02, 0x01, 0x5B, 0, 16,  F::varPart },
            { "VarRtn",   0x02, 0x01, 0x56, 0, 127, F::plain },
            { "VarPan",   0x02, 0x01, 0x57, 1, 127, F::pan },
            { "Var>Rev",  0x02, 0x01, 0x58, 0, 127, F::plain },
            { "Var>Cho",  0x02, 0x01, 0x59, 0, 127, F::plain } } } };

    static const std::vector<MenuItem> util {
        { "System", ItemKind::params, {
            { "M.Tune",   0x00, 0x00, 0x00, 0, 2047, F::masterTune },
            { "DevNo.",   -1,   0,    0,    0, 16,   F::devNo },
            { "MuteLock", unitSetting, 0, Mu50Engine::muteLock,   0, 1, F::onOff },
            { "RcvGMExc", unitSetting, 0, Mu50Engine::rcvGmExcl,  0, 1, F::onOff },
            { "RcvSysEx", unitSetting, 0, Mu50Engine::rcvSysExcl, 0, 1, F::onOff },
            { "RcvBnkSl", unitSetting, 0, Mu50Engine::rcvBankSel, 0, 1, F::onOff },
            { "Contrast", unitSetting, 0, Mu50Engine::contrast,   1, 8, F::plain } } },
        { "DumpOut",  ItemKind::dumpOut, {} },
        { "Init",     ItemKind::initialize, {} },
        { "Demo",     ItemKind::demo, {} } };

    switch (a)
    {
        case Area::edit:   return drumPart ? editDrum : edit;
        case Area::effect: return effect;
        case Area::util:   return util;
    }

    return edit;
}

juce::String Mu50Panel::areaName (Area a)
{
    switch (a)
    {
        case Area::edit:   return "EDIT";
        case Area::effect: return "EFFECT";
        case Area::util:   return "UTIL";
    }

    return {};
}

Mu50Panel::Mu50Panel (Mu50Engine& e, std::function<void (const Bytes&)> sendToEngine)
    : engine (e), send (std::move (sendToEngine))
{
    rebuildEffectMenu();
}

//==============================================================================
const std::vector<Mu50Panel::Param>& Mu50Panel::currentParams() const
{
    static const std::vector<Param> single { Param::rcvCh, Param::bank, Param::program, Param::volume,
                                             Param::expression, Param::pan, Param::revSend, Param::choSend,
                                             Param::varSend, Param::noteShift };

    static const std::vector<Param> all { Param::devNo, Param::masterVolume, Param::revReturn,
                                          Param::choReturn, Param::varReturn, Param::transpose };

    // PERFORM: the performance is chosen in All Part, with the MIDI channel of the 4 parts.
    static const std::vector<Param> performAll { Param::pfmBank, Param::pfmNumber, Param::pfmChannel, Param::devNo,
                                                 Param::masterVolume, Param::revReturn, Param::choReturn,
                                                 Param::varReturn, Param::transpose };

    if (allPart)
        return performing() ? performAll : all;

    return single;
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

bool Mu50Panel::variationIsInsertion() const
{
    return engine.getEffectRaw (0x5A) == 0;
}

int Mu50Panel::maxValue (Param p) const
{
    // Variation as an insertion: VarSend only says whether this part goes through it.
    if (p == Param::varSend && variationIsInsertion())
        return 1;

    switch (p)
    {
        case Param::rcvCh:     return performing() ? 1 : 16;   // PERFORM: part on / off
        case Param::devNo:
        case Param::pfmChannel: return 16;
        case Param::pfmBank:   return 1;
        case Param::pfmNumber: return Mu50Pfm::numPerformances - 1;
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
        case Param::pfmBank:      return "PfmBank";
        case Param::pfmNumber:    return "PfmNo.";
        case Param::pfmChannel:   return "Rcv CH";
    }

    return {};
}

juce::String Mu50Panel::format (Param p, int v) const
{
    switch (p)
    {
        case Param::rcvCh:     return performing() ? juce::String (v != 0 ? "on" : "off")
                                              : v >= channelOff ? "off" : juce::String (v + 1);
        case Param::pfmChannel: return v >= 16 ? "all" : juce::String (v + 1);
        case Param::pfmBank:   return v == 0 ? "Pre" : "Int";
        case Param::pfmNumber: return juce::String (v + 1).paddedLeft ('0', 3);
        case Param::devNo:     return v >= deviceAll ? "all" : juce::String (v + 1);
        case Param::bank:      return juce::String (v).paddedLeft ('0', 3);
        case Param::program:   return juce::String (v + 1).paddedLeft ('0', 3);
        case Param::noteShift:
        case Param::transpose: return signedValue (v - 0x40);
        case Param::varSend:   return variationIsInsertion() ? (v != 0 ? "on" : "off") : juce::String (v);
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
        case Param::rcvCh:        return performing() ? (pt.receiveChannel.load() != 0x7F ? 1 : 0)
                                                      : juce::jmin (channelOff, pt.receiveChannel.load());
        case Param::pfmBank:      return perfBank;
        case Param::pfmNumber:    return perfNumber;
        case Param::pfmChannel:   return engine.performChannel.load();
        case Param::bank:         return pt.bankMsb.load() != 0 ? pt.bankMsb.load() : pt.bankLsb.load();
        case Param::program:      return pt.program.load();
        case Param::volume:       return pt.volume.load();
        case Param::expression:   return pt.expression.load();
        case Param::pan:          return pt.pan.load();
        case Param::revSend:      return pt.reverbSend.load();
        case Param::choSend:      return pt.chorusSend.load();
        case Param::varSend:      return variationIsInsertion() ? (engine.getEffectRaw (0x5B) == part ? 1 : 0)
                                                                : pt.variationSend.load();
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
        case Param::rcvCh:        return performing() ? xg (0x08, part, 0x04, v != 0 ? 0 : 0x7F)
                                                      : xg (0x08, part, 0x04, v >= channelOff ? 0x7F : v);
        case Param::bank:         return xg (0x08, part, 0x02, v);
        case Param::program:      return xg (0x08, part, 0x03, v);
        case Param::volume:       return xg (0x08, part, 0x0B, v);
        case Param::pan:          return xg (0x08, part, 0x0E, v);
        case Param::revSend:      return xg (0x08, part, 0x13, v);
        case Param::choSend:      return xg (0x08, part, 0x12, v);
        case Param::varSend:      // insertion: the part is chosen (or no part any more)
            return variationIsInsertion() ? xg (0x02, 0x01, 0x5B, v != 0 ? part : 0x7F)
                                          : xg (0x08, part, 0x14, v);
        case Param::noteShift:    return xg (0x08, part, 0x08, v);
        case Param::masterVolume: return xg (0x00, 0x00, 0x04, v);
        case Param::transpose:    return xg (0x00, 0x00, 0x06, v);
        case Param::revReturn:    return xg (0x02, 0x01, 0x0C, v);
        case Param::choReturn:    return xg (0x02, 0x01, 0x2C, v);
        case Param::varReturn:    return xg (0x02, 0x01, 0x56, v);

        case Param::expression:
        {
            // Expression is not an XG part parameter: the MU50 shows the control change.
            const int pc = engine.performChannel.load();
            const int ch = performing() ? (engine.getPart (part).receiveChannel.load() == 0x7F ? 16 : pc >= 16 ? 0 : pc)
                                        : engine.getPart (part).receiveChannel.load();

            if (ch > 15)
                return {};

            return { (juce::uint8) (0xB0 | ch), 0x0B, (juce::uint8) v };
        }

        case Param::pfmBank:
        case Param::pfmNumber:
        case Param::pfmChannel:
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

    if (p == Param::pfmChannel)
    {
        engine.performChannel = v;
        return;
    }

    if (p == Param::pfmBank || p == Param::pfmNumber)
    {
        loadPerformance (p == Param::pfmBank ? v : perfBank, p == Param::pfmNumber ? v : perfNumber);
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
// The menu can get shorter under the cursor (DrumSetup goes away when the
// part stops being a drum part), so always read the position through this.
int Mu50Panel::menuPos() const
{
    return juce::jlimit (0, (int) menuFor (area).size() - 1, menuIndex[(size_t) area]);
}

const Mu50Panel::MenuItem& Mu50Panel::currentItem() const
{
    return menuFor (area)[(size_t) menuPos()];
}

const Mu50Panel::EditParam& Mu50Panel::currentEditParam() const
{
    const auto& params = currentItem().params;
    const int index = paramIndex[(size_t) area][(size_t) juce::jlimit (0, 15, menuPos())];
    return params[(size_t) juce::jlimit (0, (int) params.size() - 1, index)];
}

int Mu50Panel::getEditValue (const EditParam& p, int partIndex) const
{
    if (pendingEdit.param == &p && (p.mm != -1 || pendingEdit.part == partIndex)
        && (p.mm != -2 || pendingEdit.note == drumNote)
        && juce::Time::getMillisecondCounter() - pendingEdit.time < pendingMs)
        return pendingEdit.value;

    if (p.hh == -2)
        return drumNote;

    if (p.hh == pfmNameChar)
        return (int) perfName.paddedRight (' ', Mu50Pfm::nameLength)[p.ll];

    if (p.hh == pfmJob)
        return pfmJobValues[(size_t) p.ll];

    if (p.hh == unitSetting)
        return engine.settings[(size_t) p.ll].load();

    if (p.hh == 0x30)
    {
        const int raw = engine.getDrumRaw (engine.getDrumSetupOfPart (partIndex), drumNote, p.ll);
        return isDrumVarSendSwitch (p) ? (raw != 0 ? 1 : 0) : raw;
    }

    if (p.fmt == Fmt::devNo)
        return engine.deviceNumber.load();

    if (p.hh == 0x00)
    {
        if (p.fmt == Fmt::masterTune)
            return (engine.getSystemRaw (0) << 12) | (engine.getSystemRaw (1) << 8)
                 | (engine.getSystemRaw (2) << 4) | engine.getSystemRaw (3);

        return engine.getSystemRaw (p.ll);
    }

    if (p.hh == 0x02)
    {
        if (auto* types = typeList (p.fmt))
        {
            const int msb = engine.getEffectRaw (p.ll), lsb = engine.getEffectRaw (p.ll + 1);

            for (size_t i = 0; i < types->size(); ++i)
                if ((*types)[i].msb == msb && (*types)[i].lsb == lsb)
                    return (int) i;

            return 0; // unknown type: shown as the first entry
        }

        if (p.fmt == Fmt::fxParam2)
            return (engine.getEffectRaw (p.ll) << 7) | engine.getEffectRaw (p.ll + 1);

        const int v = engine.getEffectRaw (p.ll);
        return p.fmt == Fmt::varPart ? (v > 15 ? 16 : v) : v;
    }

    // Multi Part. A few parameters also change through ordinary MIDI messages:
    // read them from the engine's live values.
    const auto& pt = engine.getPart (partIndex);

    switch (p.ll)
    {
        case 0x05: return pt.monoPoly.load();
        case 0x07: return pt.partMode.load();
        case 0x11: return pt.dryLevel.load();
        case 0x09: return (engine.getPartRaw (partIndex, 0x09) << 4) | engine.getPartRaw (partIndex, 0x0A);
        default:   return engine.getPartRaw (partIndex, p.ll);
    }
}

Mu50Panel::Bytes Mu50Panel::editMessage (const EditParam& p, int v) const
{
    if (p.hh < 0)
        return {};

    const int mm = p.mm == -1 ? part : p.mm == -2 ? drumNote : p.mm;
    const int hh = p.hh == 0x30 ? 0x30 + engine.getDrumSetupOfPart (part) : p.hh;
    auto bytes = xg (hh, mm, p.ll, v);
    bytes.pop_back(); // F7
    bytes.pop_back(); // the single data byte, replaced below if needed

    switch (p.fmt)
    {
        case Fmt::detune:      // two nibbles at 09 and 0A
            bytes.push_back ((juce::uint8) ((v >> 4) & 0x0F));
            bytes.push_back ((juce::uint8) (v & 0x0F));
            break;

        case Fmt::masterTune:  // four nibbles at 00..03
            for (int shift : { 12, 8, 4, 0 })
                bytes.push_back ((juce::uint8) ((v >> shift) & 0x0F));
            break;

        case Fmt::revType:
        case Fmt::choType:
        case Fmt::varType:     // type MSB and LSB
        {
            const auto& t = (*typeList (p.fmt))[(size_t) v];
            bytes.push_back ((juce::uint8) t.msb);
            bytes.push_back ((juce::uint8) t.lsb);
            break;
        }

        case Fmt::varPart:
            bytes.push_back ((juce::uint8) (v >= 16 ? 0x7F : v));
            break;

        case Fmt::fxParam2:    // variation parameters 1-10: MSB, LSB
            bytes.push_back ((juce::uint8) ((v >> 7) & 0x7F));
            bytes.push_back ((juce::uint8) (v & 0x7F));
            break;

        case Fmt::plain:
            bytes.push_back ((juce::uint8) (isDrumVarSendSwitch (p) ? (v != 0 ? 0x7F : 0) : (v & 0x7F)));
            break;

        default:
            bytes.push_back ((juce::uint8) (v & 0x7F));
            break;
    }

    bytes.push_back (0xF7);
    return bytes;
}

bool Mu50Panel::isDrumVarSendSwitch (const EditParam& p) const
{
    return p.hh == 0x30 && p.ll == 0x07 && variationIsInsertion();
}

int Mu50Panel::editMax (const EditParam& p) const
{
    return isDrumVarSendSwitch (p) ? 1 : p.max;
}

void Mu50Panel::setEditValue (const EditParam& p, int v)
{
    v = juce::jlimit (p.min, editMax (p), v);

    if (p.fmt == Fmt::devNo)
    {
        engine.deviceNumber = v;
        return;
    }

    if (p.hh == -2)
    {
        drumNote = v;
        return;
    }

    if (p.hh == pfmNameChar)
    {
        auto name = perfName.paddedRight (' ', Mu50Pfm::nameLength);
        perfName = name.substring (0, p.ll) + juce::String::charToString ((juce::juce_wchar) v)
                 + name.substring (p.ll + 1);
        perfName = perfName.trimEnd();
        return;
    }

    if (p.hh == pfmJob)
    {
        pfmJobValues[(size_t) p.ll] = v;
        return;
    }

    if (p.hh == unitSetting)
    {
        engine.settings[(size_t) p.ll] = v;
        return;
    }

    // TG300B, C/M, DOC: Part Mode "Drum" can't be chosen, only DrumS1 / DrumS2.
    if (p.fmt == Fmt::partMode && v == 1 && engine.soundMode.load() != Mu50Engine::xgMode)
        v = getEditValue (p) == 0 ? 2 : 0;

    pendingEdit = { part, drumNote, &p, v, juce::Time::getMillisecondCounter() };
    send (editMessage (p, v));
}

juce::String Mu50Panel::formatEdit (const EditParam& p, int v) const
{
    switch (p.fmt)
    {
        case Fmt::plain:      return isDrumVarSendSwitch (p) ? juce::String (v != 0 ? "on" : "off") : juce::String (v);
        case Fmt::signed64:   return signedValue (v - 64);
        case Fmt::semis:      return signedValue (v - 0x40);
        case Fmt::onOff:      return v != 0 ? "on" : "off";
        case Fmt::monoPoly:   return v == 0 ? "mono" : "poly";
        case Fmt::varConnect: return v == 0 ? "Ins" : "Sys";
        case Fmt::varPart:    return v >= 16 ? "off" : juce::String (v + 1);
        case Fmt::devNo:      return v >= deviceAll ? "all" : juce::String (v + 1);
        case Fmt::note:       return noteName (v);
        case Fmt::drumNote:   return noteName (v) + " (" + juce::String (v) + ")";
        case Fmt::drumPan:    return v == 0 ? "Rnd" : v == 64 ? "C" : v < 64 ? "L" + juce::String (64 - v) : "R" + juce::String (v - 64);
        case Fmt::altGroup:   return v == 0 ? "off" : juce::String (v);
        case Fmt::keyAssign:  return v == 0 ? "single" : "multi";
        case Fmt::detune:     return tenths (v - 128) + "Hz";
        case Fmt::masterTune: return tenths (v - 1024);
        case Fmt::pan:        return v == 64 ? "C" : v < 64 ? "L" + juce::String (64 - v) : "R" + juce::String (v - 64);
        case Fmt::partMode:
        {
            static const char* modes[] = { "Normal", "Drum", "DrumS1", "DrumS2" };
            return modes[juce::jlimit (0, 3, v)];
        }
        case Fmt::revType:
        case Fmt::choType:
        case Fmt::varType:    return (*typeList (p.fmt))[(size_t) v].name;
        case Fmt::fxParam:
        case Fmt::fxParam2:   return Mu50FxParams::format ((Mu50FxParams::Unit) p.unit, v);
        case Fmt::pfmBank:    return v == 0 ? "Pre" : "Int";
        case Fmt::pfmNo:
        {
            const bool preset = p.ll == copySrcNo && pfmJobValues[copySrcBank] == 0;
            const auto& pf = preset ? Mu50Pfm::presets()[(size_t) v] : internalMemory.get (v);
            return juce::String (v + 1).paddedLeft ('0', 3) + " " + pf.name;
        }
        case Fmt::pfmChar:
        {
            // the letter, then the whole name
            return juce::String::charToString ((juce::juce_wchar) v) + "  " + perfName;
        }
    }

    return juce::String (v);
}

void Mu50Panel::openArea (Area a)
{
    area = a;
    page = Page::menu;
    lastEnterTime = 0;
}

void Mu50Panel::showInfo (const juce::String& title, const juce::String& text)
{
    infoReturnPage = page;
    infoTitle = title;
    infoText = text;
    page = Page::info;
}

//==============================================================================
void Mu50Panel::pressPlay()
{
    clearDisplayMessages();
    page = Page::play;
}

void Mu50Panel::pressEdit()
{
    clearDisplayMessages();
    allPart = false;
    openArea (Area::edit);
}

void Mu50Panel::pressEffect() { clearDisplayMessages(); openArea (Area::effect); }
void Mu50Panel::pressUtil()   { clearDisplayMessages(); openArea (Area::util); }

void Mu50Panel::pressMode()
{
    clearDisplayMessages();
    modeCursor = engine.soundMode.load();
    page = Page::mode;
}

void Mu50Panel::pressMuteSolo()
{
    clearDisplayMessages();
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
    clearDisplayMessages();
    const auto now = juce::Time::getMillisecondCounter();

    switch (page)
    {
        case Page::play:
        case Page::params:
            if (page == Page::params && area == Area::edit && performing()
                && (juce::String (currentItem().name) == "Copy" || juce::String (currentItem().name) == "Store"))
            {
                runPerformanceJob (juce::String (currentItem().name) == "Store");
                lastEnterTime = 0;
                return;
            }

            if (lastEnterTime != 0 && now - lastEnterTime < doublePressMs)
            {
                sysexReturnPage = page;
                page = Page::sysex;
                lastEnterTime = 0;
                return;
            }

            lastEnterTime = now;
            return;

        case Page::menu:
        {
            const auto& item = currentItem();
            lastEnterTime = 0;

            if (item.kind == ItemKind::params)
                page = Page::params;
            else if (item.kind == ItemKind::dumpOut)
                showInfo ("DumpOut", dumpOut ? dumpOut() : juce::String ("Pas disponible"));
            else if (item.kind == ItemKind::demo && runDemo)
            {
                runDemo (true);
                page = Page::play;   // the demo writes on the LCD; any button stops it
            }
            else if (item.kind == ItemKind::initialize)
                page = Page::confirm;
            else
                showInfo (item.name, "Pas emule ici");
            return;
        }

        case Page::confirm:
            runInit();
            return;

        case Page::mode:
            applyModeCursor();
            page = Page::play;
            return;

        case Page::sysex:
        case Page::info:
            return;
    }
}

void Mu50Panel::applyModeCursor()
{
    modeCursor = juce::jlimit (0, numModes - 1, modeCursor);

    if (modeCursor == Mu50Engine::performMode)
    {
        if (! performing())
        {
            // Into PERFORM: the unit is re-initialised for 4 parts on one
            // channel, then the current performance is loaded.
            engine.soundMode = Mu50Engine::performMode;
            send (xg (0x00, 0x00, 0x7E, 0x00));
            loadPerformance (perfBank, perfNumber);
            allPart = true;
            part = 0;
        }
        return;
    }

    if (engine.soundMode.load() != modeCursor)
    {
        engine.soundMode = modeCursor;
        engine.resetRequested = true; // a mode change re-initialises the unit
    }
}

namespace
{
    const char* const initNames[] = { "XG Init", "GM Init", "DrumInit", "FactSet", "C/M Init", "DOC Init" };
    constexpr int numInits = 6;
}

void Mu50Panel::runInit()
{
    switch (initChoice)
    {
        case 2:  engine.drumResetRequested = true; break;          // Drum Setup only
        case 3:                                                    // factory settings
            for (int id = 0; id < Mu50Engine::numSettings; ++id)
                engine.settings[(size_t) id] = Mu50Engine::settingDefault (id);

            engine.deviceNumber = deviceAll;
            engine.soundMode = Mu50Engine::xgMode;
            engine.muteMask = 0;
            muteMode = MuteMode::normal;
            engine.resetRequested = true;
            if (onFactorySet)
                onFactorySet();
            break;
        case 4:                                                    // C/M Init: C/M mode, initialised
            engine.soundMode = Mu50Engine::cmMode;
            engine.resetRequested = true;
            break;
        case 5:                                                    // DOC Init
            engine.soundMode = Mu50Engine::docMode;
            engine.resetRequested = true;
            break;
        default:                                                   // XG / GM Init: XG mode
            engine.soundMode = Mu50Engine::xgMode;
            engine.resetRequested = true;
            break;
    }

    page = Page::menu;
    showInfo (initNames[initChoice], "Termine !");
}

void Mu50Panel::pressExit()
{
    clearDisplayMessages();
    switch (page)
    {
        case Page::play:    allPart = ! allPart; return;
        case Page::sysex:   page = sysexReturnPage; return;
        case Page::info:    page = infoReturnPage; return;
        case Page::params:
        case Page::confirm: page = Page::menu; return;
        case Page::menu:
        case Page::mode:    page = Page::play; return;
    }
}

void Mu50Panel::pressPart (int delta)
{
    clearDisplayMessages();
    if (page == Page::params && onDrumSetup())
    {
        // Drum Setup: PART chooses the drum note, like on the real unit.
        drumNote = juce::jlimit (13, 84, drumNote + delta);
        return;
    }

    if (page == Page::menu || page == Page::params)
    {
        if (area == Area::effect)
        {
            // In Effect Edit, PART switches between Reverb, Chorus and Variation.
            auto& i = menuIndex[(size_t) area];
            i = juce::jlimit (0, (int) menuFor (area).size() - 1, i + delta);
        }
        else if (area == Area::edit)
        {
            part = juce::jlimit (0, lastPart(), part + delta);
        }
        return;
    }

    if (page != Page::play)
        page = Page::play;

    if (allPart)
    {
        allPart = false;
        return;
    }

    part = juce::jlimit (0, lastPart(), part + delta);
}

void Mu50Panel::pressBothParts()
{
    clearDisplayMessages();
    page = Page::play;
    allPart = ! allPart;
}

void Mu50Panel::pressSelect (int delta)
{
    clearDisplayMessages();
    switch (page)
    {
        case Page::play:
        {
            auto& index = allPart ? allParamIndex : singleParamIndex;
            index = juce::jlimit (0, (int) currentParams().size() - 1, index + delta);
            return;
        }

        case Page::menu:
        {
            auto& i = menuIndex[(size_t) area];
            i = juce::jlimit (0, (int) menuFor (area).size() - 1, i + delta);
            return;
        }

        case Page::params:
        {
            auto& i = paramIndex[(size_t) area][(size_t) juce::jlimit (0, 15, menuPos())];
            i = juce::jlimit (0, (int) currentItem().params.size() - 1, i + delta);
            return;
        }

        case Page::confirm:
            initChoice = juce::jlimit (0, numInits - 1, initChoice + delta);
            return;

        case Page::mode:
            // VALUE and SELECT both change the mode at once, like the real unit.
            modeCursor = juce::jlimit (0, numModes - 1, modeCursor + delta);
            applyModeCursor();
            return;

        default:
            return;
    }
}

int Mu50Panel::draggableValueSpan() const
{
    const auto shown = page == Page::sysex ? sysexReturnPage : page;

    if (shown == Page::play)
    {
        const auto p = currentParam();

        // PERFORM: each step would load a performance (and lose the edits)
        if (p == Param::pfmBank || p == Param::pfmNumber)
            return 0;

        return maxValue (p) - minValue (p);
    }

    if (shown == Page::params)
    {
        const auto& p = currentEditParam();

        if (p.fmt == Fmt::pfmBank || p.fmt == Fmt::pfmNo)
            return 0;

        return editMax (p) - p.min;
    }

    return 0;
}

void Mu50Panel::pressValue (int delta)
{
    clearDisplayMessages();
    // On the SysEx page VALUE still changes the parameter, and the message
    // shown follows it live, like on the real unit.
    if (page == Page::sysex)
    {
        page = sysexReturnPage;
        pressValue (delta);
        page = Page::sysex;
        return;
    }

    switch (page)
    {
        case Page::play:
        {
            const auto p = currentParam();
            setValue (p, getValue (p) + delta);
            return;
        }

        case Page::params:
        {
            const auto& p = currentEditParam();
            setEditValue (p, getEditValue (p) + delta);
            return;
        }

        case Page::menu:
        case Page::confirm:
            pressSelect (delta > 0 ? 1 : -1);
            return;

        case Page::mode:
            // Like the real unit: VALUE changes the mode at once, EXIT leaves.
            pressSelect (delta > 0 ? 1 : -1);
            return;

        default:
            return;
    }
}

void Mu50Panel::nudgeIcon (const juce::String& icon, int delta)
{
    if (page == Page::sysex && icon != "PART")
    {
        // Stay on the SysEx page: it now shows this parameter's message.
        sysexReturnPage = Page::play;
        page = Page::play;
        nudgeIcon (icon, delta);
        page = Page::sysex;
        return;
    }

    if (icon == "PART")
    {
        page = Page::play;
        allPart = false;
        part = juce::jlimit (0, lastPart(), part + delta);
        return;
    }

    Param p;

    if      (icon == "MIDI") p = Param::rcvCh;
    else if (icon == "BANK") p = Param::program;
    else if (icon == "VOL")  p = Param::volume;
    else if (icon == "EXP")  p = Param::expression;
    else if (icon == "PAN")  p = Param::pan;
    else if (icon == "REV")  p = Param::revSend;
    else if (icon == "CHO")  p = Param::choSend;
    else if (icon == "VAR")  p = Param::varSend;
    else if (icon == "KEY")  p = Param::noteShift;
    else return;

    // Show the parameter on the LCD while it changes, as if chosen with SELECT.
    page = Page::play;
    allPart = false;
    const auto& params = currentParams();

    for (size_t i = 0; i < params.size(); ++i)
        if (params[i] == p)
            singleParamIndex = (int) i;

    if (delta == 0)
        return; // a click only selects the parameter

    int v = getValue (p) + delta;

    if (p == Param::pan && v < 1)
        v = 1;   // the mouse stops at L63 (hard left); "random" stays reachable with VALUE or the list

    setValue (p, v);
}

void Mu50Panel::resetIcon (const juce::String& icon)
{
    struct Default { const char* icon; Param param; int value; };
    static const Default defaults[] = {
        { "VOL", Param::volume, 100 }, { "EXP", Param::expression, 127 }, { "PAN", Param::pan, 64 },
        { "REV", Param::revSend, 40 }, { "CHO", Param::choSend, 0 },      { "VAR", Param::varSend, 0 },
        { "KEY", Param::noteShift, 0x40 } };

    for (const auto& d : defaults)
    {
        if (icon == d.icon)
        {
            nudgeIcon (icon, 0); // select it so the LCD shows it
            setValue (d.param, d.value);
            return;
        }
    }
}

//==============================================================================
Mu50Panel::ClickKind Mu50Panel::getClickKind() const
{
    const Page pg = page == Page::sysex ? sysexReturnPage : page;

    switch (pg)
    {
        case Page::play:
        {
            const auto p = currentParam();
            return (p == Param::bank || p == Param::program) ? ClickKind::voices : ClickKind::values;
        }

        case Page::params:
        case Page::menu:
        case Page::mode:
            return ClickKind::values;

        default:
            return ClickKind::none;
    }
}

Mu50Panel::ChoiceList Mu50Panel::getValueChoices (int maxEntries) const
{
    ChoiceList list;

    auto range = [&list, maxEntries] (int lo, int hi, int current, const std::function<juce::String (int)>& label)
    {
        const int count = hi - lo + 1;
        const int limit = juce::jmax (1, maxEntries);
        const int step = juce::jmax (1, (count + limit - 1) / limit); // at most ~maxEntries entries

        for (int v = lo; v <= hi; v += step)
            list.items.push_back ({ v, label (v) });

        list.current = current;
    };

    const Page pg = page == Page::sysex ? sysexReturnPage : page;

    switch (pg)
    {
        case Page::play:
        {
            const auto p = currentParam();
            list.title = nameOf (p);
            range (minValue (p), maxValue (p), getValue (p), [this, p] (int v)
            {
                if (p != Param::pfmNumber)
                    return format (p, v);

                // the list of performances also names them
                const auto& pf = perfBank == 0 ? Mu50Pfm::presets()[(size_t) v] : internalMemory.get (v);
                return format (p, v) + "  " + pf.name;
            });
            break;
        }

        case Page::params:
        {
            const auto& ep = currentEditParam();
            list.title = ep.name;
            range (ep.min, editMax (ep), getEditValue (ep), [this, &ep] (int v)
            {
                // The list of drum notes also names each drum sound.
                if (ep.fmt == Fmt::drumNote)
                    return formatEdit (ep, v) + "  " + engine.getDrumSoundName (part, v);

                return formatEdit (ep, v);
            });
            break;
        }

        case Page::menu:
        {
            const auto& menu = menuFor (area);
            list.title = areaName (area);

            for (size_t i = 0; i < menu.size(); ++i)
                list.items.push_back ({ (int) i, menu[i].name });

            list.current = menuPos();
            break;
        }

        case Page::confirm:
            list.title = "Init";

            for (int i = 0; i < numInits; ++i)
                list.items.push_back ({ i, initNames[i] });

            list.current = initChoice;
            break;

        case Page::mode:
            list.title = "MODE";

            for (int i = 0; i < numModes; ++i)
                list.items.push_back ({ i, modeNames[i] });

            list.current = engine.soundMode.load();
            break;

        default:
            break;
    }

    return list;
}

bool Mu50Panel::setPartBarValue (int partIndex, float fraction)
{
    if (page != Page::params || partIndex < 0 || partIndex >= Mu50Engine::numParts)
        return false;

    const auto& ep = currentEditParam();

    if (ep.mm != -1 || ep.hh == -2 || ep.fmt == Fmt::devNo)
        return false;   // not a per-part parameter: no bars on the LCD

    if (performing() && partIndex >= Mu50Engine::performParts)
        return false;

    part = partIndex;
    allPart = false;
    const int lo = ep.min, hi = editMax (ep);
    setEditValue (ep, lo + juce::roundToInt (juce::jlimit (0.0f, 1.0f, fraction) * (float) (hi - lo)));
    return true;
}

void Mu50Panel::chooseValue (int value)
{
    if (page == Page::sysex)
    {
        page = sysexReturnPage;
        chooseValue (value);
        page = Page::sysex;
        return;
    }

    switch (page)
    {
        case Page::play:    setValue (currentParam(), value); break;
        case Page::params:  setEditValue (currentEditParam(), value); break;
        case Page::menu:    menuIndex[(size_t) area] = juce::jlimit (0, juce::jmax (0, (int) menuFor (area).size() - 1), value);
                            lastEnterTime = 0; pressEnter(); break;
        case Page::mode:    modeCursor = juce::jlimit (0, numModes - 1, value); pressEnter(); break;
        case Page::confirm: initChoice = juce::jlimit (0, numInits - 1, value); break;
        default: break;
    }
}

std::vector<Mu50Panel::VoiceGroup> Mu50Panel::getVoiceGroups() const
{
    std::vector<VoiceGroup> groups;
    const bool drum = engine.getPart (part).isDrum();
    auto banks = engine.getSoundFontBanks();

    if (drum)
    {
        // XG kits (127), XG SFX kits (126); GS kits (128) only if there are no XG kits.
        const bool hasXgKits = std::find (banks.begin(), banks.end(), 127) != banks.end();
        banks.erase (std::remove_if (banks.begin(), banks.end(), [hasXgKits] (int b)
                     { return ! (b == 127 || b == 126 || (b == 128 && ! hasXgKits)); }), banks.end());
        std::sort (banks.begin(), banks.end(), std::greater<int>());
    }
    else
    {
        banks.erase (std::remove_if (banks.begin(), banks.end(), [] (int b) { return b >= 126; }), banks.end());
    }

    for (int b : banks)
    {
        VoiceGroup g;
        g.bank = b;
        g.title = drum ? (b == 126 ? juce::String ("Kits SFX") : juce::String ("Kits de batterie"))
                       : "Bank " + juce::String (b).paddedLeft ('0', 3) + (b == 64 ? " (SFX)" : "");

        for (int prg = 0; prg < 128; ++prg)
        {
            const auto name = engine.getPresetName (b, prg);

            if (name.isNotEmpty())
                g.programs.push_back ({ prg, juce::String (prg + 1).paddedLeft ('0', 3) + "  " + name });
        }

        if (! g.programs.empty())
            groups.push_back (std::move (g));
    }

    return groups;
}

int Mu50Panel::getCurrentVoiceBank() const
{
    const auto& pt = engine.getPart (part);

    if (pt.isDrum())
        return pt.bankMsb.load() == 126 ? 126 : 127;

    return pt.bankMsb.load() == 64 ? 64 : pt.bankLsb.load();
}

int Mu50Panel::getCurrentProgram() const
{
    return getValue (Param::program);
}

void Mu50Panel::chooseVoice (int bank, int program)
{
    const bool drum = engine.getPart (part).isDrum();
    const int msb = drum ? (bank == 126 ? 126 : 127) : (bank == 64 ? 64 : 0);
    const int lsb = drum || bank == 64 || bank > 127 ? 0 : bank;

    send (xg (0x08, part, 0x01, msb));
    send (xg (0x08, part, 0x02, lsb));
    setValue (Param::program, program);
}

//==============================================================================
juce::String Mu50Panel::toHex (const Bytes& bytes)
{
    juce::StringArray parts;

    for (auto b : bytes)
        parts.add (juce::String::toHexString ((int) b).paddedLeft ('0', 2).toUpperCase());

    return parts.joinIntoString (" ");
}

juce::String Mu50Panel::channelMessageHex() const
{
    const int ch = engine.getPart (part).receiveChannel.load();
    if (ch < 0 || ch > 15)
        return {};

    int cc = -1, value = 0;

    if (page == Page::params || (page == Page::sysex && sysexReturnPage == Page::params))
    {
        const auto& ep = currentEditParam();
        if (ep.hh != 0x08 || ep.mm != -1)
            return {};

        value = getEditValue (ep);
        switch (ep.ll)
        {
            case 0x18: cc = 74; break;   // cutoff
            case 0x19: cc = 71; break;   // resonance
            case 0x1A: cc = 73; break;   // attack
            case 0x1C: cc = 72; break;   // release
            case 0x67: cc = 65; break;   // portamento switch
            case 0x68: cc = 5;  break;   // portamento time
            default: return {};
        }
        if (cc == 65)
            value = value != 0 ? 127 : 0;
    }
    else if (page == Page::play || (page == Page::sysex && sysexReturnPage == Page::play))
    {
        const auto p = currentParam();
        value = getValue (p);
        switch (p)
        {
            case Param::volume:     cc = 7;  break;
            case Param::expression: cc = 11; break;
            case Param::pan:        cc = 10; break;
            case Param::revSend:    cc = 91; break;
            case Param::choSend:    cc = 93; break;
            case Param::varSend:    if (variationIsInsertion()) return {}; cc = 94; break;
            case Param::bank:       cc = 32; break;
            case Param::program:    return toHex ({ (juce::uint8) (0xC0 | ch), (juce::uint8) (value & 0x7F) });
            default: return {};
        }
    }
    else
    {
        return {};
    }

    return toHex ({ (juce::uint8) (0xB0 | ch), (juce::uint8) cc, (juce::uint8) (value & 0x7F) });
}

juce::String Mu50Panel::getCurrentMessageHex() const
{
    if (page == Page::params || (page == Page::sysex && sysexReturnPage == Page::params))
    {
        const auto& ep = currentEditParam();
        return toHex (editMessage (ep, getEditValue (ep)));
    }

    if (page == Page::confirm)
    {
        switch (initChoice)
        {
            case 1:  return "F0 7E 7F 09 01 F7";              // GM System On
            case 2:  return "F0 43 10 4C 00 00 7D 00 F7";     // Drum Setup Reset
            case 3:                                           // factory settings: no message
            case 4:                                           // C/M Init, DOC Init: a mode of the unit
            case 5:  return {};
            default: return "F0 43 10 4C 00 00 7E 00 F7";     // XG System On
        }
    }

    const auto p = currentParam();
    return toHex (messageFor (p, getValue (p)));
}

Mu50Panel::Screen Mu50Panel::getScreen() const
{
    Screen s;
    s.page = page;
    s.contrast = engine.settings[Mu50Engine::contrast].load();

    if (page == Page::play)
    {
        const auto now = juce::Time::getMillisecondCounter();
        s.showLetters = now < lettersUntil;
        s.showBitmap = now < bitmapUntil;

        for (size_t i = 0; i < engine.displayLetters.size(); ++i)
            s.letters += juce::String::charToString ((juce::juce_wchar) juce::jlimit (32, 126, engine.displayLetters[i].load()));

        for (size_t i = 0; i < s.bitmap.size(); ++i)
            s.bitmap[i] = (juce::uint8) engine.displayBitmap[i].load();
    }
    s.allPart = allPart;
    s.part = part;

    const auto& pt = engine.getPart (part);
    s.receiveChannel = juce::jmin (channelOff, pt.receiveChannel.load());

    if (performing())   // the performance's channel (17: all), or off
        s.receiveChannel = pt.receiveChannel.load() == 0x7F ? 16 : juce::jmin (17, engine.performChannel.load() + (engine.performChannel.load() >= 16 ? 1 : 0));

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
    s.variation = variationIsInsertion() ? (getValue (Param::varSend) != 0 ? 127 : 0) : getValue (Param::varSend);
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

    s.mode = modeNames[engine.soundMode.load()];

    if (performing() && allPart && (p == Param::pfmBank || p == Param::pfmNumber))
    {
        const juce::String a = juce::String::fromUTF8 ("\xe2\x96\xb6");
        s.playLine1 = a + (perfBank == 0 ? "Pre" : "Int") + format (Param::pfmNumber, perfNumber);
        s.playLine2 = perfName;
    }
    const juce::String arrow = juce::String::fromUTF8 ("\xe2\x96\xb6");
    const juce::String partLabel = "Part" + juce::String (part + 1).paddedLeft ('0', 2);

    switch (page)
    {
        case Page::sysex:
        {
            s.messageTitle = sysexReturnPage == Page::params ? juce::String (currentEditParam().name) : nameOf (p);
            s.message = getCurrentMessageHex(); // live: follows VALUE
            if (s.message.isEmpty())
                s.message = "(pas de message MIDI)";

            // Our choice for teaching: when a channel message (CC or Program
            // Change) on the part's channel does the same thing, show only that
            // one; the SysEx is shown only for settings that have no CC.
            const auto cc = channelMessageHex();
            if (cc.isNotEmpty())
            {
                s.message = cc;

                // and its number in decimal, set apart at the right: "= CC73"
                const auto bytes = juce::StringArray::fromTokens (cc, " ", "");
                if (bytes.size() >= 2)
                    s.messageNote = (cc.startsWith ("C") ? "= PC" : "= CC") + juce::String (bytes[1].getHexValue32());
            }
            break;
        }

        case Page::info:
            s.messageTitle = infoTitle;
            s.message = infoText;
            break;

        case Page::menu:
        {
            const auto& menu = menuFor (area);
            const int i = menuPos();
            s.leftTitle = areaName (area);
            s.leftSub = area == Area::edit ? partLabel : juce::String();
            s.line1 = arrow + menu[(size_t) i].name;
            s.line2 = i + 1 < (int) menu.size() ? " " + juce::String (menu[(size_t) i + 1].name) : juce::String();
            break;
        }

        case Page::params:
        {
            const auto& ep = currentEditParam();
            const int editValue = getEditValue (ep);
            s.leftTitle = currentItem().name;
            s.line1 = arrow + ep.name;
            s.line2 = "=" + formatEdit (ep, editValue);

            if (ep.mm == -2)
            {
                // Drum Setup: the left block shows the drum note being edited and
                // the name of its drum sound, as on the real unit.
                const auto sound = engine.getDrumSoundName (part, drumNote);
                s.leftTitle = noteName (drumNote) + " " + juce::String (drumNote);
                // Fit the name in 10 characters: shorten common words, then drop spaces.
                auto shortName = sound.length() <= 10 ? sound : sound.replace ("Standard ", "").replace ("Hi-Hat", "HH");

                if (shortName.length() > 10)
                    shortName = shortName.removeCharacters (" ").substring (0, 10);

                s.leftSub = sound.isEmpty() ? juce::String ("DrumSetup") : shortName;
            }
            else if (ep.mm == -1)
            {
                // Per-part parameter: a bar for each of the 16 parts, like the real LCD.
                s.hasPartBars = true;

                for (int pi = 0; pi < Mu50Engine::numParts; ++pi)
                    s.partBars[(size_t) pi] = (float) (getEditValue (ep, pi) - ep.min) / (float) juce::jmax (1, ep.max - ep.min);
            }
            else
            {
                s.leftSub = areaName (area);

                // Variation as an insertion with no part chosen: nothing can be heard.
                if (area == Area::effect && menuPos() == 2
                    && engine.getEffectRaw (0x5A) == 0 && engine.getEffectRaw (0x5B) > 15)
                    s.leftSub = "Part:off";
            }
            break;
        }

        case Page::confirm:
            s.leftTitle = "UTIL";
            s.leftSub = "Init";
            s.line1 = juce::String::charToString ((juce::juce_wchar) 0x25B6) + initNames[initChoice];
            s.line2 = "Sure?ENT";
            break;

        case Page::mode:
            s.leftTitle = "MODE";
            s.leftSub = "now " + juce::String (modeNames[engine.soundMode.load()]);
            s.line1 = arrow + modeNames[modeCursor];
            s.line2 = {};
            break;

        case Page::play:
            break;
    }


    // A reset received: its name, and a bar filling the second line, like a
    // confirmation that the unit got it.
    if (resetShownAt != 0)
    {
        const auto elapsed = juce::Time::getMillisecondCounter() - resetShownAt;

        if (elapsed < resetShowMs)
        {
            static const char* names[] = { "XG System On", "GM System On", "All Param Reset", "GS Reset", "DOC On" };
            const int kind = juce::jlimit (0, 4, engine.lastResetKind.load());
            const int filled = juce::jlimit (1, 21, (int) (elapsed * 21 / (resetShowMs - 300)) + 1);

            s.page = Page::info;
            s.messageTitle = names[kind];
            s.message = juce::String::repeatedString (juce::String::fromUTF8 ("\xe2\x96\xb6"), filled);
        }
    }
    return s;
}
