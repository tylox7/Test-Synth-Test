#include "Processor.h"

namespace motor
{
namespace
{
constexpr const char* titles[] {
    "BASS: Cyber Sub-Rotor", "BASS: Hardstyle Torque Punch", "BASS: Fuzz Face Acid Grind",
    "BASS: Dystopian Unison Reese", "BASS: Optical 303 Squelch", "BASS: Hydraulic Low-End",
    "DRONE: Turbine Cathedral", "DRONE: Orbital Rotor Choir", "DRONE: Magnetic Crosstalk",
    "PAD: Brass & Steam Strings", "PAD: Slow Brake Requiem", "PAD: Subterranean Hum",
    "LEAD: Scrapyard Siren", "LEAD: Commutator Screamer", "LEAD: Replicant Brass",
    "LEAD: Cross-Mod Arc", "LEAD: Broken Tachometer", "LEAD: Tube Coil Solo",
    "ARP: Ratchet Factory", "ARP: Neon Chase 16ths", "ARP: Rotor Ping-Pong",
    "SEQ: Hardstyle Gate", "SEQ: Steam Valve Pulse", "SEQ: Strobe Polyrhythm"
};
static_assert (std::size (titles) == FactoryPresets::size);

struct Recipe
{
    juce::ValueTree tree;
    void set (const juce::String& id, float value)
    {
        auto child = tree.getChildWithProperty ("id", id);
        jassert (child.isValid());
        child.setProperty ("value", value, nullptr);
    }
    void layer (int bank, Param param, float value) { set (paramID (bank, param), value); }

