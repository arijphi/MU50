#include "ControlMixer.h"
#include "FrontPanel.h"
#include "MotorFader.h"
#include "Mu50Panel.h"
#include "Skin.h"

namespace
{
    const juce::Colour lcdGreen { Skin::lime };
}

//==============================================================================
// A slider that goes back to its default with Alt (Option) + click, like in
// Logic, and can have a notch in the middle (pan).
class ControlMixer::AssignSlider : public juce::Slider
{
public:
    AssignSlider (int defaultValue, bool notch) : def (defaultValue), centreNotch (notch) {}

    // 14 bits: the same control over 0..16383 (scale 128), else 0..127
    void setScale (int newScale, int defaultValue) { scale = newScale; def = defaultValue; }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isAltDown())
        {
            setValue (def, juce::sendNotificationSync);
            return;
        }

        juce::Slider::mouseDown (e);
    }

    double snapValue (double attempted, DragMode) override
    {
        // a notch at the centre: values close to 64 stick to it
        if (centreNotch && std::abs (attempted - 64.0 * scale) <= 3.0 * scale)
            return 64.0 * scale;

        return attempted;
    }

    void paint (juce::Graphics& g) override
    {
        juce::Slider::paint (g);

        if (centreNotch && isHorizontal())
        {
            // a mark at the centre
            const float x = (float) getPositionOfValue (64.0 * scale);
            g.setColour (juce::Colours::white.withAlpha (0.5f));
            g.drawLine (x, 1.0f, x, 5.0f, 1.0f);
            g.drawLine (x, (float) getHeight() - 5.0f, x, (float) getHeight() - 1.0f, 1.0f);
        }
    }

private:
    int def;
    int scale = 1;
    bool centreNotch;
};

//==============================================================================
// A wheel like on a keyboard: a ridged cylinder seen from the front, dragged
// up and down. The pitch wheel goes back to the centre when released.
class ControlMixer::Wheel : public juce::Component, public juce::SettableTooltipClient
{
public:
    Wheel (bool pitchBend, std::function<void (int)> changed)
        : pitch (pitchBend), onChange (std::move (changed))
    {
        value = pitch ? 8192 : 0;
        setTooltip (pitch ? "Pitch bend: springs back to the centre when released" : "Modulation (CC1)");
    }

    // 0..16383 for the pitch wheel, 0..127 for the modulation wheel
    void setValue (int v, bool notify)
    {
        v = juce::jlimit (0, maximum(), v);
        if (v == value) return;
        value = v;
        repaint();
        if (notify && onChange) onChange (value);
    }

