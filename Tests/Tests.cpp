#include "Processor.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace motor;

void check (bool ok, const char* what)
{
    if (! ok) throw std::runtime_error (what);
}

double advance (Engine& e, int samples)
{
    double energy = 0;
    while (samples-- > 0)
    {
        const auto frame = e.next();
        const float sample = frame.mono();
        check (std::isfinite (sample) && std::abs (sample) <= 1, "Invalid output sample");
        energy += sample * sample;
    }
    return energy;
}

void mechanics()
{
    for (int rate : { 44100, 48000, 96000 })
    {
        Patch p;
        p.banks[0][accel] = 100;
        p.banks[0][brake] = 400;
        Engine e;
        e.prepare (float (rate), p);
        e.noteOn (1, 69, 1);
        advance (e, rate / 20);
        check (std::abs (e.frequency (0, 0) - 396) < 1, "Spin-up rate");
        advance (e, rate);
        check (std::abs (e.frequency (1, 0) - 220) < 1, "Independent tuning");
        e.pedal (1, true);
        e.noteOff (1, 69);
        advance (e, rate / 10);
        check (std::abs (e.frequency (0, 0) - 440) < 1, "Sustain pedal");
        e.pedal (1, false);
        advance (e, rate / 5);
        check (std::abs (e.frequency (0, 0) - 44) < 1, "Brake rate");
        advance (e, rate);
        check (advance (e, 500) < 1e-10, "Release tail");
        for (int j = 0; j < 4; ++j) e.noteOn (1, 69 + j, 1);
        advance (e, rate / 2);
        for (int i = 0; i < 2; ++i)
            for (int j = 0; j < 4; ++j)
                check (e.frequency (i, j) > 210, "Inactive motor in chord");
        e.noteOn (1, 57, 1);
        advance (e, rate / 5);
        check (std::abs (e.frequency (0, 0) - 242) < 1, "Steal preserves downward inertia");
        e.allOff (1, true);
        check (advance (e, 100) == 0, "All sound off");
    }
}

double response (int type, float testHz)
{
    Filter f;
    double energy = 0;
    for (int n = 0; n < 48000; ++n)
    {
        float sample = f.process (std::sin (6.283185307179586f * n * testHz / 48000.f),
                                  1000.f / 48000, 0, type);
        if (n >= 24000) energy += sample * sample;
    }
    return std::sqrt (energy / 12000);
}

void sound()
{
    check (response (0, 4000) < .005 && response (0, 100) > .99, "24 dB low-pass");
    check (response (1, 1000) > .99 && response (1, 100) < .16, "Band-pass");
    check (response (2, 100) < .011 && response (2, 8000) > .99, "High-pass");
    for (float hz : { 100.f, 1000.f, 8000.f })
        check (std::abs (response (3, hz) - 1) < .001, "All-pass gain");

    for (int shape = 0; shape < 4; ++shape)
        for (int filter = 0; filter < 4; ++filter)
        {
            Patch p;
            for (auto& b : p.banks)
            {
                b[wave] = float (shape);
                b[mode] = float (filter);
                b[drive] = 30;
                b[resonance] = 100;
                b[cutoff] = 20000;
                b[depth] = -6;
            }
            Engine e;
            e.prepare (44100, p);
            for (int note : { 21, 48, 91, 120 }) e.noteOn (1, note, .9f);
            check (advance (e, 22050) > 1, "Silent waveform or filter");
        }

    Patch patch;
    patch.banks[0][level] = 0;
    Engine dry, wet;
    dry.prepare (48000, patch);
    patch.cross = 100;
    wet.prepare (48000, patch);
    for (auto* e : { &dry, &wet }) e->noteOn (1, 60, 1);
    double difference = 0;
    for (int i = 0; i < 24000; ++i) difference += std::abs (dry.next().right - wet.next().right);
    check (difference > 20, "Voice 1 pre-fader AM");
}

