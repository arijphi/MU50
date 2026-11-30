#include "Mu50Manual.h"
#include "BinaryData.h"

namespace
{
    juce::String esc (const juce::String& s)
    {
        return s.replace ("&", "&amp;").replace ("<", "&lt;").replace (">", "&gt;");
    }

    // How a SoundFont bank is chosen with MIDI messages in XG mode.
    juce::String bankTitle (int bank, bool hasXgKits)
    {
        if (bank == 127) return "Kits de batterie : Bank MSB 127";
        if (bank == 126) return "Kits SFX : Bank MSB 126";
        if (bank == 128) return hasXgKits ? "Kits GS de la banque (non utilisés en XG)"
                                          : "Kits de batterie : Bank MSB 127 (kits GS de la banque)";
        if (bank == 64)  return "Sons SFX : Bank MSB 64, LSB 0";
        if (bank == 0)   return "Sons GM de base : Bank MSB 0, LSB 0";
        if (bank < 64)   return "Variations XG : Bank MSB 0, LSB " + juce::String (bank);
        return "Banque " + juce::String (bank) + " de la SoundFont (non utilisée en XG)";
    }
}

juce::String Mu50Manual::soundFontSection (const Mu50Engine& engine)
{
    juce::String html;
    const auto name = engine.getSoundFontName();

    if (name.isEmpty())
        return "<p>Aucune banque de sons n'est chargée pour l'instant.</p>\n";

    auto banks = engine.getSoundFontBanks();
    std::sort (banks.begin(), banks.end());
    const bool hasXgKits = std::find (banks.begin(), banks.end(), 127) != banks.end();

    int total = 0;
    juce::String body;

    for (int b : banks)
    {
        juce::StringArray items;

        for (int prg = 0; prg < 128; ++prg)
        {
            const auto preset = engine.getPresetName (b, prg);

            if (preset.isNotEmpty())
                items.add ("<div>" + juce::String (prg + 1).paddedLeft ('0', 3) + " " + esc (preset) + "</div>");
        }

        if (items.isEmpty())
            continue;

        total += items.size();
        body << "<h4>" << esc (bankTitle (b, hasXgKits)) << " &middot; " << items.size() << " son"
             << (items.size() > 1 ? "s" : "") << "</h4>\n<div class=\"cols\">\n" << items.joinIntoString ("\n") << "\n</div>\n";
    }

    html << "<p>Banque chargée : <b>" << esc (name) << "</b>, " << total << " sons et kits. "
         << "Les numéros sont ceux de l'écran (programme + 1). Cette liste est faite au moment où vous cliquez sur MANUEL : "
         << "avec une autre banque, rouvrez le manuel.</p>\n" << body;
    return html;
}

juce::String Mu50Manual::build (const Mu50Engine& engine)
{
    auto html = juce::String::fromUTF8 (BinaryData::MU50Manuel_html, BinaryData::MU50Manuel_htmlSize);
    return html.replace ("<!--VERSION-->", JucePlugin_VersionString)
               .replace ("<!--SOUNDFONT-->", soundFontSection (engine));
}

bool Mu50Manual::open (const Mu50Engine& engine)
{
   #if JUCE_MAC
    const auto folder = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                            .getChildFile ("Application Support").getChildFile ("Venus Audio").getChildFile ("MU50");
   #else
    const auto folder = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                            .getChildFile ("Venus Audio").getChildFile ("MU50");
   #endif

    const auto file = folder.getChildFile ("MU50-Manuel.html");

    if (! folder.createDirectory() || ! file.replaceWithText (build (engine), false, false, "\n"))
        return false;

    return file.startAsProcess();
}
