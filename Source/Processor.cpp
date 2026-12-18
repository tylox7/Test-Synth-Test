#include "Processor.h"
#include "Editor.h"

namespace motor
{
juce::String paramID (int layer, int parameter)
{
    return juce::String (layer == 0 ? "v1_" : "v2_") + specs[parameter].id;
}

juce::String displayValue (const Spec& spec, float v)
{
    const juce::String unit (spec.unit);
    if (unit == "Hz" && v >= 1000) return juce::String (v * .001f, 2) + " kHz";
    if (unit == "ms" && v >= 1000) return juce::String (v * .001f, 2) + " s";
    const int digits = unit == "st" ? 2 : (unit == "oct" || unit == "dB" ? 1 : 0);
    return juce::String (v, digits) + (unit == "%" ? "" : " ") + unit;
}

juce::AudioProcessorValueTreeState::ParameterLayout Processor::layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout result;
    auto add = [&] (juce::String id, juce::String name, Spec spec, float initial)
    {
        const juce::String unit (spec.unit);
        const float interval = unit == "st" || unit == "oct" ? .01f : unit == "dB" ? .1f : 1.f;
        juce::NormalisableRange<float> range (spec.low, spec.high, interval);
        range.setSkewForCentre (spec.centre);
        auto attr = juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([spec] (float v, int) { return displayValue (spec, v); })
            .withValueFromStringFunction ([unit] (const juce::String& input)
            {
                auto s = input.trim().toLowerCase();
                const bool kilo = (unit == "Hz" && s.contains ("k"))
                               || (unit == "ms" && s.endsWith ("s") && ! s.endsWith ("ms"));
                return s.getFloatValue() * (kilo ? 1000.f : 1.f);
            });
        result.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 },
                                                                name, range, initial, attr));
    };

    const Patch patch;
    for (int i = 0; i < 2; ++i)
        for (int j = 0; j < count; ++j)
        {
            const auto& spec = specs[j];
            const auto id = paramID (i, j);
            const auto name = juce::String (i == 0 ? "V1 " : "V2 ") + spec.name;
            if (j == wave || j == mode)
            {
                auto labels = j == wave ? juce::StringArray { "Sine", "Saw", "Square", "M" }
                                        : juce::StringArray { "LP 24", "BP 12", "HP 12", "AP 12" };
                result.add (std::make_unique<juce::AudioParameterChoice> (
                    juce::ParameterID { id, 1 }, name, labels, int (patch.banks[i][j])));
            }
            else add (id, name, spec, patch.banks[i][j]);
        }
    for (auto spec : { crossSpec, masterSpec })
        add (spec.id, spec.name, spec, spec.initial);
    return result;
}

Processor::Processor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "MotorSynthClone", layout())
{
    for (int i = 0; i < 2; ++i)
        for (int j = 0; j < count; ++j)
            values[i][j] = state.getRawParameterValue (paramID (i, j));
    crossValue = state.getRawParameterValue (crossSpec.id);
    masterValue = state.getRawParameterValue (masterSpec.id);
    reset();
}

Patch Processor::readPatch() const
{
    Patch p;
    for (int i = 0; i < 2; ++i)
        for (int j = 0; j < count; ++j)
            p.banks[i][j] = values[i][j]->load();
    p.cross = crossValue->load();
    p.master = masterValue->load();
    return p;
}

bool Processor::isBusesLayoutSupported (const BusesLayout& buses) const
{
    auto set = buses.getMainOutputChannelSet();
    return buses.getMainInputChannelSet().isDisabled()
        && (set == juce::AudioChannelSet::mono() || set == juce::AudioChannelSet::stereo());
}

void Processor::prepareToPlay (double sampleRate, int)
{
    rate = float (sampleRate);
    reset();
}

void Processor::reset()
{
    engine.prepare (rate, readPatch());
    for (auto& s : speeds) s.store (0);
}

void Processor::handle (const juce::MidiMessage& m)
{
    const int channel = m.getChannel();
    if (m.isNoteOn()) engine.noteOn (channel, m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff()) engine.noteOff (channel, m.getNoteNumber());
    else if (m.isPitchWheel()) engine.bend (channel, m.getPitchWheelValue());
    else if (m.isControllerOfType (64)) engine.pedal (channel, m.getControllerValue() >= 64);
    else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allOff (channel, m.isAllSoundOff());
}

void Processor::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    engine.setPatch (readPatch());
    const int size = audio.getNumSamples();
    auto* output = audio.getWritePointer (0);
    int cursor = 0;
    auto renderTo = [&] (int end)
    {
        while (cursor < end) output[cursor++] = engine.next();
    };
    for (const auto event : midi)
    {
        renderTo (juce::jlimit (0, size, event.samplePosition));
        if (event.numBytes <= 3) handle (event.getMessage());
    }
    renderTo (size);
    midi.clear();
    if (audio.getNumChannels() == 2) audio.copyFrom (1, 0, audio, 0, 0, size);
    for (int i = 0; i < 8; ++i)
        speeds[i].store (engine.frequency (i / 4, i % 4), std::memory_order_relaxed);
}

void Processor::getStateInformation (juce::MemoryBlock& destination)
{
    if (auto xml = state.copyState().createXml()) copyXmlToBinary (*xml, destination);
}

void Processor::setStateInformation (const void* data, int bytes)
{
    if (auto xml = getXmlFromBinary (data, bytes))
        if (xml->hasTagName (state.state.getType()))
            state.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new motor::Processor(); }