void routingAndDigital()
{
    for (int layer = 0; layer < 3; ++layer)
    {
        Patch p;
        for (auto& bank : p.banks) bank[level] = 0;
        p.banks[layer][level] = 80;
        Engine e;
        e.prepare (48000, p);
        e.noteOn (1, 69, 1);
        double left = 0, right = 0;
        for (int n = 0; n < 12000; ++n)
        {
            const auto frame = e.next();
            left += std::abs (frame.left);
            right += std::abs (frame.right);
            if (layer == digital) check (frame.left == frame.right, "DCO must be centred");
        }
        check (layer == 1 ? left == 0 : left > 10, "Left isolation");
        check (layer == 0 ? right == 0 : right > 10, "Right isolation");
    }

    Patch p;
    p.banks[0][level] = p.banks[1][level] = 0;
    Engine e;
    e.prepare (48000, p);
    for (int i = 0; i < 4; ++i) e.noteOn (2, 57 + 3 * i, .8f);
    e.next();
    for (int i = 0; i < 4; ++i)
        check (std::abs (e.dcoHz (i) - 220 * std::exp2 (i / 4.f)) < .01f, "DCO pitch without inertia");
    e.noteOn (2, 69, 1);
    e.bend (2, 0);
    e.pedal (2, true);
    e.noteOff (2, 69);
    advance (e, 16000);
    check (std::abs (e.dcoHz (0) - 392) < .1f, "DCO steal, bend and sustain");
    e.pedal (2, false);
    advance (e, 16000);
    check (e.dcoHz (0) == 0 && e.dcoHz (1) > 0, "DCO release");

    auto difference = [] (const Patch& one, const Patch& two)
    {
        Engine a, b;
        a.prepare (48000, one);
        b.prepare (48000, two);
        a.noteOn (1, 60, 1);
        b.noteOn (1, 60, 1);
        double sum = 0;
        for (int n = 0; n < 12000; ++n) sum += std::abs (a.next().left - b.next().left);
        return sum;
    };
    auto test = p;
    test.banks[digital][noise] = 100;
    check (difference (p, test) > 10, "Noise mix");
    test = p;
    test.banks[digital][fold] = 95;
    check (difference (p, test) > 10, "Waveshaping");
    test = p;
    test.banks[0][cutoff] = test.banks[1][cutoff] = 80;
    check (difference (p, test) == 0, "Independent DCO filter");
    p.banks[digital][cutoff] = 400;
    p.banks[digital][depth] = 0;
    for (int j = 1; j <= 3; ++j)
    {
        test = p;
        test.banks[digital][mode] = float (j);
        check (difference (p, test) > 1, "DCO filter selection");
    }
    for (int j = 0; j < 3; ++j)
    {
        test = p;
        test.lfos[j] = { 0, 5, 85, 12 };
        check (difference (p, test) > 10, "Assignable DCO level modulation");
        test.lfos[(j + 1) % 3] = { 0, 5, -85, 12 };
        check (difference (p, test) == 0, "Opposite depths cancel on shared destination");
    }
    test = p;
    test.lfos[0] = { 3, 1, 50, 11 };
    e.prepare (48000, test);
    e.noteOn (1, 69, 1);
    advance (e, 4800);
    check (std::abs (e.dcoHz (0) - 466.164f) < .1f, "DCO pitch modulation");
    test.lfos[0][destination] = 0;
    e.setPatch (test);
    advance (e, 4800);
    check (std::abs (e.dcoHz (0) - 440) < .01f, "Removing modulation restores base pitch");
    for (int j = 0; j < 5; ++j)
    {
        Lfo lfo;
        float lo = 2, hi = -2;
        for (int n = 0; n < 48000; ++n)
        {
            const float v = lfo.tick ({ float (j), 10, 100, 1 }, 48000);
            lo = std::min (v, lo);
            hi = std::max (v, hi);
        }
        check (lo >= -1 && hi <= 1 && hi - lo > .5f, "LFO waveform range");
    }
}

void set (Processor& p, const juce::String& id, float value)
{
    auto* parameter = p.state.getParameter (id);
    check (parameter != nullptr, "Missing parameter");
    parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
}