    int getValue() const noexcept { return value; }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isAltDown() || e.getNumberOfClicks() > 1)
        {
            setValue (pitch ? 8192 : 0, true);
            return;
        }

        dragStart = value;
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        // the whole travel over the wheel's height
        const double perPixel = (double) maximum() / (double) juce::jmax (40, slot().getHeight() - 10);
        setValue (dragStart - juce::roundToInt (e.getDistanceFromDragStartY() * perPixel), true);
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (pitch)
            setValue (8192, true);   // the spring
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = slot().toFloat();

        // a framed opening in the case: thin taupe frame, black inside
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (r.expanded (6.0f).translated (0.0f, 1.5f), 8.0f);
        g.setColour (juce::Colour (0xff0a0908));
        g.fillRoundedRectangle (r.expanded (5.0f), 7.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffb4aa9e), 0, r.getY() - 4.0f, juce::Colour (0xff6e6258), 0, r.getBottom() + 4.0f, false));
        g.drawRoundedRectangle (r.expanded (3.6f), 6.0f, 1.6f);
        g.setColour (juce::Colour (0xff030303));
        g.fillRoundedRectangle (r.expanded (2.2f), 4.5f);

        // the cylinder's ridged slats, turning with the value (up when the
        // value goes up), lit in the middle, in the shade at the top and bottom
        const double travel = (double) value / (double) maximum();     // 0..1
        const double turn = (travel - 0.5) * juce::MathConstants<double>::pi * 0.9;
        const double radius = r.getHeight() * 0.5, centreY = r.getCentreY();
        constexpr int slats = 22;
        const double step = juce::MathConstants<double>::twoPi / slats;

        for (int i = 0; i < slats; ++i)
        {
            const double a = std::remainder ((double) i * step + turn, juce::MathConstants<double>::twoPi);   // -pi..pi, 0 = facing us
            const double a0 = a - step * 0.5, a1 = a + step * 0.5;
            if (std::cos (a) <= 0.0)
                continue;   // behind the cylinder

            const float yTop = (float) (centreY - radius * std::sin (juce::jmin (a1, juce::MathConstants<double>::halfPi)));
            const float yBot = (float) (centreY - radius * std::sin (juce::jmax (a0, -juce::MathConstants<double>::halfPi)));
            if (yBot - yTop < 1.5f)
                continue;

            const float light = (float) std::cos (a);
            const auto slat = juce::Rectangle<float> (r.getX() + 2.0f, yTop + 0.8f, r.getWidth() - 4.0f, yBot - yTop - 1.6f);
            const auto base = juce::Colour (0xff141312).interpolatedWith (juce::Colour (0xff8c857c), light * light * 0.75f);
            g.setGradientFill (juce::ColourGradient (base.brighter (0.25f), 0, slat.getY(), base.darker (0.4f), 0, slat.getBottom(), false));
            g.fillRoundedRectangle (slat, 1.5f);
            g.setColour (juce::Colours::white.withAlpha (0.12f * light));
            g.drawLine (slat.getX() + 1.0f, slat.getY() + 0.6f, slat.getRight() - 1.0f, slat.getY() + 0.6f, 0.8f);
        }

        // shade at the top and the bottom of the cylinder
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.65f), 0, r.getY(), juce::Colours::black.withAlpha (0.0f), 0, r.getY() + r.getHeight() * 0.25f, false));
        g.fillRect (r.withHeight (r.getHeight() * 0.25f));
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.0f), 0, r.getBottom() - r.getHeight() * 0.25f, juce::Colours::black.withAlpha (0.65f), 0, r.getBottom(), false));
        g.fillRect (r.withTop (r.getBottom() - r.getHeight() * 0.25f));

        // a lime mark on the wheel (the centre, for the pitch wheel)
        const double markA = turn;
        if (std::cos (markA) > 0.1)
        {
            const float y = (float) (centreY - radius * std::sin (markA));
            const float k = (float) std::cos (markA);
            const auto mark = juce::Rectangle<float> (r.getX() + 3.0f, y - 2.0f, r.getWidth() - 6.0f, 4.0f);
            Skin::paintLitTrack (g, mark, true, lcdGreen.withMultipliedAlpha (0.4f + 0.6f * k));
        }

        // value under the wheel
        g.setFont (Skin::font (13.5f, Skin::Weight::extraBold));
        const auto text = pitch ? juce::String (value - 8192) : juce::String (value);
        Skin::paintPrint (g, text, getLocalBounds().removeFromBottom (16).toFloat(), juce::Justification::centred);
    }

private:
    int maximum() const noexcept { return pitch ? 16383 : 127; }
    juce::Rectangle<int> slot() const { return getLocalBounds().withTrimmedBottom (22).reduced (6, 6); }

    bool pitch;
    std::function<void (int)> onChange;
    int value = 0, dragStart = 0;
};

