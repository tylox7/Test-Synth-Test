#include "Editor.h"
#include <cmath>

namespace motor
{
namespace
{
using namespace juce;
constexpr int panelWidth = 1120, panelHeight = 742;
constexpr float tau = MathConstants<float>::twoPi;
const Colour violet (0xffbca1ff), lime (0xffc7e783);
const Colour amber (0xffffa456), aqua (0xff61dbd0), white (0xfff0f1ef),
             secondary (0xffa4b1bc), dark (0xff101318), rim (0xff394047);

void label (Graphics& g, String text, Rectangle<int> area, float size, Colour colour,
            Justification alignment = Justification::centred, bool bold = false)
{
    g.setColour (colour);
    g.setFont (FontOptions (size, bold ? Font::bold : Font::plain));
    g.drawText (text, area, alignment, false);
}

Point<float> polar (Point<float> c, float radius, float angle)
{
    return c + Point<float> (radius * std::sin (angle), -radius * std::cos (angle));
}

void arc (Graphics& g, Point<float> c, float r, float start, float end, float width, Colour colour)
{
    Path path;
    path.addCentredArc (c.x, c.y, r, r, 0, start, end, true);
    g.setColour (colour);
    g.strokePath (path, PathStrokeType (width, PathStrokeType::curved, PathStrokeType::rounded));
}

void disc (Graphics& g, Point<float> c, float r, Colour top, Colour bottom)
{
    g.setGradientFill (ColourGradient (top, c.x, c.y - r, bottom, c.x, c.y + r, false));
    g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
}

class Dial final : public Slider
{
public:
    Dial (Processor& processor, const String& id, Spec description, String title, Colour colour,
          bool horizontal)
        : spec (description), caption (title), accent (colour), wide (horizontal)
    {
        setName (processor.state.getParameter (id)->getName (60));
        setTooltip (getName() + "  /  Double-click to reset");
        setSliderStyle (RotaryHorizontalVerticalDrag);
        setTextBoxStyle (NoTextBox, false, 0, 0);
        setMouseDragSensitivity (200);
        attachment = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (
            processor.state, id, *this);
    }

    void paint (Graphics& g) override
    {
        if (getHeight() < 40)
        {
            const auto width = float (getWidth());
            const float fraction = float (valueToProportionOfLength (getValue()));
            label (g, caption, { 0, 0, getWidth(), 20 }, 12, secondary, Justification::centredLeft, true);
            label (g, displayValue (spec, float (getValue())), { 0, 0, getWidth(), 20 },
                   13, white, Justification::centredRight);
            g.setColour (rim);
            g.fillRoundedRectangle (0, 24, width, 3, 1.5f);
            g.setColour (accent);
            const float x = 4 + fraction * (width - 8);
            g.fillRoundedRectangle (0, 24, x, 3, 1.5f);
            g.fillEllipse (x - 4, 21.5f, 8, 8);
            return;
        }
        const float r = wide ? 26.f : getWidth() < 90 ? 21.f : 28.f;
        const Point<float> c (wide ? 31.f : getWidth() * .5f, getHeight() * .5f);
        const float start = -.39f * tau, end = .39f * tau;
        const float theta = jmap (float (valueToProportionOfLength (getValue())), start, end);
        const auto colour = isMouseOverOrDragging() ? accent.brighter (.25f) : accent;
        const auto half = getHeight() / 2;
        const int x = wide ? 73 : 0;
        label (g, caption, { x, wide ? half - 20 : 0, getWidth() - x, 18 }, 13, secondary,
               wide ? Justification::centredLeft : Justification::centred, true);
        label (g, displayValue (spec, float (getValue())),
               { x, wide ? half + 1 : getHeight() - 18, getWidth() - x, 18 },
               wide ? 17.f : 13.5f, white, wide ? Justification::centredLeft : Justification::centred);
        arc (g, c, r, start, end, 3, Colour (0xff444b52));
        const float origin = spec.low == -spec.high ? 0 : start;
        arc (g, c, r, origin, theta, 3, colour);
        disc (g, c.translated (0, 2), r - 3, dark, Colour (0xff07090a));
        disc (g, c, r - 4, Colour (0xff616872), Colour (0xff1a1d21));
        disc (g, c, r - 5, Colour (0xff383f47), Colour (0xff21262b));
        g.setColour (colour);
        g.drawLine ({ polar (c, r * .36f, theta), polar (c, r - 5, theta) }, 2.5f);
    }