void stateAndMono()
{
    Processor p, mono;
    check (p.getParameters().size() == 69, "Host parameter count");
    juce::AudioBuffer<float> stereo (2, 512), single (1, 512);
    juce::MidiBuffer events;
    auto buses = mono.getBusesLayout();
    buses.outputBuses.set (0, juce::AudioChannelSet::mono());
    check (mono.setBusesLayout (buses), "Mono output layout");
    p.prepareToPlay (48000, 512);
    mono.prepareToPlay (48000, 512);
    events.addEvent (juce::MidiMessage::noteOn (1, 67, 1.f), 0);
    p.processBlock (stereo, events);
    events.addEvent (juce::MidiMessage::noteOn (1, 67, 1.f), 0);
    mono.processBlock (single, events);
    for (int i = 0; i < 512; ++i)
        check (single.getSample (0, i) == .5f * (stereo.getSample (0, i) + stereo.getSample (1, i)),
               "Mono fold-down");

    set (p, "lfo3_target", 13);
    set (p, "lfo3_amount", -67);
    set (p, "dco_noise", 38);
    set (p, "v1_cutoff", 730);
    juce::MemoryBlock saved, legacy;
    p.getStateInformation (saved);
    auto xml = juce::AudioProcessor::getXmlFromBinary (saved.getData(), int (saved.getSize()));
    auto tree = juce::ValueTree::fromXml (*xml);
    for (int i = tree.getNumChildren(); --i >= 0;)
    {
        const auto id = tree.getChild (i).getProperty ("id").toString();
        if (id.startsWith ("dco_") || id.startsWith ("lfo") || id == "routing")
            tree.removeChild (i, nullptr);
    }
    check (tree.getNumChildren() == 38, "Phase 1 state shape");
    juce::AudioProcessor::copyXmlToBinary (*tree.createXml(), legacy);
    p.setStateInformation (legacy.getData(), int (legacy.getSize()));
    auto value = [&] (const char* id) { return p.state.getRawParameterValue (id)->load(); };
    check (value ("v1_cutoff") == 730 && value ("routing") == 0 && value ("dco_level") == 0
           && value ("lfo3_target") == 0, "Legacy state migration");
    p.reset();
    events.addEvent (juce::MidiMessage::noteOn (1, 60, 1.f), 0);
    p.processBlock (stereo, events);
    for (int i = 0; i < 512; ++i)
        check (stereo.getSample (0, i) == stereo.getSample (1, i), "Legacy mixed routing");
    p.setStateInformation (saved.getData(), int (saved.getSize()));
    check (value ("lfo3_target") == 13 && value ("lfo3_amount") == -67
           && value ("dco_noise") == 38 && value ("routing") == 1, "Digital state recall");
}

void processorTest (const char* screenshot, const char* second)
{
    Processor p;
    p.prepareToPlay (48000, 512);
    juce::AudioBuffer<float> out (2, 512);
    juce::MidiBuffer events;
    events.addEvent (juce::MidiMessage::noteOn (1, 60, 1.f), 127);
    p.processBlock (out, events);
    check (events.isEmpty() && out.getMagnitude (0, 127) == 0
           && out.getMagnitude (128, 384) > .001f, "Sample-accurate MIDI");
    bool different = false;
    for (int i = 0; i < 512; ++i)
        different |= out.getSample (0, i) != out.getSample (1, i);
    check (different, "Stereo bus");
    auto* param = p.state.getParameter ("v2_cutoff");
    param->setValueNotifyingHost (param->convertTo0to1 (841));
    juce::MemoryBlock data;
    p.getStateInformation (data);
    param->setValueNotifyingHost (1);
    p.setStateInformation (data.getData(), int (data.getSize()));
    check (p.state.getRawParameterValue ("v2_cutoff")->load() == 841, "State recovery");
    for (int n : { 64, 67, 71 }) events.addEvent (juce::MidiMessage::noteOn (1, n, .9f), 0);
    for (int i = 0; i < 220; ++i) p.processBlock (out, events);
    for (int i = 0; i < 3; ++i)
    {
        const auto history = p.lfoHistory (i);
        const auto range = std::minmax_element (history.begin(), history.end());
        check (*range.second - *range.first > 1.8f, "LFO history");
    }
    for (int i = 0; i < 8; ++i) check (p.motorHz (i) > 100, "Rotor data");

    if (screenshot != nullptr)
    {
        std::unique_ptr<juce::AudioProcessorEditor> ui (p.createEditor());
        auto capture = [&] (const char* path)
        {
            auto image = ui->createComponentSnapshot (ui->getLocalBounds());
            auto stream = juce::File::getCurrentWorkingDirectory().getChildFile (path).createOutputStream();
            check (stream && stream->setPosition (0) && stream->truncate().wasOk()
                   && juce::PNGImageFormat().writeImageToStream (image, *stream), "Editor snapshot");
        };
        capture (screenshot);
        if (second != nullptr)
        {
            auto* panel = ui->getChildComponent (0);
            for (int n = 0; n < ui->getNumChildComponents(); ++n)
                if (ui->getChildComponent (n)->findChildWithID ("digitalPage") != nullptr)
                    panel = ui->getChildComponent (n);
            auto* tab = dynamic_cast<juce::Button*> (panel->findChildWithID ("digitalPage"));
            check (tab != nullptr, "Digital page tab");
            tab->onClick();
            capture (second);
        }
    }
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    try
    {
        mechanics();
        sound();
        routingAndDigital();
        stateAndMono();
        processorTest (argc > 1 ? argv[1] : nullptr, argc > 2 ? argv[2] : nullptr);
        std::cout << "MotorSynthClone checks passed.\n";
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