void ControlMixer::addAssignable (const juce::String& title, int cc, int defaultValue, int style)
{
    auto a = std::make_unique<Assignable>();
    a->title = title;
    a->cc = cc;
    a->defaultValue = defaultValue;
    auto* raw = a.get();

    if (style == 3)
    {
        a->toggle = std::make_unique<juce::TextButton> ("ON");
        a->toggle->setClickingTogglesState (true);
        a->toggle->setColour (juce::TextButton::textColourOffId, Skin::keyText.withAlpha (0.8f));
        a->toggle->setTooltip ("Switch: sends 127 (on) or 0 (off)");
        a->toggle->onClick = [this, raw] { sendCc (raw->cc, raw->toggle->getToggleState() ? 127 : 0); };
        a->toggle->setLookAndFeel (look.get());
        addAndMakeVisible (*a->toggle);
    }
    else
    {
        auto slider = std::make_unique<AssignSlider> (defaultValue, style == 0);
        slider->setSliderStyle (style == 0 || style == 4 ? juce::Slider::LinearHorizontal
                              : style == 1 ? juce::Slider::LinearVertical
                                           : juce::Slider::RotaryHorizontalVerticalDrag);
        slider->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 40, 20);
        slider->setRange (0, 127, 1);
        slider->setValue (defaultValue, juce::dontSendNotification);
        slider->setDoubleClickReturnValue (true, defaultValue);
        slider->setTooltip ("Alt-click or double-click: default value (" + juce::String (defaultValue) + ")");
        slider->setLookAndFeel (look.get());
        slider->onValueChange = [this, raw]
        {
            const int v = (int) raw->slider->getValue();

            if (raw->fine)
            {
                sendCc (raw->cc, v >> 7);          // MSB first: it resets the receiver's LSB
                sendCc (raw->cc + 32, v & 0x7F);   // then the LSB, on the paired CC (MIDI spec: 0-31 + 32)
            }
            else
            {
                sendCc (raw->cc, v);
            }
        };
        addAndMakeVisible (*slider);
        a->slider = std::move (slider);

        if (style == 0 || style == 4)
        {
            // Horizontals: a 14-bit option, MSB on CC n and LSB on CC n + 32
            a->fineButton = std::make_unique<juce::TextButton> ("14 BITS");
            a->fineButton->setClickingTogglesState (true);
            a->fineButton->setTooltip ("14 bits: MSB on this CC, LSB on CC + 32 (0-16383). Only for CC 0-31, as in the MIDI spec.");
            a->fineButton->setLookAndFeel (look.get());
            a->fineButton->onClick = [this, raw] { setFine (*raw, raw->fineButton->getToggleState()); };
            addAndMakeVisible (*a->fineButton);
            a->slider->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 58, 20);   // room for 16383 from the start
        }
    }

    a->ccButton.setTooltip ("Controller number (CC) sent by " + title);
    a->ccButton.setLookAndFeel (look.get());
    a->ccButton.onClick = [this, raw]
    {
        showCcMenu (raw->ccButton, raw->cc, [this, raw] (int newCc)
        {
            raw->cc = newCc;
            if (raw->fine && newCc >= 32)
                setFine (*raw, false);   // no LSB pair above CC 31
            updateLabels();
        });
    };
    addAndMakeVisible (a->ccButton);

    assignables.push_back (std::move (a));
}

//==============================================================================
ControlMixer::ControlMixer (std::function<void (const juce::uint8*, int)> s)
    : send (std::move (s))
{
    setOpaque (false);
    look = FrontPanel::makeLook();

    // Sliders in the panel's colours: a dark slot, a green bar like the LCD.
    look->setColour (juce::Slider::backgroundColourId, juce::Colour (0xff101012));
    look->setColour (juce::Slider::trackColourId, lcdGreen.withAlpha (0.85f));
    look->setColour (juce::Slider::thumbColourId, juce::Colour (0xffd8d8dc));
    look->setColour (juce::Slider::textBoxTextColourId, Skin::keyText);
    look->setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff0a0a0a));
    look->setColour (juce::Slider::textBoxOutlineColourId, FrontPanel::bronze().withAlpha (0.8f));

    channelButton.setTooltip ("MIDI channel of the controls");
    channelButton.onClick = [this] { showChannelMenu(); };
    channelButton.setLookAndFeel (look.get());
    addAndMakeVisible (channelButton);

    // style: 0 horizontal with a centre notch, 4 horizontal, 1 vertical, 2 knob, 3 switch
    // (resized() lays them out in this order)
    addAssignable ("HORIZONTAL 1", 10, 64, 0);   // pan, with a notch in the middle
    addAssignable ("HORIZONTAL 2",  1, 0, 4);    // modulation
    addAssignable ("VERTICAL 1",    7, 100, 1);  // volume
    addAssignable ("VERTICAL 2",   11, 127, 1);  // expression
    addAssignable ("ROTARY 1",  91, 40, 2);   // reverb send
    addAssignable ("ROTARY 2",  93, 0, 2);    // chorus send
    addAssignable ("SWITCH 1",   64, 0, 3);    // sustain
    addAssignable ("SWITCH 2",   65, 0, 3);    // portamento

    pitchWheel = std::make_unique<Wheel> (true, [this] (int v)
    {
        const juce::uint8 data[] = { (juce::uint8) (0xE0 | channel), (juce::uint8) (v & 0x7F), (juce::uint8) ((v >> 7) & 0x7F) };
        if (send) send (data, 3);
    });
    modWheel = std::make_unique<Wheel> (false, [this] (int v) { sendCc (1, v); });
    addAndMakeVisible (*pitchWheel);
    addAndMakeVisible (*modWheel);

    quickSlider = std::make_unique<AssignSlider> (64, false);
    quickSlider->setSliderStyle (juce::Slider::LinearHorizontal);
    quickSlider->setTextBoxStyle (juce::Slider::TextBoxRight, false, 38, 20);
    quickSlider->setRange (0, 127, 1);
    quickSlider->setValue (64, juce::dontSendNotification);
    quickSlider->setDoubleClickReturnValue (true, 64);
    quickSlider->setTooltip ("The value of xx in the SysEx (0-127). Alt-click or double-click: 64");
    quickSlider->setLookAndFeel (look.get());
    quickSlider->onValueChange = [this] { sendQuickSysEx(); };
    quickSlider->textFromValueFunction = [this] (double v)
    {
        const int i = (int) v;
        return ! quickTypes.empty() && i >= 0 && i < quickTypeNames.size() ? quickTypeNames[i] : juce::String (i);
    };
    addAndMakeVisible (*quickSlider);

    quick14Button.setButtonText ("14 BITS");
    quick14Button.setClickingTogglesState (true);
    quick14Button.setTooltip ("14 bits: two xx in the template, the first gets the MSB, the second the LSB (0-16383)");
    quick14Button.setLookAndFeel (look.get());
    quick14Button.onClick = [this]
    {
        updateQuickMode();
        if (onQuickStateChanged)
            onQuickStateChanged (getQuickState());
    };
    addAndMakeVisible (quick14Button);
    updateQuickMode();

    updateLabels();
}

