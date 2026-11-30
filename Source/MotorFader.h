#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// A "motorised" fader: moves a slider a step towards a value read from the
// engine (about half the way at each call, at least one unit), without
// sending anything. A fader being held by the mouse is left alone.
inline void moveFaderTowards (juce::Slider& slider, int target)
{
    if (target < 0 || slider.isMouseButtonDown())
        return;

    const int current = (int) slider.getValue();
    if (current == target)
        return;

    int step = (target - current) / 2;
    if (step == 0)
        step = target > current ? 1 : -1;

    slider.setValue (current + step, juce::dontSendNotification);
}