    void mouseEnter (const MouseEvent& e) override { Slider::mouseEnter (e); repaint(); }
    void mouseExit (const MouseEvent& e) override { Slider::mouseExit (e); repaint(); }

private:
    Spec spec;
    String caption;
    Colour accent;
    bool wide;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> attachment;
};

class Menu final : public ComboBox
{
public:
    Menu (Processor& p, const String& id, Colour accent)
    {
        auto* parameter = p.state.getParameter (id);
        setName (parameter->getName (60));
        addItemList (parameter->getAllValueStrings(), 1);
        setColour (backgroundColourId, dark);
        setColour (outlineColourId, rim);
        setColour (textColourId, white);
        setColour (arrowColourId, accent);
        attachment = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (p.state, id, *this);
    }
private:
    std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
};

class Choice final : public Component
{
    struct Key final : public Button
    {
        Key (String name, Colour colour, int icon) : Button (name), accent (colour), shape (icon) {}
        void paintButton (Graphics& g, bool over, bool down) override
        {
            const bool on = getToggleState();
            g.setColour (on ? accent : over || down ? rim : Colour (0xff292f35));
            g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1), 4);
            auto ink = on ? dark : white;
            const int offset = shape >= 0 ? 30 : 0;
            label (g, getName(), { offset, 0, getWidth() - offset, getHeight() }, 14, ink,
                   Justification::centred, true);
            if (shape < 0) return;
            Path path;
            const float y = getHeight() / 2.f;
            for (int n = 0; n <= 48; ++n)
            {
                float t = n / 48.f;
                float a = std::sin (tau * t);
                if (shape == 1) a = 2 * t - 1;
                if (shape == 2) a = t < .5f ? 1.f : -1.f;
                if (shape == 4) a = 1 - 4 * std::abs (t - .5f);
                if (shape == 3) a = .76f * (a + .38f * std::sin (3 * tau * t) + .28f * std::sin (2 * tau * t));
                if (n == 0) path.startNewSubPath (16, y - a * 6);
                else path.lineTo (16 + t * 23, y - a * 6);
            }
            g.setColour (ink);
            g.strokePath (path, PathStrokeType (1.6f));
        }
        Colour accent;
        int shape;
    };
public:
    explicit Choice (Processor& processor)
        : attachment (*processor.state.getParameter ("voiceMode"), [this] (float v) { select (int (v)); })
    {
        for (int j = 0; j < 2; ++j)
        {
            auto* key = buttons.add (new Key (j == 0 ? "POLY" : "UNISON", white, -1));
            key->setComponentID (j == 0 ? "poly" : "unison");
            key->onClick = [this, j] { attachment.setValueAsCompleteGesture (float (j)); };
            addAndMakeVisible (key);
        }
        attachment.sendInitialUpdate();
    }

    Choice (Processor& processor, int layer, Param type, Colour colour)
        : attachment (*processor.state.getParameter (paramID (layer, type)), [this] (float v) { select (int (v)); })
    {
        const StringArray labels = type == wave ? StringArray { "SINE", "SAW", "SQUARE", layer == digital ? "TRI" : "M" }
                                                : StringArray { "LP 24", "BP 12", "HP 12", "AP 12" };
        for (int j = 0; j < 4; ++j)
        {
            const int icon = layer == digital && j == 3 ? 4 : j;
            auto* key = buttons.add (new Key (labels[j], colour, type == wave ? icon : -1));
            key->onClick = [this, j] { attachment.setValueAsCompleteGesture (float (j)); };
            if (layer != digital && type == wave && j == 3) key->setTooltip ("M  /  Inductive motor");
            addAndMakeVisible (key);
        }
        attachment.sendInitialUpdate();
    }
    void resized() override
    {
        const int width = getWidth() / buttons.size();
        for (int j = 0; j < buttons.size(); ++j)
            buttons[j]->setBounds (j * width, 0, width, getHeight());
    }
private:
    void select (int index)
    {
        for (int j = 0; j < buttons.size(); ++j)
            buttons[j]->setToggleState (j == index, dontSendNotification);
    }
    OwnedArray<Key> buttons;
    ParameterAttachment attachment;
};