ControlMixer::~ControlMixer()
{
    channelButton.setLookAndFeel (nullptr);
    quickSlider->setLookAndFeel (nullptr);
    quick14Button.setLookAndFeel (nullptr);

    if (quickEntry != nullptr)
        quickEntry->dismiss();

    for (auto& a : assignables)
    {
        a->ccButton.setLookAndFeel (nullptr);
        if (a->slider != nullptr) a->slider->setLookAndFeel (nullptr);
        if (a->toggle != nullptr) a->toggle->setLookAndFeel (nullptr);
        if (a->fineButton != nullptr) a->fineButton->setLookAndFeel (nullptr);
    }
}

std::vector<int> ControlMixer::parseQuickTemplate() const
{
    std::vector<int> bytes;

    for (const auto& token : juce::StringArray::fromTokens (quickTemplate.replaceCharacter (',', ' '), " ", ""))
    {
        const auto t = token.trim().toLowerCase().replace ("0x", "").replace ("h", "");
        if (t.isEmpty())
            continue;

        if (t == "xx")
        {
            bytes.push_back (-1);
            continue;
        }

        if (t.length() > 2 || ! t.containsOnly ("0123456789abcdef"))
            return {};

        bytes.push_back (t.getHexValue32());
    }

    // F0 ... F7, data bytes under 80, and at least one xx (exactly two in 14 bits)
    const auto placeholders = std::count (bytes.begin(), bytes.end(), -1);

    if (bytes.size() < 3 || bytes.front() != 0xF0 || bytes.back() != 0xF7 || placeholders == 0
        || (quick14Button.getToggleState() && placeholders != 2))
        return {};

    for (size_t i = 1; i + 1 < bytes.size(); ++i)
        if (bytes[i] >= 0x80)
            return {};

    return bytes;
}

void ControlMixer::sendQuickSysEx()
{
    const auto bytes = parseQuickTemplate();
    if (bytes.empty())
        return;

    const int value = (int) quickSlider->getValue();
    std::vector<juce::uint8> data;

    // what goes in the first xx and in the second one
    int first = value, second = value;

    if (! quickTypes.empty())
    {
        const auto& t = quickTypes[(size_t) juce::jlimit (0, (int) quickTypes.size() - 1, value)];
        first = t.first;
        second = t.second;
    }
    else if (quick14Button.getToggleState())
    {
        first = (value >> 7) & 0x7F;
        second = value & 0x7F;
    }

    int placeholder = 0;

    for (auto b : bytes)
        data.push_back ((juce::uint8) (b >= 0 ? b : (placeholder++ == 0 ? first : second)));

    if (send)
        send (data.data(), (int) data.size());
}

