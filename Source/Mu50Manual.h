#pragma once

#include "Mu50Engine.h"

// The user manual, in English (docs/MU50-Manual.html) and in French
// (docs/MU50-Manuel.html), both built into the plugin as binary data.
// MANUAL writes the two, with the version and the list of the voices of the
// SoundFont now loaded, to files side by side (each links to the other) and
// opens the English one in the web browser.
namespace Mu50Manual
{
    // The "Your loaded bank" section, as HTML, in English or in French.
    juce::String soundFontSection (const Mu50Engine& engine, bool french = false);

    // The whole manual, ready to read.
    juce::String build (const Mu50Engine& engine, bool french = false);

    // Writes both (Application Support/Venus Audio/MU50) and opens the
    // English one. Returns false if a file could not be written.
    bool open (const Mu50Engine& engine);
}