void rotor (Graphics& g, Point<float> c, float angle, Colour colour, float hz, int index)
{
    const bool running = hz > .1f;
    const auto ink = running ? colour : colour.withMultipliedSaturation (.45f).darker (.5f);
    disc (g, c, 46, Colour (0xff080a0d), rim);
    disc (g, c, 44, dark, Colour (0xff080b0e));
    for (int j = 0; j < 40; ++j)
    {
        const float a = j * tau / 40;
        g.setColour (j % 5 == 0 ? secondary : rim);
        g.drawLine ({ polar (c, 42, a), polar (c, j % 5 == 0 ? 38.f : 40.f, a) }, 1);
    }
    disc (g, c, 35, Colour (0xff535b65), Colour (0xff262b31));
    disc (g, c, 33, Colour (0xff20252a), Colour (0xff0f1215));
    for (int j = 0; j < 12; ++j)
    {
        const float a = angle + j * tau / 12;
        Path blade;
        blade.startNewSubPath (polar (c, 16, a));
        blade.lineTo (polar (c, 31, a + .15f));
        blade.lineTo (polar (c, 31, a + .49f));
        blade.lineTo (polar (c, 16, a + .33f));
        blade.closeSubPath();
        g.setColour (j == 0 ? ink : j % 2 ? Colour (0xff636d75) : Colour (0xff404950));
        g.fillPath (blade);
    }
    arc (g, c, 35, angle + .05f, angle + 1.51f, 2, ink);
    disc (g, c, 14, rim, dark);
    label (g, "0" + String (index + 1), { int (c.x) - 14, int (c.y) - 10, 28, 20 },
           13, running ? white : secondary, Justification::centred, true);
    label (g, running ? String (hz, 1) + " Hz" : "0.0 Hz",
           { int (c.x) - 60, int (c.y) + 49, 120, 19 }, 14, running ? colour : secondary);
}

class RotorDisplay final : public Component, public SettableTooltipClient
{
public:
    void bind (int motor)
    {
        index = motor;
        setComponentID ("rotor" + String (motor + 1));
        setName ("Motor " + String (motor + 1));
        const auto t = MotorTolerances::forIndex (motor);
        setTooltip (getName() + "   /   Accel " + String (100 * t.accelMultiplier, 1)
                    + "%   Brake " + String (100 * t.brakeMultiplier, 1)
                    + "%\nPitch " + String (t.staticPitchOffsetCents, 2)
                    + " ct   Gain " + String (t.gainTrimDb, 2) + " dB");
    }
    void update (RotorState snapshot)
    {
        state = snapshot;
        repaint();
    }
    void paint (Graphics& g) override
    {
        rotor (g, { 60, 48 }, tau * state.turns, index < 4 ? amber : aqua, state.hz(), index);
    }
private:
    int index = 0;
    RotorState state;
};
}