void ControlMixer::setQuickState (const juce::String& state)
{
    const bool is14 = state.startsWith ("14|");
    quick14Button.setToggleState (is14, juce::dontSendNotification);
    quickTemplate = (is14 ? state.substring (3) : state).trim();
    updateQuickMode();
}

juce::String ControlMixer::getUiState() const
{
    // "channel;cc,cc,cc...;fine,fine..." (the controls in their order; the
    // third field, the 14-bit flags, since 1.5.1)
    juce::StringArray ccs, fine;
    for (const auto& a : assignables)
    {
        ccs.add (juce::String (a->cc));
        fine.add (a->fine ? "1" : "0");
    }
    return juce::String (channel) + ";" + ccs.joinIntoString (",") + ";" + fine.joinIntoString (",");
}

void ControlMixer::setUiState (const juce::String& text)
{
    const auto parts = juce::StringArray::fromTokens (text, ";", "");
    if (parts.size() != 2 && parts.size() != 3)
        return;

    channel = juce::jlimit (0, 15, parts[0].getIntValue());
    const auto ccs = juce::StringArray::fromTokens (parts[1], ",", "");

    for (size_t i = 0; i < assignables.size() && (int) i < ccs.size(); ++i)
        assignables[i]->cc = juce::jlimit (0, 127, ccs[(int) i].getIntValue());

    const auto fine = juce::StringArray::fromTokens (parts[2], ",", "");
    for (size_t i = 0; i < assignables.size(); ++i)
        if (assignables[i]->fineButton != nullptr)
            setFine (*assignables[i], (int) i < fine.size() && fine[(int) i] == "1" && assignables[i]->cc < 32, false);

    updateLabels();
}

juce::String ControlMixer::getQuickState() const
{
    return (quick14Button.getToggleState() ? "14|" : "") + quickTemplate;
}

void ControlMixer::updateQuickMode()
{
    // An effect type (F0 43 1n 4C 02 01 00/20/40 xx xx F7): the slider steps
    // through the types, and shows their names.
    quickTypes.clear();
    quickTypeNames.clear();

    const auto bytes = parseQuickTemplate();
    const bool twoPlaceholders = std::count (bytes.begin(), bytes.end(), -1) == 2;

    if (twoPlaceholders && bytes.size() == 10 && bytes[1] == 0x43 && (bytes[2] & 0xF0) == 0x10 && bytes[3] == 0x4C
        && bytes[4] == 0x02 && bytes[5] == 0x01 && bytes[7] == -1 && bytes[8] == -1)
        for (const auto& t : Mu50Panel::effectTypesAt (bytes[6]))
        {
            quickTypes.push_back ({ t.msb, t.lsb });
            quickTypeNames.add (t.name);
        }

    const int top = ! quickTypes.empty() ? (int) quickTypes.size() - 1 : quick14Button.getToggleState() ? 16383 : 127;
    const int def = ! quickTypes.empty() ? 0 : quick14Button.getToggleState() ? 8192 : 64;
    quickSlider->setRange (0, top, 1);
    quickSlider->setDoubleClickReturnValue (true, def);
    quickSlider->setTextBoxStyle (juce::Slider::TextBoxRight, false, ! quickTypes.empty() ? 70 : quick14Button.getToggleState() ? 48 : 36, 18);
    quickSlider->setTooltip (! quickTypes.empty() ? juce::String ("The effect type sent (MSB and LSB of the two xx)")
                             : quick14Button.getToggleState() ? juce::String ("The 14-bit value of the two xx (MSB, LSB), 0-16383")
                                                              : juce::String ("The value of xx in the SysEx (0-127)"));
    quickSlider->setEnabled (! bytes.empty());
    quickSlider->updateText();
    repaint();
}