    // Negative distortion amounts select the germanium circuit in a recipe.
    void motor (int bank, int disc, float semitones, int spin, int hz, int q, float distortion)
    {
        layer (bank, wave, float (disc));
        layer (bank, tune, semitones);
        layer (bank, accel, float (spin));
        layer (bank, cutoff, float (hz));
        layer (bank, resonance, float (q));
        set (distortionSpecs[bank].id, std::abs (distortion));
        set (circuitID[bank], distortion < 0 ? 1.f : 0.f);
    }
    void body (float grit, float bleed, float torque, float am, float width, float whir, float iron)
    {
        set (micSpec.id, whir);
        set (ironSpec.id, iron);
        set ("opticalGrit", grit);
        set ("crosstalkAmount", bleed);
        set ("chassisResonance", torque);
        set ("cross", am);
        set ("motorStereoWidth", width);
    }
    void envelope (int attack, int decay, int sustain, int releaseMs)
    {
        for (int bank = 0; bank < 3; ++bank)
        {
            layer (bank, ampA, float (attack));
            layer (bank, ampD, float (decay));
            layer (bank, ampS, float (sustain));
            layer (bank, ampR, float (releaseMs));
        }
    }
    void digitalLayer (int disc, float pitch, float volume, float hiss = 0)
    {
        layer (digital, wave, float (disc));
        layer (digital, tune, pitch);
        layer (digital, level, volume);
        layer (digital, noise, hiss);
    }
    void mod (int slot, int target, float hz, int depthPercent, int waveform = 0)
    {
        set (lfoID (slot, destination), float (target));
        set (lfoID (slot, speedHz), hz);
        set (lfoID (slot, amount), float (depthPercent));
        set (lfoID (slot, shape), float (waveform));
    }
    // Each digit gives the number of hits. A zero makes a rest.
    void rhythm (int order, int division, int octaves, int gate, const char (&hits)[9],
                 unsigned ties, std::array<int, 8> offsets = {})
    {
        set ("arpOn", 1);
        set ("arpMode", float (order));
        set ("arpRate", float (division));
        set ("arpOctaves", float (octaves - 1));
        set ("arpGate", float (gate));
        for (int i = 0; i < 8; ++i)
        {
            const int countHits = hits[i] - '0';
            set (stepID (i, "Active"), countHits ? 1.f : 0.f);
            set (stepID (i, "Ratchet"), float (std::max (0, countHits - 1)));
            set (stepID (i, "Tie"), float ((ties >> i) & 1u));
            if (order == 4) set (stepID (i, "Pitch"), float (12 + offsets[i]));
        }
    }
};

void design (Recipe r, int index)
{
    // Match representative bass lines, held pad chords, leads and patterns
    // around -23 LUFS while leaving headroom for the torque transients.
    constexpr float trimDb[] {
        -6, -6.5f, -8, -6.5f, -5, -6,
        -12, -12, -11.5f, -9.5f, -12.5f, -9.5f,
        -10, -8.5f, -7.5f, -6.5f, -9.5f, -9,
        -7, -6, -5.5f, -7, -5, -6
    };
    static_assert (std::size (trimDb) == FactoryPresets::size);
    r.set ("master", trimDb[index]);
    if (index < 6)
    {
        r.set ("voiceMode", 1);
        r.digitalLayer (0, -12, 32);
        r.envelope (3, 230, 78, 120);
        for (int b : { 0, 1 })
        {
            r.layer (b, filterA, 2);
            r.layer (b, filterD, 225);
            r.layer (b, filterS, 8);
            r.layer (b, drive, 9);
            r.layer (b, brake, 350);
        }
    }
    else if (index < 12)
    {
        r.envelope (850, 1700, 83, 2800);
        r.layer (0, brake, 3400);
        r.layer (1, brake, 4500);
        for (int b : { 0, 1 })
        {
            r.layer (b, filterA, 1450);
            r.layer (b, filterD, 2400);
            r.layer (b, filterR, 2700);
        }
        r.mod (0, panTarget, .09f, 65);
        r.mod (1, 3, .13f, 26, 1);
        r.mod (2, 8, .07f, -23);
    }
    else if (index < 18)
    {
        r.set ("voiceMode", 1);
        r.envelope (8, 410, 77, 225);
        r.layer (0, brake, 170);
        r.layer (1, brake, 265);
        r.digitalLayer (3, 0, 18);
    }
    else
    {
        r.envelope (3, 120, 52, 66);
        r.digitalLayer (3, 12, 16);
        for (int b : { 0, 1 })
        {
            r.layer (b, filterA, 2);
            r.layer (b, filterD, 94);
            r.layer (b, filterS, 10);
            r.layer (b, brake, 550);
        }
    }

    switch (index)
    {
        case 0:
            r.motor (0, 3, 0, 23, 1050, 27, .33f);
            r.motor (1, 0, -12, 49, 580, 12, .18f);
            r.body (.35f, .19f, .58f, 12, .52f, .40f, .45f);
            r.layer (1, detune, 4);
            break;
        case 1:
            r.motor (0, 1, -12, 4, 700, 45, .92f);
            r.motor (1, 3, 0, 12, 1600, 30, -.44f);
            r.body (.78f, .34f, 1, 46, .43f, .31f, .84f);
            r.layer (0, depth, 4.5f);
            r.layer (0, filterD, 95);
            r.envelope (1, 155, 42, 70);
            break;
        case 2:
            r.motor (0, 3, 0, 35, 490, 82, -.81f);
            r.motor (1, 2, -12, 62, 1160, 57, .51f);
            r.body (.87f, .55f, .66f, 32, .7f, .55f, .72f);
            r.layer (0, depth, 3.6f);
            r.mod (0, 3, .75f, 35, 1);
            break;
        case 3:
            r.motor (0, 1, -.12f, 83, 1900, 28, .51f);
            r.motor (1, 1, .13f, 140, 1250, 42, .44f);
            r.body (.52f, .61f, .4f, 9, 1, .47f, .63f);
            r.layer (0, detune, 33);
            r.layer (1, detune, 23);
            r.mod (0, panTarget, .24f, 53);
            r.mod (1, 8, .36f, 20);
            break;
        case 4:
            r.motor (0, 1, 0, 18, 330, 91, .57f);
            r.motor (1, 2, -12, 42, 670, 64, .24f);
            r.body (.64f, .16f, .49f, 8, .42f, .25f, .42f);
            r.layer (0, depth, 4.8f);
            r.layer (0, filterD, 165);
            r.layer (1, level, 45);
            r.mod (0, 3, .38f, 26);
            break;
        case 5:
            r.motor (0, 0, -12, 52, 410, 23, .75f);
            r.motor (1, 3, -12, 93, 820, 33, -.31f);
            r.body (.49f, .43f, .92f, 28, .34f, .39f, .78f);
            r.digitalLayer (3, 0, 18);
            r.mod (0, 8, 1.15f, 36, 1);
            break;
        case 6:
            r.motor (0, 3, -12, 480, 880, 21, .11f);
            r.motor (1, 0, 7, 920, 1700, 32, 0);
            r.body (.25f, .59f, .08f, 8, .94f, .72f, .33f);
            r.digitalLayer (3, 0, 30, 4);
            r.envelope (1250, 2300, 92, 4200);
            break;
        case 7:
            r.motor (0, 0, -.05f, 380, 2200, 24, .12f);
            r.motor (1, 0, 12.04f, 610, 2500, 35, .17f);
            r.body (.23f, .35f, .06f, 14, 1, .64f, .22f);
            r.digitalLayer (3, 7, 21);
            r.mod (0, panTarget, .23f, 96);
            r.mod (2, widthTarget, .06f, 38, 1);
            break;
        case 8:
            r.motor (0, 3, 0, 285, 1500, 44, .24f);
            r.motor (1, 3, -12, 520, 940, 25, .35f);
            r.body (.68f, 1, .12f, 25, .86f, .86f, .51f);
            r.digitalLayer (0, 0, 12, 8);
            r.mod (1, 18, .18f, 22);
            break;
        case 9:
            r.motor (0, 1, 0, 170, 1850, 16, .16f);
            r.motor (1, 1, .08f, 280, 2550, 27, .09f);
            r.body (.31f, .22f, .18f, 4, .83f, .49f, .28f);
            r.envelope (335, 950, 71, 1950);
            r.digitalLayer (3, -12, 23, 3);
            r.layer (0, filterA, 470);
            r.mod (0, panTarget, .19f, 37);
            break;
        case 10:
            r.motor (0, 0, 0, 730, 930, 31, .05f);
            r.motor (1, 2, 12, 1180, 640, 46, .08f);
            r.body (.19f, .47f, .05f, 6, .95f, .78f, .18f);
            r.envelope (1780, 2100, 74, 4850);
            r.layer (0, brake, 5000);
            r.layer (1, brake, 5000);
            r.digitalLayer (0, 7, 19);
            break;
        case 11:
            r.motor (0, 0, -24, 490, 320, 33, .34f);
            r.motor (1, 3, -12, 780, 430, 40, .23f);
            r.body (.45f, .75f, .16f, 31, .7f, .68f, .57f);
            r.digitalLayer (0, -12, 20, 6);
            r.mod (0, panTarget, .05f, 45);
            r.mod (2, 7, .32f, 21);
            break;
        case 12:
            r.motor (0, 3, 0, 190, 3200, 46, .52f);
            r.motor (1, 2, 12, 315, 2300, 51, -.32f);
            r.body (.8f, .35f, .41f, 50, .86f, .58f, .64f);
            r.mod (0, 1, 3.4f, 53);
            r.mod (1, 6, 3.4f, 48);
            break;
        case 13:
            r.motor (0, 3, 0, 26, 5100, 36, -.91f);
            r.motor (1, 3, 7, 64, 2800, 53, .62f);
            r.body (1, .68f, .55f, 64, .78f, .73f, .81f);
            r.layer (1, mode, 1);
            r.mod (0, 8, 2.3f, 22);
            break;
        case 14:
            r.motor (0, 1, 0, 80, 1600, 29, .36f);
            r.motor (1, 3, -.05f, 126, 2100, 34, .27f);
            r.body (.53f, .33f, .26f, 27, .72f, .36f, .48f);
            r.layer (0, filterA, 135);
            r.envelope (60, 475, 69, 360);
            r.digitalLayer (1, -12, 20);
            break;
        case 15:
            r.motor (0, 0, 12, 38, 3600, 12, .16f);
            r.motor (1, 3, 0, 73, 3100, 39, .57f);
            r.body (.74f, .26f, .35f, 94, .94f, .54f, .55f);
            r.layer (0, level, 31);
            r.mod (0, 18, 4.8f, 25, 1);
            break;
        case 16:
            r.motor (0, 3, 0, 95, 2700, 49, -.48f);
            r.motor (1, 1, 12, 195, 1550, 61, .4f);
            r.body (.95f, .74f, .62f, 46, 1, .81f, .68f);
            r.layer (0, driftAmount, 200);
            r.mod (0, 1, 7.5f, 24, 4);
            r.mod (1, 8, 3.75f, 38, 4);
            break;
        case 17:
            r.motor (0, 3, 0, 63, 3350, 32, .83f);
            r.motor (1, 0, -12, 108, 1780, 27, .44f);
            r.body (.57f, .39f, .32f, 34, .65f, .32f, .61f);
            r.mod (0, 1, 5.35f, 9);
            r.mod (1, 6, 5.35f, 9);
            break;
        case 18:
            r.motor (0, 3, 0, 14, 2700, 37, .37f);
            r.motor (1, 2, -12, 27, 1320, 32, .28f);
            r.body (.66f, .42f, .78f, 21, .84f, .43f, .58f);
            r.rhythm (0, 3, 2, 57, "11211134", 0x10);
            break;
        case 19:
            r.motor (0, 1, 0, 10, 3450, 42, .27f);
            r.motor (1, 0, 7, 22, 2450, 24, .15f);
            r.body (.32f, .24f, .38f, 14, .91f, .19f, .34f);
            r.rhythm (2, 6, 2, 68, "11120112", 0);
            r.mod (0, 3, .48f, 25);
            break;
        case 20:
            r.motor (0, 2, 0, 30, 2100, 31, .18f);
            r.motor (1, 3, 12, 48, 3500, 29, .23f);
            r.body (.46f, .34f, .42f, 16, 1, .28f, .37f);
            r.rhythm (1, 5, 2, 58, "12110131", 0x04);
            for (int i = 0; i < 8; ++i) r.set (panSpecs[i].id, i % 2 ? .9f : -.9f);
            r.mod (0, panTarget, .25f, 20);
            break;
        case 21:
            r.motor (0, 3, -12, 5, 1040, 53, -.62f);
            r.motor (1, 1, 0, 11, 2300, 38, .78f);
            r.body (.84f, .36f, 1, 43, .57f, .24f, .77f);
            r.rhythm (4, 6, 1, 46, "10121014", 0, { 0, 0, 0, 12, 0, 0, -5, 7 });
            r.digitalLayer (0, -12, 38);
            break;
        case 22:
            r.motor (0, 2, 0, 38, 1260, 65, .22f);
            r.motor (1, 3, -12, 65, 860, 42, .35f);
            r.body (.58f, .65f, .76f, 24, .83f, .63f, .49f);
            r.rhythm (4, 4, 1, 64, "13102111", 0x20, { 0, 7, 3, 0, 10, 5, 5, -2 });
            r.digitalLayer (3, 0, 18, 26);
            r.layer (digital, mode, 1);
            break;
        case 23:
            r.motor (0, 1, 0, 18, 2900, 40, .36f);
            r.motor (1, 3, 7, 33, 3600, 47, -.33f);
            r.body (.76f, .58f, .48f, 35, 1, .46f, .53f);
            r.rhythm (4, 3, 2, 53, "31241021", 0, { 0, 12, 3, 7, -5, 0, 10, 5 });
            r.mod (0, panTarget, .63f, 78);
            r.mod (1, 8, 1.5f, 32, 1);
            break;
    }
}
}

FactoryPresets::FactoryPresets (juce::AudioProcessorValueTreeState& state)
{
    const auto defaults = state.copyState();
    for (auto entry : defaults)
        parameters.push_back (state.getParameter (entry.getProperty ("id").toString()));

    // Expand every recipe over the complete APVTS default tree exactly once.
    // Cache values in that same order so host program changes need no XML,
    // string lookup or ValueTree replacement on the audio thread.
    for (int i = 0; i < size; ++i)
    {
        auto& program = programs[i];
        program.snapshot = defaults.createCopy();
        design ({ program.snapshot }, i);
        for (auto entry : program.snapshot)
        {
            const auto* param = parameters[program.normalised.size()];
            const float v = float (entry.getProperty ("value"));
            jassert (param->getNormalisableRange().getRange().contains (v) || v == param->getNormalisableRange().end);
            program.normalised.push_back (param->convertTo0to1 (v));
        }
    }
}

void FactoryPresets::recall (int index) const
{
    const auto& values = programs[index].normalised;
    for (size_t j = 0; j < parameters.size(); ++j)
        if (parameters[j]->getValue() != values[j])
            parameters[j]->setValueNotifyingHost (values[j]);
}

bool FactoryPresets::modified (int index) const
{
    const auto& values = programs[index].normalised;
    for (size_t j = 0; j < parameters.size(); ++j)
        if (std::abs (parameters[j]->getValue() - values[j]) > .00001f) return true;
    return false;
}

juce::String FactoryPresets::name (int index) const
{
    if (! juce::isPositiveAndBelow (index, size)) return {};
    const juce::ScopedLock lock (namesLock);
    return aliases[index].isEmpty() ? juce::String (titles[index]) : aliases[index];
}

void FactoryPresets::rename (int index, const juce::String& text)
{
    const juce::ScopedLock lock (namesLock);
    aliases[index] = text.trim().substring (0, 100);
}

void FactoryPresets::saveNames (juce::ValueTree& tree) const
{
    const juce::ScopedLock lock (namesLock);
    for (int i = 0; i < size; ++i)
    {
        const juce::Identifier key ("alias" + juce::String (i));
        if (aliases[i].isEmpty()) tree.removeProperty (key, nullptr);
        else tree.setProperty (key, aliases[i], nullptr);
    }
}

void FactoryPresets::restoreNames (const juce::ValueTree& tree)
{
    const juce::ScopedLock lock (namesLock);
    for (int i = 0; i < size; ++i)
        aliases[i] = tree.getProperty (juce::Identifier ("alias" + juce::String (i))).toString();
}
}