class Editor::Panel final : public juce::Component, public juce::Timer
{
public:
    explicit Panel (Processor& p) : processor (p)
    {
        setSize (panelWidth, panelHeight);
        setOpaque (true);
        for (auto* page : { &motorPage, &digitalPage })
        {
            addChildComponent (page);
            page->setBounds (getLocalBounds());
            page->setInterceptsMouseClicks (false, true);
        }
        for (auto* button : { &motors, &modulation })
        {
            addAndMakeVisible (button);
            button->setColour (TextButton::buttonColourId, rim);
            button->setColour (TextButton::buttonOnColourId, button == &motors ? amber : violet);
            button->setColour (TextButton::textColourOnId, dark);
            button->setColour (TextButton::textColourOffId, white);
        }
        motors.setBounds (299, 36, 77, 33);
        modulation.setBounds (380, 36, 97, 33);
        motors.onClick = [this] { showDigital (false); };
        modulation.onClick = [this] { showDigital (true); };
        modulation.setComponentID ("digitalPage");
        motors.setComponentID ("motorsPage");
        showDigital (false);

        auto* allocation = controls.add (new Choice (p));
        allocation->setBounds (493, 35, 144, 35);
        allocation->setComponentID ("voiceMode");
        addAndMakeVisible (allocation);
        motorPage.setComponentID ("motorBank");
        for (int i = 0; i < 8; ++i)
        {
            rotors[i].bind (i);
            rotors[i].setBounds (37 + 548 * (i / 4) + (i % 4) * 126, 137, 120, 118);
            motorPage.addAndMakeVisible (rotors[i]);
        }

        routing = new Menu (p, "routing", aqua);
        controls.add (routing);
        addAndMakeVisible (routing);
        routing->setBounds (653, 36, 110, 33);
        routing->onChange = [this] { repaint(); };
        for (int layer = 0; layer < 3; ++layer)
        {
            const int x = layer == 1 ? 582 : 34;
            auto& page = layer == digital ? digitalPage : motorPage;
            const auto colour = layer == digital ? violet : layer == 0 ? amber : aqua;
            if (layer != digital)
                for (auto param : { detune, driftAmount })
                {
                    auto* bar = new Dial (p, paramID (layer, param), specs[param],
                                          param == detune ? "DETUNE" : "DRIFT", colour, false);
                    controls.add (bar);
                    bar->setSliderStyle (Slider::LinearHorizontal);
                    bar->setTooltip (param == detune ? "Unison spread in cents above and below pitch"
                                                     : "Scales drift, disc wobble and bearing flutter. Fixed trims remain at 0%.");
                    bar->setBounds (x + (param == detune ? 137 : 290), 100, 128, 33);
                    page.addAndMakeVisible (bar);
                }
            for (auto type : { wave, mode })
            {
                auto* selector = controls.add (new Choice (p, layer, type, colour));
                page.addAndMakeVisible (selector);
                if (type == wave) selector->setBounds (x, 266, 504, 37);
                else selector->setBounds (x + 132, 431, 372, 34);
            }
            for (int j = 0; j < 4; ++j)
            {
                auto dial = [&] (int param, int left, int top, int w, int h, String name)
                {
                    auto* knob = controls.add (new Dial (p, paramID (layer, param), specs[param],
                                                        name.toUpperCase(), colour, false));
                    knob->setBounds (left, top, w, h);
                    page.addAndMakeVisible (knob);
                };
                const int index = layer == digital && j < 2 ? noise + j : accel + j;
                dial (index, x + 126 * j, 314, 126, 98, specs[index].name);
                dial (drive + j, x + 126 * j, 472, 126, 98, j == 3 ? "Env depth" : specs[drive + j].name);
                for (int env = 0; env < 2; ++env)
                    dial (filterA + env * 4 + j, x + env * 264 + j * 60, 623, 60, 88,
                          String::charToString ("ADSR"[j]));
            }
        }
        for (int i = 0; i < 3; ++i)
        {
            const int y = 139 + 192 * i;
            auto addControl = [&] (Component* c, int x, int top, int width, int height)
            {
                controls.add (c);
                digitalPage.addAndMakeVisible (c);
                c->setBounds (x, y + top, width, height);
            };
            addControl (new Menu (p, lfoID (i, shape), lime), 587, 53, 188, 33);
            addControl (new Menu (p, lfoID (i, destination), lime), 587, 119, 188, 33);
            addControl (new Dial (p, lfoID (i, speedHz), rateSpec, "RATE", lime, false), 817, 62, 118, 98);
            addControl (new Dial (p, lfoID (i, amount), amountSpec, "DEPTH", lime, false), 953, 62, 118, 98);
        }
        for (int j = 0; j < 2; ++j)
        {
            const auto& spec = j == 0 ? crossSpec : masterSpec;
            auto* knob = controls.add (new Dial (p, spec.id, spec, j == 0 ? "CROSS-MOD" : "MASTER",
                                                j == 0 ? aqua : white, true));
            knob->setBounds (785 + j * 171, 9, 160, 72);
            addAndMakeVisible (knob);
        }
        timerCallback();
        startTimerHz (60);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (dark);
        // Slotted disc mark
        const Point<float> centre { 44, 45 };
        for (int j = 0; j < 8; ++j)
            arc (g, centre, 21, j * tau / 8, (j + .77f) * tau / 8, 7, j < 4 ? aqua : amber);
        disc (g, centre, 10, white, secondary);
        disc (g, centre, 4, dark, dark);
        label (g, "MotorSynthClone", { 80, 13, 214, 39 }, 27, white, Justification::centredLeft, true);
        label (g, "8 MOTORS    /    4 DIGITAL VOICES", { 81, 50, 214, 20 }, 12, secondary,
               Justification::centredLeft, true);
        g.setColour (rim);
        g.drawVerticalLine (774, 21, 70);
        g.drawVerticalLine (947, 21, 70);
        label (g, "ENGINE", { 300, 13, 160, 20 }, 12, secondary, Justification::centredLeft, true);
        label (g, "VOICE MODE", { 494, 13, 140, 20 }, 12, secondary, Justification::centredLeft, true);
        label (g, "MOTOR OUT", { 654, 13, 110, 20 }, 12, secondary, Justification::centredLeft, true);
        const bool dco = digitalPage.isVisible();
        if (dco) paintLfos (g);
        for (int layer = 0; layer < (dco ? 1 : 2); ++layer)
        {
            const int x = 18 + 548 * layer;
            const auto colour = dco ? violet : layer == 0 ? amber : aqua;
            const Rectangle<int> bounds { x, 92, 536, 632 };
            if (! g.clipRegionIntersects (bounds)) continue;
            g.setColour (Colour (0xff1c2126));
            g.fillRoundedRectangle (bounds.toFloat(), 10);
            g.setColour (rim);
            g.drawRoundedRectangle (bounds.toFloat(), 10, 1);
            g.setColour (colour);
            g.fillRoundedRectangle (float (x + 18), 109, 5, 16, 1);
            label (g, dco ? "DIGITAL ENGINE" : layer == 0 ? "VOICE 1" : "VOICE 2", { x + 33, 102, 225, 30 },
                   18, colour, Justification::centredLeft, true);
            const bool split = routing->getSelectedItemIndex() == 1;
            const String output = dco ? "DCO   /   CENTER" : ! split ? "MIXED" : layer == 0 ? "LEFT" : "RIGHT";
            label (g, output, { x + 338, 104, 178, 24 }, 13, secondary, Justification::centredRight, true);
            if (dco) paintDigital (g);
            g.setColour (rim);
            for (int y : { 420, 579 }) g.drawHorizontalLine (y, float (x + 16), float (x + 520));
            g.drawVerticalLine (x + 268, 593, 705);
            label (g, "FILTER", { x + 19, 431, 126, 34 }, 16, colour, Justification::centredLeft, true);
            for (int j = 0; j < 2; ++j)
                label (g, j == 0 ? "FILTER ENVELOPE" : "AMP ENVELOPE",
                       { x + 16 + j * 264, 588, 240, 25 }, 14, colour, Justification::centred, true);
        }
    }

private:
    void showDigital (bool enabled)
    {
        digitalPage.setVisible (enabled);
        motorPage.setVisible (! enabled);
        motors.setToggleState (! enabled, dontSendNotification);
        modulation.setToggleState (enabled, dontSendNotification);
        repaint();
    }

