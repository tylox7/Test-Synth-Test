#include "Editor.h"
#include <cmath>

namespace motor
{
namespace
{
using namespace juce;
constexpr int panelWidth = 1120, panelHeight = 1008, scopeHeight = 122;
constexpr float tau = MathConstants<float>::twoPi;
const Colour brass (0xffffc568), copper (0xffff995f), amber (0xffe6a145),
             white (0xffffefd0), secondary (0xffd4b994), dark (0xff151311),
             rim (0xff705438), surface (0xff2c241d), phosphor (0xff48ff8a),
             glass (0xff07120b);

void disc (Graphics&, Point<float>, float, Colour, Colour);

void frame (Graphics& g, Rectangle<float> r, Colour ink)
{
    const float x = r.getX(), y = r.getY(), bottom = r.getBottom();
    g.setColour (Colours::black);
    g.fillRoundedRectangle (r.expanded (2), 9);
    ColourGradient metal (Colour (0xffd1a86b), x, y, Colour (0xff855f36), x, bottom, false);
    metal.addColour (.04, rim);
    metal.addColour (.62, Colour (0xff392b1e));
    metal.addColour (.94, Colour (0xffb18a57));
    g.setGradientFill (metal);
    g.fillRoundedRectangle (r, 8);
    ColourGradient face (Colour (0xff403329), x, y, dark, x, bottom, false);
    face.addColour (.08, surface);
    face.addColour (.55, Colour (0xff1c1916));
    g.setGradientFill (face);
    g.fillRoundedRectangle (r.reduced (2), 6);
    static const Image grain = []
    {
        // This tile lives across editor reopenings. Keep it independent of
        // the window's Direct2D device and map the pixels only once.
        Image tile (Image::RGB, 128, 128, false, SoftwareImageType());
        Image::BitmapData pixels (tile, Image::BitmapData::writeOnly);
        Random rng (7919);
        for (int row = 0; row < tile.getHeight(); ++row)
        {
            const int brush = rng.nextInt (24);
            for (int col = 0; col < tile.getWidth(); ++col)
            {
                const auto v = uint8 (brush + rng.nextInt (100));
                pixels.setPixelColour (col, row, Colour (v, v, v));
            }
        }
        return tile;
    }();
    g.setTiledImageFill (grain, 0, 0, .09f);
    g.fillRoundedRectangle (r.reduced (2), 6);
    g.setColour (ink.withAlpha (.24f));
    g.drawRoundedRectangle (r.reduced (4), 5, 1);
    for (float cx : { x + 10, r.getRight() - 10 })
        for (float cy : { y + 10, bottom - 10 })
        {
            disc (g, { cx, cy }, 4.3f, Colours::black, rim);
            disc (g, { cx, cy }, 3.3f, Colour (0xfff4d491), Colour (0xff634322));
            g.setColour (dark);
            const float dy = cx < r.getCentreX() ? -1.6f : 1.6f;
            g.drawLine (cx - 2, cy - dy, cx + 2, cy + dy, 1.3f);
        }
}

void label (Graphics& g, String text, Rectangle<int> area, float size, Colour colour,
            Justification alignment = Justification::centred, bool bold = false)
{
    if (text.isEmpty() || area.isEmpty()) return;

    g.setColour (colour);
    auto font = Font (FontOptions (size, bold ? Font::bold : Font::plain));
    font.setTypefaceName (bold ? Font::getDefaultSerifFontName() : Font::getDefaultMonospacedFontName());
    // A stripped-down Windows installation may lack the default family.
    // Avoid passing an unresolved typeface to JUCE's fitted text layout.
    if (font.getTypefacePtr() == nullptr)
    {
        static const auto families = Font::findAllTypefaceNames();
        for (const auto* family : { "Segoe UI", "Arial", "DejaVu Sans", "Liberation Sans" })
        {
            if (! families.contains (family, true)) continue;
            font.setTypefaceName (family);
            if (font.getTypefacePtr() != nullptr) break;
        }
        if (font.getTypefacePtr() == nullptr) return;
    }
    g.setFont (font.withExtraKerningFactor (bold ? .035f : .005f));
    if (bold)
    {
        g.setColour (Colours::black.withAlpha (.86f));
        g.drawFittedText (text, area.translated (0, 1), alignment, 1, .8f);
        g.setColour (colour);
    }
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

void glow (Graphics& g, const Path& path, Colour ink, float width)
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
    g.setColour (Colours::black);
    g.fillRoundedRectangle (r.translated (0, 1), 4);
    g.setGradientFill (ColourGradient (on ? Colour (0xff563717) : Colour (0xff494039), 0, r.getY(),
                                       on ? Colour (0xff33200d) : dark, 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, 4);
    g.setColour (on ? accent : over ? secondary : rim);
    g.drawRoundedRectangle (r, 4, 1);
    if (on)
    {
        g.setColour (amber.withAlpha (.33f));
        g.fillRoundedRectangle (r.getCentreX() - 14, r.getBottom() - 5, 28, 4, 2);
        g.setColour (brass);
        g.fillRoundedRectangle (r.getCentreX() - 10, r.getBottom() - 4, 20, 2, 1);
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

class PresetDisplay final : public Button
{
public:
    explicit PresetDisplay (Processor& p) : Button ("Factory presets"), processor (p)
    {
        setComponentID ("presetDisplay");
        setTooltip ("Select a factory preset. An asterisk indicates an edited sound.");
        onClick = [this] { openBank(); };
        refresh();
    }

    void refresh()
    {
        const auto index = processor.getCurrentProgram();
        const auto title = processor.getProgramName (index);
        const bool edited = processor.isProgramEdited();
        if (index == current && title == patchName && edited == changed) return;
        current = index;
        changed = edited;
        patchName = title;
        setTitle (title);
        repaint();
    }

    void paintButton (Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (1);
        g.setColour (over || down ? amber : rim);
        g.fillRoundedRectangle (r, 6);
        g.setColour (glass);
        g.fillRoundedRectangle (r.reduced (1), 5);
        g.setColour (phosphor.withAlpha (.07f));
        for (int y = 4; y < getHeight() - 3; y += 3)
            g.drawHorizontalLine (y, 5, r.getRight() - 4);
        label (g, String (current + 1).paddedLeft ('0', 2), { 3, 0, 35, getHeight() }, 16, amber);
        g.setColour (rim);
        g.drawVerticalLine (37, 7, r.getBottom() - 6);
        label (g, patchName + (changed ? " *" : ""), { 47, 0, getWidth() - 72, getHeight() },
               16, phosphor, Justification::centredLeft);
        const float x = r.getRight() - 15, y = r.getCentreY();
        g.setColour (amber);
        Path arrow;
        arrow.addTriangle (x - 5, y - 2, x + 5, y - 2, x, y + 3);
        g.fillPath (arrow);
    }

private:
    void openBank()
    {
        constexpr const char* groups[] { "Cyberpunk & Hardstyle Bass", "Ambient Drones & Pads",
                                         "Industrial Leads", "Rhythmic Arps & Sequences" };
        auto style = std::make_shared<LookAndFeel_V4>();
        style->setColour (PopupMenu::backgroundColourId, dark);
        style->setColour (PopupMenu::textColourId, white);
        style->setColour (PopupMenu::highlightedBackgroundColourId, rim);
        style->setColour (PopupMenu::highlightedTextColourId, brass);
        PopupMenu menu;
        menu.setLookAndFeel (style.get());
        for (int group = 0; group < 4; ++group)
        {
            PopupMenu sounds;
            sounds.setLookAndFeel (style.get());
            for (int i = group * 6; i < group * 6 + 6; ++i)
                sounds.addItem (i + 1, processor.getProgramName (i), true, i == current);
            menu.addSubMenu (groups[group], sounds, true, Image(), current / 6 == group);
        }
        menu.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()),
                            [safe = Component::SafePointer<PresetDisplay> (this), style] (int selection)
        {
            if (safe && selection > 0)
            {
                safe->processor.setCurrentProgram (selection - 1);
                safe->refresh();
            }
        });
    }
    Processor& processor;
    int current = -1;
    bool changed = false;
    String patchName;
};

class Dial final : public Slider
{
public:
    Dial (Processor& processor, const String& id, Spec description, String title, Colour colour,
          bool horizontal, bool mechanicalTrim = false)
        : spec (description), caption (title), accent (colour), wide (horizontal), trim (mechanicalTrim)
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

    void showPan (float position)
    {
        if (std::abs (position - livePan) < .002f) return;
        livePan = position;
        repaint();
    }
    void paint (Graphics& g) override
    {
        const bool mini = getHeight() < 45;
        const float r = mini ? 16.f : wide ? 26.f : trim ? 23.f : getWidth() < 90 ? 20.f : getHeight() < 96 ? 23.f : 27.f;
        const Point<float> c (mini ? 19.f : wide ? 31.f : getWidth() * .5f, getHeight() * .5f);
        const float start = -.39f * tau, end = .39f * tau;
        const float theta = jmap (float (valueToProportionOfLength (getValue())), start, end);
        const auto ink = isMouseOverOrDragging() ? accent.interpolatedWith (white, .45f) : accent;
        const int x = mini ? 44 : wide ? 67 : 0;
        const auto alignment = x > 0 ? Justification::centredLeft : Justification::centred;
        const int pad = trim ? 5 : 0;
        label (g, caption, { x + pad, x > 0 ? getHeight() / 2 - 18 : 0, getWidth() - x - 2 * pad, 18 },
               trim ? 11.2f : mini || getHeight() == 88 ? 13.f : 14.f,
               amber, alignment, true);
        label (g, displayValue (spec, float (getValue())),
               { x, x > 0 ? getHeight() / 2 : getHeight() - 18, getWidth() - x, 18 },
               wide ? 17.f : 14.f, white, alignment);
        // Engraved scale around the knurled brass ferrule.
        const int divisions = mini ? 8 : 20;
        const float origin = spec.low == -spec.high ? 0 : start;
        for (int i = 0; i <= divisions; ++i)
        {
            const float a = jmap (float (i) / divisions, start, end);
            const bool major = i % (divisions / 4) == 0;
            g.setColour (a >= std::min (origin, theta) && a <= std::max (origin, theta) ? ink : secondary.withAlpha (.6f));
            g.drawLine ({ polar (c, r - (major ? 3 : 1), a), polar (c, r + 1, a) }, major ? 1.6f : 1.f);
        }
        const float radius = r - 4;
        disc (g, c.translated (1, 2), radius + 1, dark, Colours::black);
        disc (g, c, radius, Colour (0xffffdc90), Colour (0xff754319));
        const int count = mini ? 24 : 48;
        g.setColour (dark.withAlpha (.55f));
        for (int i = 0; i < count; ++i)
        {
            const float a = tau * i / count;
            g.drawLine ({ polar (c, radius - 3, a), polar (c, radius - .5f, a) }, 1);
        }
        disc (g, c, radius - 2, Colour (0xff72552d), Colour (0xffe9b363));
        disc (g, c, radius - 3, Colour (0xff534a41), Colour (0xff080706));
        disc (g, c, radius - 5, Colour (0xff332e28), Colour (0xff161411));
        arc (g, c, radius - 5, -1.4f, .65f, 1, white.withAlpha (.20f));
        g.setColour (white);
        g.drawLine ({ polar (c, radius * .19f, theta), polar (c, radius - 2, theta) }, mini ? 1.8f : 2.3f);
        disc (g, polar (c, radius - 2, theta), 1.5f, white, ink);
        if (livePan <= 1.f)
        {
            const auto dot = polar (c, r - 1, end * livePan);
            disc (g, dot, 3.4f, phosphor.withAlpha (.4f), dark);
            disc (g, dot, 2.1f, white, phosphor);
        }
    }

    void mouseEnter (const MouseEvent& e) override { Slider::mouseEnter (e); repaint(); }
    void mouseExit (const MouseEvent& e) override { Slider::mouseExit (e); repaint(); }

private:
    float livePan = 2;
    Spec spec;
    String caption;
    Colour accent;
    bool wide, trim;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> attachment;
};

class Menu final : public ComboBox
{
public:
    Menu (Processor& p, const String& id, Colour accent)
    {
        setComponentID (id);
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

// A latched push-button. The playhead lamp is independent of its saved state.
class Switch final : public Button
{
public:
    Switch (Processor& p, String id, String off, String on, bool step = false)
        : Button (p.state.getParameter (id)->getName (60)), legends { off, on }, large (step),
          attachment (*p.state.getParameter (id), [this] (float v)
          {
              setToggleState (v > .5f, dontSendNotification);
          })
    {
        setComponentID (id);
        onClick = [this] { attachment.setValueAsCompleteGesture (getToggleState() ? 0.f : 1.f); };
        attachment.sendInitialUpdate();
    }
    void illuminate (bool current)
    {
        if (lit != current) { lit = current; repaint(); }
    }
    void paintButton (Graphics& g, bool over, bool down) override
    {
        const bool on = getToggleState();
        keyFace (g, getLocalBounds(), amber, on, over || down);
        if (! large)
        {
            label (g, legends[on], getLocalBounds(), 13, on ? brass : secondary, Justification::centred, true);
            return;
        }
        auto r = getLocalBounds().toFloat().reduced (5);
        if (on)
        {
            const auto lamp = lit ? Colour (0xffffda7b) : Colour (0xffc48030);
            g.setGradientFill (ColourGradient (lamp, 0, r.getY(), lit ? amber : Colour (0xff864811),
                                               0, r.getBottom(), false));
            g.fillRoundedRectangle (r, 4);
        }
        const Point<float> light { 14, getHeight() * .5f };
        disc (g, light, 4.f, dark, secondary);
        disc (g, light, 3.f, lit ? white : dark, lit ? phosphor : surface);
        label (g, legends[on], getLocalBounds().translated (4, 0), 20, on ? dark : secondary);
    }
private:
    String legends[2];
    bool large, lit = false;
    ParameterAttachment attachment;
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

void rotor (Graphics& g, Point<float> c, float angle, Colour colour, float hz)
{
    const bool running = hz > .1f;
    const Colour lamp (0xffff9e2c), red (0xffff3b1f);
    const float light = running ? .94f + .06f * std::cos (angle * 8) : .43f;
    disc (g, c, 47, rim, secondary);
    disc (g, c, 46, Colours::black, Colour (0xff30170c));
    // One optical mask per shaft. All four tracks advance against the same
    // strobe reference, with alternate tracks offset by half a tooth.
    Path mask;
    constexpr int teeth[] { 8, 12, 16, 24 };
    for (int band = 0; band < 4; ++band)
    {
        const float r = 20 + 8.f * band;
        const float step = tau / teeth[band];
        for (int n = 0; n < teeth[band]; ++n)
        {
            const float a = angle + (n + .5f * (band % 2)) * step;
            mask.addPieSegment (c.x - r, c.y - r, 2 * r, 2 * r, a, a + step * .5f, (r - 7.7f) / r);
        }
    }
    ColourGradient backlight (lamp.withAlpha (light), c.x, c.y, red.withAlpha (light), c.x, c.y + 45, true);
    backlight.addColour (.67, lamp.withAlpha (light));
    g.setGradientFill (backlight);
    g.fillPath (mask);
    g.setColour (lamp.withAlpha (running ? .13f : .035f));
    g.strokePath (mask, PathStrokeType (2));
    arc (g, c, 45, -1.2f, 1.2f, 2, Colours::black.withAlpha (.65f));
    disc (g, c, 12, white, rim);
    disc (g, c, 10, Colour (0xff58432d), Colour (0xffedb35e));
    disc (g, c, 8, Colour (0xffe0dbca), Colour (0xff544f46));
    disc (g, c, 5.5f, dark, Colour (0xff655444));
    g.setColour (brass);
    g.drawLine ({ polar (c, -4, angle), polar (c, 4, angle) }, 1.6f);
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
        frame (g, getLocalBounds().toFloat().reduced (2), ink);
        label (g, "OSCILLOSCOPE", { 18, 10, 205, 27 }, 17, white, Justification::centredLeft, true);
        g.setColour (phosphor);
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
        const auto screen = bounds.toFloat();
        g.setColour (rim);
        g.fillRoundedRectangle (screen.expanded (3), 17);
        g.setColour (Colours::black);
        g.fillRoundedRectangle (screen.expanded (2), 16);
        Path bezel;
        bezel.addRoundedRectangle (screen, 15);
        g.reduceClipRegion (bezel);
        g.fillAll (glass);
        const auto beam = phosphor;
        const int centre = bounds.getCentreY();
        for (int j = 1; j < 16; ++j)
        {
            const int x = bounds.getX() + j * bounds.getWidth() / 16;
            g.setColour (beam.withAlpha (.11f));
            g.drawVerticalLine (x, 11, 105);
            g.setColour (beam.withAlpha (.35f));
            for (int y : { centre - 23, centre, centre + 23 })
            {
                g.drawVerticalLine (x, float (y - 3), float (y + 4));
                g.drawHorizontalLine (y, float (x - 3), float (x + 4));
            }
        }
        for (int y : { centre - 23, centre, centre + 23 })
        {
            g.setColour (beam.withAlpha (y == centre ? .25f : .12f));
            g.drawHorizontalLine (y, float (bounds.getX()), float (bounds.getRight()));
        }
        Path trace;
        const float scale = 39 / jmax (peak, .025f);
        const int stride = peak == 0 ? length - 1 : 1;
        for (int n = 0; n < length; n += stride)
        {
            const float x = bounds.getX() + n * float (bounds.getWidth() - 1) / (length - 1);
            const float u = 2.f * n / (length - 1) - 1;
            const float y = centre - sample (start + n) * scale * (1 - .07f * u * u);
            if (n == 0) trace.startNewSubPath (x, y);
            else trace.lineTo (x, y);
        }
        glow (g, trace, beam, 1.7f);
        g.setColour (white.withAlpha (.65f));
        g.strokePath (trace, PathStrokeType (.65f));
        g.setColour (Colours::black.withAlpha (.22f));
        for (int y = bounds.getY(); y < bounds.getBottom(); y += 3)
            g.drawHorizontalLine (y, screen.getX(), screen.getRight());
        for (int j = 1; j <= 12; ++j)
        {
            g.setColour (Colours::black.withAlpha (.10f));
            g.drawRoundedRectangle (screen, 15, float (j));
        }
        g.setGradientFill (ColourGradient (white.withAlpha (.10f), 0, screen.getY(),
                                           white.withAlpha (0.f), 0, screen.getCentreY(), false));
        g.fillEllipse (screen.translated (-25, -66).expanded (32, 0));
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
    const Colour colours[3] { brass, copper, amber };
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
        rotor (g, { 60, 48 }, tau * state.turns + indexAngle, index < 4 ? brass : copper, state.hz());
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
    explicit Panel (Processor& p) : processor (p), preset (p)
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
        scope.setBounds (18, 85, 511, 116);
        addAndMakeVisible (preset);
        preset.setBounds (365, 5, 332, 34);
        for (int direction : { -1, 1 })
        {
            auto* button = new Tab (direction < 0 ? "< PREV" : "NEXT >", amber);
            controls.add (button);
            button->setComponentID (direction < 0 ? "presetPrev" : "presetNext");
            button->setBounds (direction < 0 ? 299 : 697, 5, 66, 34);
            button->onClick = [this, direction]
            {
                const int n = processor.getNumPrograms();
                processor.setCurrentProgram ((processor.getCurrentProgram() + direction + n) % n);
                preset.refresh();
            };
            addAndMakeVisible (button);
        }
        const Spec mechanical[] { crosstalkSpec, chassisSpec, gritSpec, micSpec, ironSpec, widthSpec };
        const char* names[] { "CROSSTALK", "CHASSIS RES", "OPTICAL GRIT", "MICROPHONICS", "IRON HYSTERESIS", "STEREO WIDTH" };
        const char* hints[] { "Adjacent coil bleed up to 25% and magnetic pitch pulling.",
                              "Body resonance at 85 and 165 Hz during spin-up.",
                              "Disc reflectivity, optical slew, magnetic saturation and brush arcs.",
                              "Bearing noise and shaft vibration. Follows Brake after key release.",
                              "Shared magnetic saturation and driver ripple before each bank filter.",
                              "Scale the motor image from mono to the full pan or Split positions." };
        constexpr int edges[] { 545, 628, 713, 802, 900, 1006, 1097 };
        for (int i = 0; i < int (std::size (mechanical)); ++i)
        {
            const auto& spec = mechanical[i];
            auto* knob = new Dial (p, spec.id, spec, names[i], amber, false, true);
            controls.add (knob);
            knob->setTooltip (hints[i]);
            knob->setBounds (edges[i], 107, edges[i + 1] - edges[i], 88);
            addAndMakeVisible (knob);
        }
        motors.setBounds (299, 41, 80, 32);
        modulation.setBounds (380, 41, 97, 32);
        motors.onClick = [this] { showDigital (false); };
        modulation.onClick = [this] { showDigital (true); };
        modulation.setComponentID ("digitalPage");
        motors.setComponentID ("motorsPage");
        showDigital (false);

        auto* allocation = controls.add (new Choice (p));
        allocation->setBounds (493, 41, 144, 32);
        allocation->setComponentID ("voiceMode");
        addAndMakeVisible (allocation);
        motorPage.setComponentID ("motorBank");
        for (int i = 0; i < 8; ++i)
        {
            rotors[i].bind (i);
            rotors[i].setBounds (37 + 548 * (i / 4) + (i % 4) * 126, 137, 120, 118);
            motorPage.addAndMakeVisible (rotors[i]);
            auto* pan = new Dial (p, panSpecs[i].id, panSpecs[i], "M" + String (i + 1) + " PAN",
                                  i < 4 ? brass : copper, false);
            controls.add (pan);
            pans[i] = pan;
            pan->setBounds (rotors[i].getX() + 9, 255, 105, 36);
            pan->setTooltip ("Motor pan in Stereo mode. Split fixes the two banks left and right.");
            motorPage.addAndMakeVisible (pan);
        }

        routing = new Menu (p, "routing", copper);
        controls.add (routing);
        addAndMakeVisible (routing);
        routing->setBounds (653, 41, 110, 32);
        routing->onChange = [this]
        {
            const bool stereo = routing->getSelectedItemIndex() == 0;
            for (auto* pan : pans)
            {
                pan->setEnabled (stereo);
                pan->setAlpha (stereo ? 1.f : .45f);
            }
            repaint();
        };
        routing->onChange();
        for (int layer = 0; layer < 3; ++layer)
        {
            const int x = layer == 1 ? 582 : 34;
            auto& page = layer == digital ? digitalPage : motorPage;
            const auto colour = layer == digital ? amber : layer == 0 ? brass : copper;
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
                knob->setTooltip ("Tube drive or the 1k emitter bypass pot. Zero bypasses the circuit.");
                auto* circuit = new Switch (p, circuitID[layer], "TUBE", "FUZZ");
                controls.add (circuit);
                circuit->setBounds (x + 404, 431, 100, 34);
                circuit->setTooltip ("Distortion type. Click to switch between Tube and Fuzz Face.");
                page.addAndMakeVisible (circuit);
                page.addAndMakeVisible (knob);
            }
            for (auto type : { wave, mode })
            {
                auto* selector = controls.add (new Choice (p, layer, type, colour));
                page.addAndMakeVisible (selector);
                if (type == wave) selector->setBounds (x, layer == digital ? 266 : 294, 504, layer == digital ? 37 : 31);
                else selector->setBounds (x + 88, 431, layer == digital ? 416 : 304, 34);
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
                dial (index, x + 126 * j, layer == digital ? 314 : 328, 126, layer == digital ? 98 : 86, specs[index].name);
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
                                                j == 0 ? copper : amber, true));
            knob->setBounds (785 + j * 171, 9, 160, 72);
            addAndMakeVisible (knob);
        }
        buildSequencer (p);
        processor.discardScope();
        timerCallback();
        startTimerHz (60);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (dark);
        g.setColour (rim);
        g.drawHorizontalLine (78, 18, 1102);
        const Point<float> centre { 44, 42 };
        for (int j = 0; j < 14; ++j)
        {
            const float a = j * tau / 14;
            g.setColour (amber);
            g.drawLine ({ polar (centre, 20, a), polar (centre, 25, a) }, 6);
        }
        disc (g, centre, 21, brass, rim);
        disc (g, centre, 18, dark, surface);
        disc (g, centre, 16, rim, brass);
        for (int j = 0; j < 6; ++j)
            disc (g, polar (centre, 11, j * tau / 6), 3.5f, dark, surface);
        disc (g, centre, 7, white, secondary);
        disc (g, centre, 4, dark, dark);
        label (g, "MotorSynthClone", { 80, 13, 210, 39 }, 25, white, Justification::centredLeft, true);
        label (g, "8 MOTORS   /   4 DIGITAL VOICES", { 81, 50, 214, 20 }, 12, secondary,
               Justification::centredLeft, true);
        g.setColour (rim);
        g.drawVerticalLine (774, 21, 70);
        g.drawVerticalLine (947, 21, 70);
        frame (g, { 541, 87, 559, 112 }, amber);
        label (g, "MASTER   /   MECHANICAL", { 541, 88, 559, 18 }, 13, white, Justification::centred, true);
        if (g.clipRegionIntersects ({ 16, 856, 1088, 140 }))
        {
            frame (g, { 18, 858, 1084, 134 }, amber);
            label (g, "ARP / SEQ", { 35, 866, 114, 26 }, 18, brass, Justification::centredLeft, true);
            label (g, tempo > 0 ? "HOST  " + String (tempo, 1) + " BPM" : "INTERNAL CLOCK",
                   { 221, 867, 143, 23 }, 13, tempo > 0 ? phosphor : secondary, Justification::centredRight);
            label (g, "MODE", { 35, 896, 112, 15 }, 12, amber, Justification::centredLeft, true);
            label (g, "RATE", { 173, 896, 90, 15 }, 12, amber, Justification::centredLeft, true);
            label (g, "OCTAVE", { 283, 896, 82, 15 }, 12, amber, Justification::centredLeft, true);
            g.setColour (rim);
            g.drawVerticalLine (378, 870, 980);
        }
        g.setOrigin (0, scopeHeight);
        const bool dco = digitalPage.isVisible();
        if (dco) paintLfos (g);
        for (int layer = 0; layer < (dco ? 1 : 2); ++layer)
        {
            const int x = 18 + 548 * layer;
            const auto colour = dco ? amber : layer == 0 ? brass : copper;
            const Rectangle<int> bounds { x, 92, 536, 632 };
            if (! g.clipRegionIntersects (bounds)) continue;
            frame (g, bounds.toFloat(), colour);
            g.setColour (colour);
            g.fillRoundedRectangle (float (x + 18), 109, 5, 16, 1);
            label (g, dco ? "DIGITAL ENGINE" : layer == 0 ? "VOICE 1" : "VOICE 2", { x + 33, 102, 225, 30 },
                   18, colour, Justification::centredLeft, true);
            const bool split = routing->getSelectedItemIndex() == 1;
            const String output = dco ? "DCO   /   CENTER" : ! split ? "STEREO" : layer == 0 ? "LEFT" : "RIGHT";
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
    void buildSequencer (Processor& p)
    {
        auto place = [&] (Component* c, int x, int y, int w, int h)
        {
            controls.add (c);
            addAndMakeVisible (c);
            c->setBounds (x, y, w, h);
        };
        place (new Switch (p, "arpOn", "OFF", "ON"), 144, 865, 72, 29);
        auto* modes = new Menu (p, "arpMode", amber);
        place (modes, 34, 912, 130, 28);
        place (new Menu (p, "arpRate", amber), 172, 912, 102, 28);
        place (new Menu (p, "arpOctaves", amber), 282, 912, 82, 28);
        place (new Dial (p, gateSpec.id, gateSpec, "GATE", brass, false), 35, 946, 128, 38);
        auto* fallback = new Dial (p, tempoSpec.id, tempoSpec, "INTERNAL", brass, false);
        fallback->setTooltip ("Fallback tempo when the host does not supply BPM.");
        place (fallback, 172, 946, 171, 38);
        for (int i = 0; i < 8; ++i)
        {
            const int x = 390 + 87 * i;
            const auto number = "0" + String (i + 1);
            switches[i] = new Switch (p, stepID (i, "Active"), number, number, true);
            switches[i]->setTooltip ("Step " + number + "   /   Click to switch between a hit and a rest.");
            place (switches[i], x, 869, 82, 44);
            auto* ratchet = new Menu (p, stepID (i, "Ratchet"), brass);
            ratchet->setTooltip ("Ratchet count within this step.");
            place (ratchet, x + 2, 918, 78, 28);
            auto* tie = ties[i] = new Switch (p, stepID (i, "Tie"), "TIE", "TIE");
            tie->setTooltip ("Hold the final hit through the next active step. A rest breaks the tie.");
            place (tie, x, 950, 82, 30);
            pitches[i] = new Menu (p, stepID (i, "Pitch"), brass);
            pitches[i]->setTooltip ("8-Step Seq pitch in semitones from the lowest held key.");
            place (pitches[i], x + 2, 906, 78, 22);
            ratchets[i] = ratchet;
        }
        modes->onChange = [this, modes]
        {
            const bool seq = modes->getSelectedItemIndex() == 4;
            for (int i = 0; i < 8; ++i)
            {
                pitches[i]->setVisible (seq);
                switches[i]->setSize (82, seq ? 35 : 44);
                ratchets[i]->setBounds (392 + 87 * i, seq ? 930 : 918, 78, seq ? 22 : 28);
                ties[i]->setBounds (390 + 87 * i, seq ? 954 : 950, 82, seq ? 26 : 30);
            }
        };
        modes->onChange();
    }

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
        frame (g, { 566, 92, 536, 632 }, amber);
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
        preset.refresh();
        if (tempo != processor.hostTempo())
        {
            tempo = processor.hostTempo();
            repaint (220, 865, 146, 26);
        }
        const int step = processor.currentStep();
        for (int i = 0; i < 8; ++i)
        {
            switches[i]->illuminate (step == i);
            pans[i]->showPan (processor.currentPan (i));
        }
        if (digitalPage.isVisible())
        {
            for (int i = 0; i < 3; ++i) repaint (806, scopeHeight + 139 + 192 * i, 277, 51);
            repaint (33, scopeHeight + 138, 508, 116);
        }
        for (int i = 0; i < 8; ++i)
            rotors[i].update (processor.motorState (i));
    }

    Processor& processor;
    PresetDisplay preset;
    Component motorPage, digitalPage;
    Tab motors { "MOTORS", brass }, modulation { "DCO + LFO", amber };
    Oscilloscope scope;
    std::array<Dial*, 8> pans {};
    std::array<Switch*, 8> switches {}, ties {};
    std::array<Menu*, 8> pitches {}, ratchets {};
    float tempo = 0;
    Menu* routing = nullptr;
    OwnedArray<Component> controls;
    TooltipWindow tips { this, 700 };
    std::array<RotorDisplay, 8> rotors;
};

Editor::Editor (Processor& p) : AudioProcessorEditor (p), panel (std::make_unique<Panel> (p))
{
    addAndMakeVisible (*panel);
    setResizable (true, true);
    setResizeLimits (700, 630, 1680, 1512);
    getConstrainer()->setFixedAspectRatio (double (panelWidth) / panelHeight);
    int height = panelHeight;
    if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        height = juce::jlimit (630, panelHeight, display->userArea.getHeight() - 110);
    setSize (juce::roundToInt (height * double (panelWidth) / panelHeight), height);
}

Editor::~Editor() = default;

#if JUCE_WINDOWS
void Editor::parentHierarchyChanged()
{
    AudioProcessorEditor::parentHierarchyChanged();
    // The VST3 wrapper creates a fresh native peer on each attach. Select
    // GDI before the first paint in FL and its plugin bridge only.
    if (auto* peer = getPeer(); peer != nullptr && juce::PluginHostType().isFruityLoops())
    {
        const int software = peer->getAvailableRenderingEngines().indexOf ("Software Renderer");
        if (software >= 0 && peer->getCurrentRenderingEngine() != software)
            peer->setCurrentRenderingEngine (software);
    }
}
#endif

void Editor::resized()
{
    panel->setTransform (juce::AffineTransform::scale (getWidth() / float (panelWidth),
                                                       getHeight() / float (panelHeight)));
}
}
