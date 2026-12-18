#include "Editor.h"
#include <cmath>

namespace motor
{
namespace
{
using namespace juce;
constexpr int panelWidth = 1120, panelHeight = 864, scopeHeight = 122;
constexpr float tau = MathConstants<float>::twoPi;
const Colour cyan (0xff00f3ff), pink (0xffff0055), amber (0xffffb800),
             white (0xffedf3ff), secondary (0xffa6b1c7), dark (0xff0a0b10),
             rim (0xff30374a), surface (0xff131620);

void etched (Graphics& g, Rectangle<float> r, Colour ink)
{
    const float x = r.getX(), y = r.getY(), w = r.getWidth(), h = r.getHeight();
    Path border;
    border.startNewSubPath (x, y + 10);
    border.lineTo (x + 10, y);
    border.lineTo (x + w, y);
    border.lineTo (x + w, y + h - 10);
    border.lineTo (x + w - 10, y + h);
    border.lineTo (x, y + h);
    border.closeSubPath();
    g.setGradientFill (ColourGradient (surface.interpolatedWith (ink, .045f), x, y,
                                        Colour (0xff0f111a), x, y + h, false));
    g.fillPath (border);
    g.setColour (ink.withAlpha (.06f));
    g.strokePath (border, PathStrokeType (4));
    g.setColour (ink.withAlpha (.48f));
    g.strokePath (border, PathStrokeType (1));
    g.setColour (ink);
    g.fillRect (x + 11, y - 1, 76.f, 2.f);
    const int marks = w < 300 ? 2 : 4;
    for (int i = 0; i < marks; ++i)
        g.drawLine (x + w - 21 - 6 * i, y + h - 4, x + w - 17 - 6 * i, y + h - 10, 2);
}

void label (Graphics& g, String text, Rectangle<int> area, float size, Colour colour,
            Justification alignment = Justification::centred, bool bold = false)
{
    g.setColour (colour);
    auto font = Font (FontOptions (size, bold ? Font::bold : Font::plain));
    if (! bold) font.setTypefaceName (Font::getDefaultMonospacedFontName());
    g.setFont (font.withExtraKerningFactor (bold ? .035f : .005f));
    g.drawFittedText (text, area, alignment, 1, .8f);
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

void neon (Graphics& g, const Path& path, Colour ink, float width)
{
    for (auto grow : { 7.f, 3.f, 0.f })
    {
        g.setColour (grow == 0 ? ink : ink.withAlpha (grow > 4 ? .07f : .19f));
        g.strokePath (path, PathStrokeType (width + grow, PathStrokeType::curved, PathStrokeType::rounded));
    }
}

void keyFace (Graphics& g, Rectangle<int> bounds, Colour accent, bool on, bool over)
{
    auto r = bounds.toFloat().reduced (1.5f);
    g.setColour (on ? accent.withAlpha (.15f) : over ? rim : Colour (0xff191e2b));
    g.fillRect (r);
    g.setColour (on ? accent : over ? secondary : rim);
    g.drawRect (r, 1);
    if (on)
    {
        g.fillRect (r.getX(), r.getBottom() - 2, r.getWidth(), 2.f);
        g.setColour (accent.withAlpha (.15f));
        g.fillRect (r.getX(), r.getBottom() - 4, r.getWidth(), 4.f);
    }
}

class Tab final : public Button
{
public:
    Tab (String title, Colour c) : Button (title), accent (c) {}
    void paintButton (Graphics& g, bool over, bool down) override
    {
        keyFace (g, getLocalBounds(), accent, getToggleState(), over || down);
        label (g, getName(), getLocalBounds(), 13, getToggleState() ? accent : white,
               Justification::centred, true);
    }
private:
    Colour accent;
};

class Dial final : public Slider
{
public:
    Dial (Processor& processor, const String& id, Spec description, String title, Colour colour,
          bool horizontal)
        : spec (description), caption (title), accent (colour), wide (horizontal)
    {
        setComponentID (id);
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
        const bool mini = getHeight() < 45;
        const float r = mini ? 16.f : wide ? 26.f : getWidth() < 90 ? 20.f : getHeight() < 96 ? 23.f : 27.f;
        const Point<float> c (mini ? 19.f : wide ? 31.f : getWidth() * .5f, getHeight() * .5f);
        const float start = -.39f * tau, end = .39f * tau;
        const float theta = jmap (float (valueToProportionOfLength (getValue())), start, end);
        const auto ink = isMouseOverOrDragging() ? accent.interpolatedWith (white, .45f) : accent;
        const int x = mini ? 44 : wide ? 67 : 0;
        const auto alignment = x > 0 ? Justification::centredLeft : Justification::centred;
        label (g, caption, { x, x > 0 ? getHeight() / 2 - 18 : 0, getWidth() - x, 18 },
               mini ? 12 : 13, secondary, alignment, true);
        label (g, displayValue (spec, float (getValue())),
               { x, x > 0 ? getHeight() / 2 : getHeight() - 18, getWidth() - x, 18 },
               wide ? 17.f : 14.f, white, alignment);
        Path lit, dim;
        const float origin = spec.low == -spec.high ? 0 : start;
        const int steps = mini ? 15 : 25;
        for (int i = 0; i < steps; ++i)
        {
            const float a = jmap ((i + .5f) / steps, start, end);
            auto& path = a >= std::min (origin, theta) && a <= std::max (origin, theta) ? lit : dim;
            path.startNewSubPath (polar (c, r - 2, a));
            path.lineTo (polar (c, r + 1, a));
        }
        g.setColour (Colour (0xff384256));
        g.strokePath (dim, PathStrokeType (2));
        neon (g, lit, ink, 2.1f);
        disc (g, c, r - 4, Colour (0xff515a70), Colour (0xff090b12));
        disc (g, c, r - 5, Colour (0xff252c3d), Colour (0xff10131c));
        arc (g, c, r - 7, -1.25f, 1.25f, 1, white.withAlpha (.09f));
        Path pointer;
        pointer.startNewSubPath (polar (c, r * .28f, theta));
        pointer.lineTo (polar (c, r - 5, theta));
        neon (g, pointer, ink, 2);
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
            keyFace (g, getLocalBounds(), accent, on, over || down);
            auto ink = on ? accent.interpolatedWith (white, .14f) : secondary;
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
    const auto ink = running ? colour : colour.withMultipliedSaturation (.48f).darker (1.5f);
    disc (g, c, 47, ink.withAlpha (.44f), rim);
    disc (g, c, 46, Colour (0xff06080e), dark);
    Path tracks, marks;
    for (int band = 0; band < 3; ++band)
    {
        const int ratio = 1 << band;
        const int segments = 16 / ratio;
        const float r = 40 - 10.f * band;
        const float step = tau / segments;
        for (int n = 0; n < segments; ++n)
        {
            const float a = angle * ratio + n * step;
            // A short index segment distinguishes the first sector of each band.
            tracks.addCentredArc (c.x, c.y, r, r, 0, a, a + step * (n == 0 ? .27f : .60f), true);
            marks.startNewSubPath (polar (c, r - 3, a));
            marks.lineTo (polar (c, r + 3, a));
        }
    }
    g.setColour (ink.withAlpha (.12f));
    g.strokePath (tracks, PathStrokeType (10));
    g.setColour (ink);
    g.strokePath (tracks, PathStrokeType (6));
    g.setColour (white.withAlpha (running ? .7f : .15f));
    g.strokePath (marks, PathStrokeType (1.5f));
    disc (g, c, 14, rim, surface);
    disc (g, c, 13, dark, surface);
    label (g, "0" + String (index + 1), { int (c.x) - 14, int (c.y) - 10, 28, 20 },
           13, running ? white : secondary, Justification::centred, true);
    label (g, running ? String (hz, 1) + " Hz" : "0.0 Hz",
           { int (c.x) - 60, int (c.y) + 49, 120, 19 }, 14, running ? colour.interpolatedWith (white, .23f) : secondary);
}

class Oscilloscope final : public Component
{
public:
    Oscilloscope()
    {
        setComponentID ("oscilloscope");
        int x = 14;
        for (int i = 0; i < 3; ++i)
        {
            const int w = i == 2 ? 114 : 77;
            auto* tab = sources.add (new Tab (i == 2 ? "MASTER SUM" : "VOICE " + String (i + 1), colours[i]));
            tab->setComponentID ("scope" + String (i));
            tab->onClick = [this, i] { select (i); };
            addAndMakeVisible (tab);
            tab->setBounds (x, 42, w, 32);
            x += w;
        }
        select (2);
    }

    void refresh (Processor& p)
    {
        if (p.readScope (history) > 0) repaint();
    }

    void paint (Graphics& g) override
    {
        const auto ink = colours[source];
        etched (g, getLocalBounds().toFloat().reduced (2), ink);
        label (g, "OSCILLOSCOPE", { 18, 10, 205, 27 }, 17, white, Justification::centredLeft, true);
        g.setColour (ink);
        g.fillEllipse (222, 21, 6, 6);
        label (g, "LIVE", { 233, 12, 44, 24 }, 13, ink, Justification::centredLeft, true);

        // Trigger at the last positive crossing that still leaves a complete sweep.
        constexpr int length = 1024;
        int start = length;
        auto sample = [this] (int n) { return history[n][source]; };
        for (int n = length; n > 0; --n)
            if (sample (n - 1) <= 0 && sample (n) > 0) { start = n; break; }
        float peak = 0;
        for (int n = 0; n < length; ++n)
            peak = jmax (peak, std::abs (sample (start + n)));
        label (g, "1024 SAMPLES", { 18, 78, 130, 26 }, 13, secondary, Justification::centredLeft);
        label (g, peak > .00001f ? String (Decibels::gainToDecibels (peak), 1) + " dB" : "-INF dB",
               { 155, 78, 119, 26 }, 14, ink, Justification::centredRight);

        const Rectangle<int> bounds (298, 11, getWidth() - 316, 94);
        g.setColour (dark);
        g.fillRect (bounds);
        g.setColour (ink.withAlpha (.26f));
        g.drawRect (bounds);
        g.reduceClipRegion (bounds);
        const int centre = bounds.getCentreY();
        for (int j = 1; j < 16; ++j)
        {
            const int x = bounds.getX() + j * bounds.getWidth() / 16;
            g.setColour (ink.withAlpha (.11f));
            g.drawVerticalLine (x, 11, 105);
            g.setColour (secondary.withAlpha (.45f));
            for (int y : { centre - 23, centre, centre + 23 })
            {
                g.drawVerticalLine (x, float (y - 3), float (y + 4));
                g.drawHorizontalLine (y, float (x - 3), float (x + 4));
            }
        }
        for (int y : { centre - 23, centre, centre + 23 })
        {
            g.setColour (ink.withAlpha (y == centre ? .25f : .12f));
            g.drawHorizontalLine (y, float (bounds.getX()), float (bounds.getRight()));
        }
        Path trace;
        const float scale = 39 / jmax (peak, .025f);
        const int stride = peak == 0 ? length - 1 : 1;
        for (int n = 0; n < length; n += stride)
        {
            const float x = bounds.getX() + n * float (bounds.getWidth() - 1) / (length - 1);
            const float y = centre - sample (start + n) * scale;
            if (n == 0) trace.startNewSubPath (x, y);
            else trace.lineTo (x, y);
        }
        neon (g, trace, ink, 1.7f);
        g.setColour (white.withAlpha (.65f));
        g.strokePath (trace, PathStrokeType (.65f));
    }

private:
    void select (int index)
    {
        source = index;
        for (int i = 0; i < sources.size(); ++i)
            sources[i]->setToggleState (i == index, dontSendNotification);
        repaint();
    }
    OwnedArray<Tab> sources;
    const Colour colours[3] { cyan, pink, amber };
    Processor::ScopeHistory history {};
    int source = 2;
};

class RotorDisplay final : public Component, public SettableTooltipClient
{
public:
    void bind (int motor)
    {
        index = motor;
        setComponentID ("rotor" + String (motor + 1));
        setName ("Motor " + String (motor + 1));
        const auto t = MotorTolerances::forIndex (motor);
        indexAngle = t.discEccentricityPhase;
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
        rotor (g, { 60, 48 }, tau * state.turns + indexAngle, index < 4 ? cyan : pink, state.hz(), index);
    }
private:
    int index = 0;
    float indexAngle = 0;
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
            page->setBounds (0, scopeHeight, panelWidth, panelHeight - scopeHeight);
            page->setInterceptsMouseClicks (false, true);
        }
        addAndMakeVisible (motors);
        addAndMakeVisible (modulation);
        addAndMakeVisible (scope);
        scope.setBounds (18, 85, 844, 116);
        for (int i = 0; i < 2; ++i)
        {
            const auto& spec = i == 0 ? crosstalkSpec : chassisSpec;
            auto* knob = new Dial (p, spec.id, spec, i == 0 ? "CROSSTALK" : "CHASSIS RES", amber, false);
            controls.add (knob);
            knob->setTooltip (i == 0 ? "Coil bleed per adjacent motor, up to 8% at maximum."
                                     : "Level of the 110 Hz chassis resonance on acceleration.");
            knob->setBounds (877 + i * 110, 107, 110, 88);
            addAndMakeVisible (knob);
        }
        motors.setBounds (299, 36, 80, 34);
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

        routing = new Menu (p, "routing", pink);
        controls.add (routing);
        addAndMakeVisible (routing);
        routing->setBounds (653, 36, 110, 33);
        routing->onChange = [this] { repaint(); };
        for (int layer = 0; layer < 3; ++layer)
        {
            const int x = layer == 1 ? 582 : 34;
            auto& page = layer == digital ? digitalPage : motorPage;
            const auto colour = layer == digital ? amber : layer == 0 ? cyan : pink;
            if (layer != digital)
                for (auto param : { detune, driftAmount })
                {
                    auto* bar = new Dial (p, paramID (layer, param), specs[param],
                                          param == detune ? "DETUNE" : "DRIFT", colour, false);
                    controls.add (bar);
                    bar->setTooltip (param == detune ? "Unison spread in cents above and below pitch"
                                                     : "Scales drift, disc wobble and flutter. Fixed trims remain at 0%.");
                    bar->setBounds (x + (param == detune ? 137 : 290), 96, 128, 40);
                    page.addAndMakeVisible (bar);
                }
            const int filterWidth = layer == digital ? 126 : 101;
            if (layer != digital)
            {
                const auto& spec = distortionSpecs[layer];
                auto* knob = new Dial (p, spec.id, spec, "DISTORTION", colour, false);
                controls.add (knob);
                knob->setBounds (x + 4 * filterWidth, 472, 100, 98);
                knob->setTooltip ("Post-filter saturation with automatic gain compensation.");
                page.addAndMakeVisible (knob);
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
                dial (drive + j, x + filterWidth * j, 472, filterWidth, 98, j == 3 ? "Env depth" : specs[drive + j].name);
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
            addControl (new Menu (p, lfoID (i, shape), amber), 587, 53, 188, 33);
            addControl (new Menu (p, lfoID (i, destination), amber), 587, 119, 188, 33);
            addControl (new Dial (p, lfoID (i, speedHz), rateSpec, "RATE", amber, false), 817, 62, 118, 98);
            addControl (new Dial (p, lfoID (i, amount), amountSpec, "DEPTH", amber, false), 953, 62, 118, 98);
        }
        for (int j = 0; j < 2; ++j)
        {
            const auto& spec = j == 0 ? crossSpec : masterSpec;
            auto* knob = controls.add (new Dial (p, spec.id, spec, j == 0 ? "CROSS-MOD" : "MASTER",
                                                j == 0 ? pink : amber, true));
            knob->setBounds (785 + j * 171, 9, 160, 72);
            addAndMakeVisible (knob);
        }
        processor.discardScope();
        timerCallback();
        startTimerHz (60);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (dark);
        // Twin-polarity mark and etched rail.
        g.setColour (rim);
        g.drawHorizontalLine (78, 18, 1102);
        g.setColour (cyan);
        g.fillRect (18, 77, 106, 2);
        g.setColour (pink);
        g.fillRect (126, 77, 57, 2);
        const Point<float> centre { 44, 45 };
        for (int j = 0; j < 8; ++j)
            arc (g, centre, 21, j * tau / 8, (j + .77f) * tau / 8, 7, j < 4 ? pink : cyan);
        disc (g, centre, 10, white, secondary);
        disc (g, centre, 4, dark, dark);
        label (g, "MotorSynthClone", { 80, 13, 210, 39 }, 25, white, Justification::centredLeft, true);
        label (g, "8 MOTORS    /    4 DIGITAL VOICES", { 81, 50, 214, 20 }, 12, secondary,
               Justification::centredLeft, true);
        g.setColour (rim);
        g.drawVerticalLine (774, 21, 70);
        g.drawVerticalLine (947, 21, 70);
        label (g, "ENGINE", { 300, 13, 160, 20 }, 12, secondary, Justification::centredLeft, true);
        label (g, "VOICE MODE", { 494, 13, 140, 20 }, 12, secondary, Justification::centredLeft, true);
        label (g, "MOTOR OUT", { 654, 13, 110, 20 }, 12, secondary, Justification::centredLeft, true);
        etched (g, { 874, 87, 226, 112 }, amber);
        label (g, "MECHANICAL", { 874, 89, 226, 18 }, 13, amber, Justification::centred, true);
        g.setOrigin (0, scopeHeight);
        const bool dco = digitalPage.isVisible();
        if (dco) paintLfos (g);
        for (int layer = 0; layer < (dco ? 1 : 2); ++layer)
        {
            const int x = 18 + 548 * layer;
            const auto colour = dco ? amber : layer == 0 ? cyan : pink;
            const Rectangle<int> bounds { x, 92, 536, 632 };
            if (! g.clipRegionIntersects (bounds)) continue;
            etched (g, bounds.toFloat(), colour);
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
                g.setColour (amp * 16 > j ? amber : rim);
                g.fillRoundedRectangle (float (x + 14 + j * 6), 215, 4, 18, 1);
            }
        }
    }

    void paintLfos (Graphics& g)
    {
        etched (g, { 566, 92, 536, 632 }, amber);
        label (g, "MODULATION", { 587, 102, 243, 30 }, 18, amber, Justification::centredLeft, true);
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
            g.setColour (amber);
            g.strokePath (trace, PathStrokeType (1.6f));
            const auto point = trace.getCurrentPosition();
            g.fillEllipse (point.x - 3, point.y - 3, 6, 6);
        }
    }

    void timerCallback() override
    {
        scope.refresh (processor);
        if (digitalPage.isVisible())
        {
            for (int i = 0; i < 3; ++i) repaint (806, scopeHeight + 139 + 192 * i, 277, 51);
            repaint (33, scopeHeight + 138, 508, 116);
        }
        for (int i = 0; i < 8; ++i)
            rotors[i].update (processor.motorState (i));
    }

    Processor& processor;
    Component motorPage, digitalPage;
    Tab motors { "MOTORS", cyan }, modulation { "DCO + LFO", amber };
    Oscilloscope scope;
    Menu* routing = nullptr;
    OwnedArray<Component> controls;
    TooltipWindow tips { this, 700 };
    std::array<RotorDisplay, 8> rotors;
};

Editor::Editor (Processor& p) : AudioProcessorEditor (p), panel (std::make_unique<Panel> (p))
{
    addAndMakeVisible (*panel);
    setResizable (true, true);
    setResizeLimits (840, 648, 1680, 1296);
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
