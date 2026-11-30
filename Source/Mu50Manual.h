#pragma once

#include "Mu50Engine.h"

// The user manual (docs/MU50-Manuel.html, built into the plugin as binary
// data). MANUEL writes it, with the version and the list of the voices of
// the SoundFont now loaded, to a file and opens it in the web browser.
namespace Mu50Manual
{
    // The "Votre banque chargee" section, as HTML.
    juce::String soundFontSection (const Mu50Engine& engine);

    // The whole manual, ready to read.
    juce::String build (const Mu50Engine& engine);

    // Writes it (Application Support/Venus Audio/MU50) and opens it.
    // Returns false if the file could not be written.
    bool open (const Mu50Engine& engine);
}