void ControlMixer::mouseDown (const juce::MouseEvent& e)
{
    if (! quickLcd.contains (e.getPosition()))
        return;

    juce::Component::SafePointer<ControlMixer> safe (this);
    quickEntry = FrontPanel::launchTextEntry (*this, quickLcd, quickTemplate, "Quick SysEx",
                                              "SysEx in hex, xx = slider value. Return = OK, Esc = cancel", 480,
                                              [safe] (const juce::String& text)
    {
        if (safe == nullptr)
            return;

        safe->quickTemplate = text.trim();
        safe->updateQuickMode();
        if (safe->onQuickStateChanged)
            safe->onQuickStateChanged (safe->getQuickState());
    });
}

void ControlMixer::followEngine()
{
    if (! readValue)
        return;

    for (auto& a : assignables)
    {
        const int v = readValue (0, channel, a->cc, 0);

        if (a->slider != nullptr && a->fine)
        {
            // the engine knows the MSB only: move only when it differs
            const int current = (int) a->slider->getValue();
            if (v >= 0 && (current >> 7) != v)
                moveFaderTowards (*a->slider, v << 7);
        }
        else if (a->slider != nullptr)
            moveFaderTowards (*a->slider, v);
        else if (a->toggle != nullptr && v >= 0 && ! a->toggle->isMouseButtonDown())
            a->toggle->setToggleState (v >= 64, juce::dontSendNotification);
    }

    if (! modWheel->isMouseButtonDown())
        if (const int v = readValue (0, channel, 1, 0); v >= 0)
            modWheel->setValue (v, false);
}

void ControlMixer::setFine (Assignable& a, bool on, bool notify)
{
    on = on && a.cc < 32 && a.slider != nullptr;
    if (a.fineButton != nullptr)
        a.fineButton->setToggleState (on, juce::dontSendNotification);

    if (on == a.fine)
        return;

    a.fine = on;
    auto& slider = static_cast<AssignSlider&> (*a.slider);
    const int v = (int) slider.getValue();
    const int scale = on ? 128 : 1;
    slider.setScale (scale, a.defaultValue * scale);
    slider.setRange (0, on ? 16383 : 127, 1);
    slider.setDoubleClickReturnValue (true, a.defaultValue * scale);
    slider.setTooltip ("Alt-click or double-click: default value (" + juce::String (a.defaultValue * scale) + ")");
    slider.setValue (on ? v << 7 : v >> 7, juce::dontSendNotification);
    updateLabels();
    resized();

    if (notify && onUiStateChanged)
        onUiStateChanged();
}

void ControlMixer::sendCc (int cc, int value)
{
    const juce::uint8 data[] = { (juce::uint8) (0xB0 | channel), (juce::uint8) (cc & 0x7F), (juce::uint8) (value & 0x7F) };

    if (send)
        send (data, 3);
}

void ControlMixer::updateLabels()
{
    channelButton.setButtonText ("CH " + juce::String (channel + 1));

    for (auto& a : assignables)
        a->ccButton.setButtonText (a->fine ? "CC " + juce::String (a->cc) + "+" + juce::String (a->cc + 32)
                                           : "CC " + juce::String (a->cc));

    resized();   // the horizontals' CC buttons follow their text
    repaint();
}

void ControlMixer::showIncoming (const SysExMonitor::Entry& e)
{
    if (e.size >= 3 && (e.data[0] & 0xF0) == 0xE0 && (e.data[0] & 0x0F) == channel)
    {
        pitchWheel->setValue ((e.data[1] & 0x7F) | ((e.data[2] & 0x7F) << 7), false);
        return;
    }

    if (e.size >= 3 && (e.data[0] & 0xF0) == 0xB0 && (e.data[0] & 0x0F) == channel && e.data[1] == 1)
        modWheel->setValue (e.data[2] & 0x7F, false);

    if (e.size < 3 || (e.data[0] & 0xF0) != 0xB0 || (e.data[0] & 0x0F) != channel)
        return;

    const int cc = e.data[1] & 0x7F, value = e.data[2] & 0x7F;

    for (auto& a : assignables)
    {
        if (a->cc == cc)
        {
            if (a->slider != nullptr) a->slider->setValue (a->fine ? value << 7 : value, juce::dontSendNotification);
            if (a->toggle != nullptr) a->toggle->setToggleState (value >= 64, juce::dontSendNotification);
        }
        else if (a->fine && a->slider != nullptr && a->cc + 32 == cc)   // the LSB of a 14-bit pair
        {
            a->slider->setValue ((((int) a->slider->getValue()) & ~0x7F) | value, juce::dontSendNotification);
        }
    }
}