    void paintDigital (Graphics& g)
    {
        // Four per-note amp envelope meters, taken before the layer fader.
        for (int i = 0; i < 4; ++i)
        {
            const int x = 35 + i * 126;
            const float hz = processor.dcoHz (i);
            const float amp = processor.dcoEnvelope (i);
            g.setColour (dark);
            g.fillRoundedRectangle (float (x), 140, 122, 111, 6);
            label (g, "DCO 0" + String (i + 1), { x, 149, 122, 21 }, 13, secondary, Justification::centred, true);
            label (g, hz > 0 ? String (hz, 1) + " Hz" : "Idle", { x, 175, 122, 29 }, 18,
                   hz > 0 ? white : secondary);
            for (int j = 0; j < 16; ++j)
            {
                g.setColour (amp * 16 > j ? violet : rim);
                g.fillRoundedRectangle (float (x + 14 + j * 6), 215, 4, 18, 1);
            }
        }
    }

    void paintLfos (Graphics& g)
    {
        g.setColour (Colour (0xff1c2126));
        g.fillRoundedRectangle (566, 92, 536, 632, 10);
        g.setColour (rim);
        g.drawRoundedRectangle (566, 92, 536, 632, 10, 1);
        label (g, "MODULATION", { 587, 102, 243, 30 }, 18, lime, Justification::centredLeft, true);
        label (g, "3 ASSIGNABLE LFOs", { 858, 104, 222, 24 }, 13, secondary, Justification::centredRight, true);
        for (int i = 0; i < 3; ++i)
        {
            const int y = 139 + 192 * i;
            if (! g.clipRegionIntersects ({ 575, y, 520, 180 })) continue;
            label (g, "LFO 0" + String (i + 1), { 587, y, 178, 24 }, 17, white, Justification::centredLeft, true);
            label (g, "WAVEFORM", { 587, y + 31, 178, 20 }, 12, secondary, Justification::centredLeft, true);
            label (g, "DESTINATION", { 587, y + 97, 178, 20 }, 12, secondary, Justification::centredLeft, true);
            g.setColour (dark);
            g.fillRoundedRectangle (808, float (y + 1), 272, 48, 4);
            g.setColour (rim);
            g.drawHorizontalLine (y + 25, 814, 1074);
            g.drawHorizontalLine (y - 4, 586, 1080);
            Path trace;
            const auto samples = processor.lfoHistory (i);
            for (int j = 0; j < Processor::historySize; ++j)
            {
                const float x = 814 + j * 2.f;
                const float v = y + 25 - 19 * samples[j];
                if (j == 0) trace.startNewSubPath (x, v);
                else trace.lineTo (x, v);
            }
            g.setColour (lime);
            g.strokePath (trace, PathStrokeType (1.6f));
            const auto point = trace.getCurrentPosition();
            g.fillEllipse (point.x - 3, point.y - 3, 6, 6);
        }
    }

    void timerCallback() override
    {
        if (digitalPage.isVisible())
        {
            for (int i = 0; i < 3; ++i) repaint (806, 139 + 192 * i, 277, 51);
            repaint (33, 138, 508, 116);
        }
        for (int i = 0; i < 8; ++i)
            rotors[i].update (processor.motorState (i));
    }

    Processor& processor;
    Component motorPage, digitalPage;
    TextButton motors { "MOTORS" }, modulation { "DCO + LFO" };
    Menu* routing = nullptr;
    OwnedArray<Component> controls;
    TooltipWindow tips { this, 700 };
    std::array<RotorDisplay, 8> rotors;
};

Editor::Editor (Processor& p) : AudioProcessorEditor (p), panel (std::make_unique<Panel> (p))
{
    addAndMakeVisible (*panel);
    setResizable (true, true);
    setResizeLimits (840, 557, 1680, 1113);
    getConstrainer()->setFixedAspectRatio (double (panelWidth) / panelHeight);
    setSize (panelWidth, panelHeight);
}

Editor::~Editor() = default;

void Editor::resized()
{
    panel->setTransform (juce::AffineTransform::scale (getWidth() / float (panelWidth),
                                                       getHeight() / float (panelHeight)));
}
}
