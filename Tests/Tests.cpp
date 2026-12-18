#include "Processor.h"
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
        const float sample = e.next();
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
    for (int i = 0; i < 24000; ++i) difference += std::abs (dry.next() - wet.next());
    check (difference > 20, "Voice 1 pre-fader AM");
}

void processorTest (const char* screenshot)
{
    Processor p;
    p.prepareToPlay (48000, 512);
    juce::AudioBuffer<float> out (2, 512);
    juce::MidiBuffer events;
    events.addEvent (juce::MidiMessage::noteOn (1, 60, 1.f), 127);
    p.processBlock (out, events);
    check (events.isEmpty() && out.getMagnitude (0, 127) == 0
           && out.getMagnitude (128, 384) > .001f, "Sample-accurate MIDI");
    for (int i = 0; i < 512; ++i)
        check (out.getSample (0, i) == out.getSample (1, i), "Stereo bus");
    auto* param = p.state.getParameter ("v2_cutoff");
    param->setValueNotifyingHost (param->convertTo0to1 (841));
    juce::MemoryBlock data;
    p.getStateInformation (data);
    param->setValueNotifyingHost (1);
    p.setStateInformation (data.getData(), int (data.getSize()));
    check (p.state.getRawParameterValue ("v2_cutoff")->load() == 841, "State recovery");
    for (int n : { 64, 67, 71 }) events.addEvent (juce::MidiMessage::noteOn (1, n, .9f), 0);
    for (int i = 0; i < 50; ++i) p.processBlock (out, events);
    for (int i = 0; i < 8; ++i) check (p.motorHz (i) > 100, "Rotor data");

    if (screenshot != nullptr)
    {
        std::unique_ptr<juce::AudioProcessorEditor> ui (p.createEditor());
        auto image = ui->createComponentSnapshot (ui->getLocalBounds());
        auto stream = juce::File::getCurrentWorkingDirectory().getChildFile (screenshot).createOutputStream();
        check (stream && stream->setPosition (0) && stream->truncate().wasOk()
               && juce::PNGImageFormat().writeImageToStream (image, *stream), "Editor snapshot");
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
        processorTest (argc > 1 ? argv[1] : nullptr);
        std::cout << "MotorSynthClone checks passed.\n";
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