void ControlMixer::showChannelMenu()
{
    juce::PopupMenu menu;
    menu.setLookAndFeel (look.get());

    for (int ch = 0; ch < 16; ++ch)
        menu.addItem (ch + 1, "Channel " + juce::String (ch + 1), true, ch == channel);

    juce::Component::SafePointer<ControlMixer> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&channelButton), [safe] (int result)
    {
        if (safe == nullptr || result <= 0)
            return;

        safe->channel = result - 1;
        safe->updateLabels();
    });
}

void ControlMixer::showCcMenu (juce::TextButton& target, int current, std::function<void (int)> done)
{
    struct Cc { int number; const char* name; };
    static const Cc list[] = { { 1, "Modulation" }, { 2, "Breath" }, { 4, "Foot" }, { 5, "Porta Time" },
                               { 7, "Volume" }, { 10, "Pan" }, { 11, "Expression" }, { 16, "AC1 (MU50 default)" },
                               { 64, "Sustain" }, { 65, "Portamento" }, { 66, "Sostenuto" }, { 67, "Soft" },
                               { 71, "Resonance" }, { 72, "Release" }, { 73, "Attack" }, { 74, "Cutoff" },
                               { 91, "Reverb" }, { 93, "Chorus" }, { 94, "Variation" },
                               { 122, "Local On/Off (keyboard)" } };

    juce::PopupMenu menu;
    menu.setLookAndFeel (look.get());

    for (const auto& c : list)
        menu.addItem (c.number + 1, "CC " + juce::String (c.number) + "  " + c.name, true, c.number == current);

    juce::PopupMenu all;
    // 120-127 are the channel mode messages
    static const char* modes[] = { "All Sound Off", "Reset All Ctrl", "Local On/Off", "All Notes Off",
                                   "Omni Off", "Omni On", "Mono", "Poly" };
    for (int n = 0; n < 128; ++n)
        all.addItem (n + 1, "CC " + juce::String (n) + (n >= 120 ? juce::String ("  ") + modes[n - 120] : juce::String()),
                     true, n == current);

    menu.addSeparator();
    menu.addSubMenu ("All CCs (0-127)", all);

    juce::Component::SafePointer<ControlMixer> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target).withMinimumNumColumns (1),
                        [safe, done] (int result)
    {
        if (safe == nullptr || result <= 0)
            return;

        done (result - 1);
        safe->updateLabels();
    });
}

void ControlMixer::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().reduced (margin, 8).withTrimmedTop (-3);

    FrontPanel::paintSectionTitle (g, "CONTROLLERS", area);

    g.setFont (Skin::font (14.5f, Skin::Weight::extraBold));
    auto label = [&g] (const juce::String& t, juce::Rectangle<int> over)
    {
        Skin::paintPrint (g, t, over.withHeight (13).translated (0, -15).toFloat(), juce::Justification::centredLeft);
    };

    label ("CHANNEL", channelButton.getBounds().translated (4, 0));
    label ("PITCH", pitchWheel->getBounds().translated (2, 0).withWidth (60).withY (controlsTop));
    label ("MOD (CC1)", modWheel->getBounds().translated (-6, 0).withWidth (80).withY (controlsTop));

    for (auto& a : assignables)
        label (a->title, a->ccButton.getBounds().withWidth (90));

    g.setFont (Skin::font (13.6f, Skin::Weight::semiBold));
    const auto help = juce::Rectangle<int> (margin + 10, 100, 230, 14);
    Skin::paintPrint (g, "CC button: choose the controller.", help.toFloat(), juce::Justification::centredLeft, Skin::printDim);
    Skin::paintPrint (g, "Alt-click or double-click: default value.", help.translated (0, 14).toFloat(),
                      juce::Justification::centredLeft, Skin::printDim);

    // Quick SysEx: the template in a little LCD (click to edit), the slider below
    g.setFont (Skin::font (13.6f, Skin::Weight::extraBold));
    Skin::paintPrint (g, "QUICK SYSEX  (click: template, xx = slider)", quickLcd.withHeight (13).translated (0, -17).toFloat(),
                      juce::Justification::centredLeft);
    FrontPanel::paintLcdWindow (g, quickLcd.toFloat().reduced (5.0f, 4.0f));

    const bool valid = ! parseQuickTemplate().empty();
    g.setColour (valid ? FrontPanel::lcdInk() : juce::Colour (0xffb02a1a));
    g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.5f, juce::Font::bold)));
    g.drawFittedText (valid ? quickTemplate.toUpperCase().replace ("XX", "xx") : juce::String (quick14Button.getToggleState() ? "14 bits: two xx needed" : "invalid template: F0 ... xx ... F7"),
                      quickLcd.reduced (12, 2), juce::Justification::centredLeft, 1, 0.8f);
}

