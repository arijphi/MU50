#include "Mu50Manual.h"
#include "BinaryData.h"

namespace
{
    juce::String esc (const juce::String& s)
    {
        return s.replace ("&", "&amp;").replace ("<", "&lt;").replace (">", "&gt;");
    }

    // How a SoundFont bank is chosen with MIDI messages in XG mode.
    juce::String bankTitle (int bank, bool hasXgKits, bool fr)
    {
        if (bank == 127) return fr ? "Kits de batterie : Bank MSB 127" : "Drum kits: Bank MSB 127";
        if (bank == 126) return fr ? "Kits SFX : Bank MSB 126" : "SFX kits: Bank MSB 126";
        if (bank == 128) return hasXgKits ? (fr ? "Kits GS de la banque (non utilisés en XG)" : "GS kits of the bank (not used in XG)")
                                          : (fr ? "Kits de batterie : Bank MSB 127 (kits GS de la banque)" : "Drum kits: Bank MSB 127 (GS kits of the bank)");
        if (bank == 64)  return fr ? "Sons SFX : Bank MSB 64, LSB 0" : "SFX sounds: Bank MSB 64, LSB 0";
        if (bank == 0)   return fr ? "Sons GM de base : Bank MSB 0, LSB 0" : "Basic GM sounds: Bank MSB 0, LSB 0";
        if (bank < 64)   return (fr ? "Variations XG : Bank MSB 0, LSB " : "XG variations: Bank MSB 0, LSB ") + juce::String (bank);
        return fr ? "Banque " + juce::String (bank) + " de la SoundFont (non utilisée en XG)"
                  : "SoundFont bank " + juce::String (bank) + " (not used in XG)";
    }
}

juce::String Mu50Manual::soundFontSection (const Mu50Engine& engine, bool fr)
{
    juce::String html;
    const auto name = engine.getSoundFontName();

    if (name.isEmpty())
        return fr ? "<p>Aucune banque de sons n'est chargée pour l'instant.</p>\n"
                  : "<p>No sound bank is loaded at the moment.</p>\n";

    auto banks = engine.getSoundFontBanks (Mu50Engine::Bank::main);
    std::sort (banks.begin(), banks.end());
    const bool hasXgKits = std::find (banks.begin(), banks.end(), 127) != banks.end();

    int total = 0;
    juce::String body;

    for (int b : banks)
    {
        juce::StringArray items;

        for (int prg = 0; prg < 128; ++prg)
        {
            const auto preset = engine.getPresetName (b, prg, Mu50Engine::Bank::main);

            if (preset.isNotEmpty())
                items.add ("<div>" + juce::String (prg + 1).paddedLeft ('0', 3) + " " + esc (preset) + "</div>");
        }

        if (items.isEmpty())
            continue;

        total += items.size();
        body << "<h4>" << esc (bankTitle (b, hasXgKits, fr)) << " &middot; " << items.size() << (fr ? " son" : " sound")
             << (items.size() > 1 ? "s" : "") << "</h4>\n<div class=\"cols\">\n" << items.joinIntoString ("\n") << "\n</div>\n";
    }

    if (fr)
        html << "<p>Banque chargée : <b>" << esc (name) << "</b>, " << total << " sons et kits. "
             << "Les numéros sont ceux de l'écran (programme + 1). Cette liste est faite au moment où vous cliquez sur MANUAL : "
             << "avec une autre banque, rouvrez le manuel.</p>\n" << body;
    else
        html << "<p>Loaded bank: <b>" << esc (name) << "</b>, " << total << " sounds and kits. "
             << "The numbers are those of the display (program + 1). This list is made when you click MANUAL: "
             << "with another bank, open the manual again.</p>\n" << body;

    // The GS bank of the TG300B and C/M modes
    if (engine.hasGsSoundFont())
    {
        juce::String gsBody;
        int gsTotal = 0;

        for (int b : engine.getSoundFontBanks (Mu50Engine::Bank::gs))
        {
            juce::StringArray items;

            for (int prg = 0; prg < 128; ++prg)
            {
                const auto preset = engine.getPresetName (b, prg, Mu50Engine::Bank::gs);

                if (preset.isNotEmpty())
                    items.add ("<div>" + juce::String (prg + 1).paddedLeft ('0', 3) + " " + esc (preset) + "</div>");
            }

            if (items.isEmpty())
                continue;

            gsTotal += items.size();
            const auto title = b == 0   ? (fr ? juce::String ("Sons de base : Bank MSB 0") : juce::String ("Capital tones: Bank MSB 0"))
                             : b == 128 ? (fr ? juce::String ("Kits de batterie GS (le programme choisit le kit)") : juce::String ("GS drum kits (the program chooses the kit)"))
                             : b >= 120 ? (fr ? "Banque " + juce::String (b) + " de la SoundFont (non utilisée)" : "SoundFont bank " + juce::String (b) + " (not used)")
                                        : (fr ? "Variations GS : Bank MSB " : "GS variations: Bank MSB ") + juce::String (b);
            gsBody << "<h4>" << esc (title) << " &middot; " << items.size() << (fr ? " son" : " sound")
                   << (items.size() > 1 ? "s" : "") << "</h4>\n<div class=\"cols\">\n" << items.joinIntoString ("\n") << "\n</div>\n";
        }

        html << (fr ? "<p>Banque GS des modes TG300B et C/M : <b>" : "<p>GS bank of the TG300B and C/M modes: <b>")
             << esc (engine.getGsSoundFontName()) << "</b>, " << gsTotal << (fr ? " sons et kits.</p>\n" : " sounds and kits.</p>\n") << gsBody;
    }

    return html;
}

juce::String Mu50Manual::build (const Mu50Engine& engine, bool fr)
{
    auto html = fr ? juce::String::fromUTF8 (BinaryData::MU50Manuel_html, BinaryData::MU50Manuel_htmlSize)
                   : juce::String::fromUTF8 (BinaryData::MU50Manual_html, BinaryData::MU50Manual_htmlSize);
    // The Venus Audio logo and icon, embedded so that the page stays one file
    auto dataUri = [] (const char* data, int size)
    {
        return "data:image/png;base64," + juce::Base64::toBase64 (data, (size_t) size);
    };
    const auto logo = "<img class=\"logo\" alt=\"Venus Audio\" src=\"" + dataUri (BinaryData::VenusAudiologo_png, BinaryData::VenusAudiologo_pngSize) + "\">";
    const auto icon = "<link rel=\"icon\" href=\"" + dataUri (BinaryData::VenusAudioicon_png, BinaryData::VenusAudioicon_pngSize) + "\">";

    return html.replace ("<!--LOGO-->", logo)
               .replace ("<!--FAVICON-->", icon)
               .replace ("<!--VERSION-->", JucePlugin_VersionString)
               .replace ("<!--SOUNDFONT-->", soundFontSection (engine, fr));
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

    const auto english = folder.getChildFile ("MU50-Manual.html");
    const auto french  = folder.getChildFile ("MU50-Manuel.html");   // linked from the English one

    if (! folder.createDirectory()
        || ! english.replaceWithText (build (engine, false), false, false, "\n")
        || ! french.replaceWithText (build (engine, true), false, false, "\n"))
        return false;

    return english.startAsProcess();
}