void ControlMixer::resized()
{
    // As on the design: the channel, the help and the Quick SysEx on the left,
    // then each control under its CC button.
    channelButton.setBounds (margin + 4, 65, 100, 28);
    quickLcd = { margin, 158, 226, 28 };
    quick14Button.setBounds (margin, 192, 68, 26);
    quickSlider->setBounds (margin + 72, 193, 154, 24);

    const int top = controlsTop;   // the CC buttons of the controls
    auto area = juce::Rectangle<int> (margin + 243, top, getWidth() - 2 * margin - 243, getHeight() - top - 18);

    // horizontals: the CC button keeps the same margin as its neighbours ("CC 7" in 66 px)
    auto fittedWidth = [this] (juce::TextButton& b)
    {
        const auto font = look->getTextButtonFont (b, 25);
        const auto w = juce::GlyphArrangement::getStringWidth (font, b.getButtonText());
        return juce::jmax (66, (int) std::ceil (w) + 30);
    };

    // one control: its CC button on top, the control below
    auto place = [&fittedWidth] (Assignable& a, juce::Rectangle<int> cell)
    {
        const bool knob = a.slider != nullptr && a.slider->getSliderStyle() != juce::Slider::LinearVertical
                                               && ! a.slider->isHorizontal();
        const bool wide = a.toggle != nullptr || (a.slider != nullptr && a.slider->isHorizontal());
        const auto cc = cell.removeFromTop (25);
        a.ccButton.setBounds (knob ? cc.withSizeKeepingCentre (68, 25) : cc.withWidth (a.fineButton != nullptr ? fittedWidth (a.ccButton) : wide ? 71 : 66));

        if (a.toggle != nullptr)
        {
            cell.removeFromTop (7);
            a.toggle->setBounds (cell.removeFromTop (31).withWidth (71));
        }
        else if (a.slider->isHorizontal())
        {
            if (a.fineButton != nullptr)
                a.fineButton->setBounds (cc.withTrimmedLeft (98).withWidth (82).reduced (0, 1));
            cell.removeFromTop (5);
            a.slider->setBounds (cell.removeFromTop (46));
        }
        else
        {
            cell.removeFromTop (1);
            a.slider->setBounds (cell);
        }
    };

    // two controls, one under the other
    auto stacked = [&area, &place] (Assignable& top_, Assignable& bottom, int width, int height, int gap)
    {
        auto column = area.removeFromLeft (width);
        place (top_, column.removeFromTop (height));
        column.removeFromTop (gap);   // room for the second label
        place (bottom, column.removeFromTop (height));
    };

    auto& a = assignables;
    stacked (*a[0], *a[1], 233, 76, 16);
    area.removeFromLeft (18);

    // two vertical faders side by side, then the two knobs
    for (int i = 2; i < 6; ++i)
    {
        const bool knob = a[(size_t) i]->slider->getSliderStyle() != juce::Slider::LinearVertical;
        place (*a[(size_t) i], area.removeFromLeft (knob ? 88 : 66));
        area.removeFromLeft (i == 3 ? 22 : i == 5 ? 19 : i == 4 ? 8 : 14);
    }

    // the two switches, one under the other
    stacked (*a[6], *a[7], 71, 63, 22);

    // the two wheels, side by side (a little beyond the margin, as on the design)
    const int wheelX = area.getX() + 27, wheelW = 47;
    pitchWheel->setBounds (wheelX, top + 2, wheelW, area.getHeight() - 2);
    modWheel->setBounds (wheelX + wheelW + 14, top + 2, wheelW, area.getHeight() - 2);
}
