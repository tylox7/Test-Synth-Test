#include "Processor.h"
#include "Editor.h"

namespace motor
{
juce::String paramID (int layer, int parameter)
{
    return juce::String (layer == digital ? "dco_" : layer == 0 ? "v1_" : "v2_") + specs[parameter].id;
}

juce::String lfoID (int index, int parameter)
{
    constexpr const char* suffix[] { "shape", "rate", "amount", "target" };
    return "lfo" + juce::String (index + 1) + "_" + suffix[parameter];
}

juce::String displayValue (const Spec& spec, float v)
{
    const juce::String unit (spec.unit);
    if (unit == "pan")
        return std::abs (v) < .0005f ? "C" : juce::String (v < 0 ? "L " : "R ") + juce::String (std::abs (v) * 100, 1) + "%";
    if (unit == "%" && spec.high == 1) return juce::String (v * 100, 1) + "%";
    if (unit == "Hz" && spec.low < 1) return juce::String (v, 2) + " Hz";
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
        const bool fraction = unit == "%" && spec.high == 1;
        const bool fine = unit == "st" || unit == "oct" || (unit == "Hz" && spec.low < 1);
        const float interval = (fraction || unit == "pan") ? 0.f : fine ? .01f : unit == "dB" ? .1f : 1.f;
        juce::NormalisableRange<float> range (spec.low, spec.high, interval);
        range.setSkewForCentre (spec.centre);
        auto attr = juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([spec] (float v, int) { return displayValue (spec, v); })
            .withValueFromStringFunction ([unit, fraction] (const juce::String& input)
            {
                auto s = input.trim().toLowerCase();
                if (unit == "pan")
                {
                    const float percent = s.retainCharacters ("0123456789.-").getFloatValue();
                    return .01f * (s.contains ("l") ? -std::abs (percent) : percent);
                }
                if (fraction) return s.getFloatValue() * .01f;
                const bool kilo = (unit == "Hz" && s.contains ("k"))
                               || (unit == "ms" && s.endsWith ("s") && ! s.endsWith ("ms"));
                return s.getFloatValue() * (kilo ? 1000.f : 1.f);
            });
        result.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 },
                                                                name, range, initial, attr));
    };

    const Patch patch;
    auto addLayer = [&] (int i)
    {
        for (int j = 0; j < count; ++j)
        {
            if (! usesParameter (i, j) || j >= detune) continue;
            const auto& spec = specs[j];
            const auto id = paramID (i, j);
            const auto name = juce::String (i == digital ? "DCO " : i == 0 ? "V1 " : "V2 ") + spec.name;
            if (j == wave || j == mode)
            {
                auto labels = j == wave ? juce::StringArray { "Sine", "Saw", "Square", i == digital ? "Triangle" : "M" }
                                        : juce::StringArray { "LP 24", "BP 12", "HP 12", "AP 12" };
                result.add (std::make_unique<juce::AudioParameterChoice> (
                    juce::ParameterID { id, 1 }, name, labels, int (patch.banks[i][j])));
            }
            else add (id, name, spec, patch.banks[i][j]);
        }
    };
    // Keep all Phase 1 parameter IDs and indices in their original order.
    addLayer (0);
    addLayer (1);
    for (auto spec : { crossSpec, masterSpec })
        add (spec.id, spec.name, spec, spec.initial);
    addLayer (digital);
    result.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "routing", 1 }, "Motor routing", juce::StringArray { "Stereo", "Split L / R" }, 0));
    juce::StringArray names;
    for (const auto& t : targets) names.add (t.name);
    for (int i = 0; i < 3; ++i)
    {
        const auto prefix = "LFO " + juce::String (i + 1) + " ";
        const auto& settings = patch.lfos[i];
        result.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { lfoID (i, shape), 1 }, prefix + "Shape",
            juce::StringArray { "Sine", "Triangle", "Saw", "Square", "Sample & hold" }, int (settings[shape])));
        add (lfoID (i, speedHz), prefix + "Rate", rateSpec, settings[speedHz]);
        add (lfoID (i, amount), prefix + "Depth", amountSpec, settings[amount]);
        result.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { lfoID (i, destination), 1 }, prefix + "Target", names, 0));
    }
    // Append the new controls so existing automation indices stay unchanged.
    result.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "voiceMode", 1 }, "Voice mode", juce::StringArray { "Poly", "Unison" }, 0));
    for (int i = 0; i < 2; ++i)
        for (auto j : { detune, driftAmount })
            add (paramID (i, j), juce::String (i == 0 ? "V1 " : "V2 ") + specs[j].name,
                 specs[j], patch.banks[i][j]);
    for (auto spec : { crosstalkSpec, chassisSpec, distortionSpecs[0], distortionSpecs[1] })
        add (spec.id, spec.name, spec, spec.initial);
    for (auto spec : panSpecs)
        add (spec.id, spec.name, spec, spec.initial);
    add (widthSpec.id, widthSpec.name, widthSpec, widthSpec.initial);
    auto choice = [&] (juce::String id, juce::String name, juce::StringArray labels, int initial = 0)
    {
        result.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { id, 1 }, name, labels, initial));
    };
    for (int i = 0; i < 2; ++i)
        choice (circuitID[i], "V" + juce::String (i + 1) + " Dist Type", { "Tube", "Fuzz" });
    choice ("arpOn", "Arp / Seq", { "Off", "On" });
    choice ("arpMode", "Arp Mode", { "Up", "Down", "Up/Down", "Random", "8-Step Seq" });
    choice ("arpRate", "Arp Rate", { "1/4", "1/4 D", "1/4 T", "1/8", "1/8 D", "1/8 T",
                                     "1/16", "1/16 D", "1/16 T", "1/32", "1/32 D", "1/32 T" }, 6);
    choice ("arpOctaves", "Arp Octaves", { "1", "2", "3" });
    add (gateSpec.id, gateSpec.name, gateSpec, gateSpec.initial);
    add (tempoSpec.id, tempoSpec.name, tempoSpec, tempoSpec.initial);
    juce::StringArray pitches;
    for (int j = -12; j <= 12; ++j) pitches.add (juce::String (j > 0 ? "+" : "") + juce::String (j));
    constexpr int sequence[] { 0, 7, 12, 3, 10, 7, 5, 3 };
    for (int i = 0; i < 8; ++i)
    {
        const auto prefix = "Step " + juce::String (i + 1) + " ";
        choice (stepID (i, "Active"), prefix + "Active", { "Rest", "On" }, 1);
        choice (stepID (i, "Tie"), prefix + "Tie", { "Off", "On" });
        choice (stepID (i, "Ratchet"), prefix + "Ratchet", { "1x", "2x", "3x", "4x" });
        choice (stepID (i, "Pitch"), prefix + "Semitones", pitches, 12 + sequence[i]);
    }
    for (auto spec : { gritSpec, micSpec, ironSpec })
        add (spec.id, spec.name, spec, spec.initial);
    return result;
}

Processor::Processor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "MotorSynthClone", layout()), factory (state)
{
    defaults = state.copyState();
    for (int i = 0; i < 3; ++i)
    {
        for (int j = 0; j < count; ++j)
            if (usesParameter (i, j)) values[i][j] = state.getRawParameterValue (paramID (i, j));
        for (int j = 0; j < lfoCount; ++j)
            lfoValues[i][j] = state.getRawParameterValue (lfoID (i, j));
    }
    auto raw = [this] (const juce::String& id) { return state.getRawParameterValue (id); };
    for (int i = 0; i < 2; ++i) circuitValues[i] = raw (circuitID[i]);
    for (int i = 0; i < 8; ++i)
        stepValues[i] = { raw (stepID (i, "Active")), raw (stepID (i, "Tie")),
                          raw (stepID (i, "Ratchet")), raw (stepID (i, "Pitch")) };
    arpOn = raw ("arpOn");
    arpMode = raw ("arpMode");
    arpRate = raw ("arpRate");
    arpOctaves = raw ("arpOctaves");
    arpGate = raw (gateSpec.id);
    arpTempo = raw (tempoSpec.id);
    modeValue = state.getRawParameterValue ("voiceMode");
    gritValue = raw (gritSpec.id);
    micValue = raw (micSpec.id);
    ironValue = raw (ironSpec.id);
    widthValue = state.getRawParameterValue (widthSpec.id);
    for (int i = 0; i < 8; ++i) panValues[i] = state.getRawParameterValue (panSpecs[i].id);
    splitValue = state.getRawParameterValue ("routing");
    crossValue = state.getRawParameterValue (crossSpec.id);
    masterValue = state.getRawParameterValue (masterSpec.id);
    crosstalkValue = state.getRawParameterValue (crosstalkSpec.id);
    chassisValue = state.getRawParameterValue (chassisSpec.id);
    for (int i = 0; i < 2; ++i)
        distortionValues[i] = state.getRawParameterValue (distortionSpecs[i].id);
    factory.recall (0);
    reset();
}

void Processor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPrograms())) return;
    programRevision.fetch_add (1);
    factory.recall (index);
    program.store (index);
    programRevision.fetch_add (1);
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

void Processor::changeProgramName (int index, const juce::String& newName)
{
    if (! juce::isPositiveAndBelow (index, getNumPrograms())) return;
    factory.rename (index, newName);
    updateHostDisplay (ChangeDetails().withProgramChanged (true).withNonParameterStateChanged (true));
}

Patch Processor::readPatch() const
{
    Patch p;
    for (int i = 0; i < 3; ++i)
    {
        for (int j = 0; j < count; ++j)
            if (values[i][j] != nullptr) p.banks[i][j] = values[i][j]->load();
        for (int j = 0; j < lfoCount; ++j)
            p.lfos[i][j] = lfoValues[i][j]->load();
    }
    for (int i = 0; i < 2; ++i) p.fuzz[i] = circuitValues[i]->load() > .5f;
    p.unison = modeValue->load() >= .5f;
    p.opticalGrit = gritValue->load();
    p.microphonics = micValue->load();
    p.ironHysteresis = ironValue->load();
    p.motorStereoWidth = widthValue->load();
    for (int i = 0; i < 8; ++i) p.motorPan[i] = panValues[i]->load();
    p.split = splitValue->load();
    p.cross = crossValue->load();
    p.master = masterValue->load();
    p.crosstalkAmount = crosstalkValue->load();
    p.chassisResonance = chassisValue->load();
    for (int i = 0; i < 2; ++i) p.distortion[i] = distortionValues[i]->load();
    return p;
}

Pattern Processor::readPattern() const
{
    Pattern p;
    p.enabled = arpOn->load() > .5f;
    p.mode = int (arpMode->load());
    p.division = int (arpRate->load());
    p.octaves = 1 + int (arpOctaves->load());
    p.gate = arpGate->load() / 100.f;
    p.tempo = arpTempo->load();
    for (int i = 0; i < 8; ++i)
    {
        const auto& s = stepValues[i];
        p.steps[i] = { s.active->load() > .5f, s.tie->load() > .5f,
                       int (s.ratchet->load()) + 1, int (s.pitch->load()) - 12 };
    }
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
    rate = std::isfinite (sampleRate) && sampleRate > 0 ? float (sampleRate) : 48000.f;
    reset();
}

void Processor::reset()
{
    engine.prepare (rate, readPatch());
    lastPattern = readPattern();
    sequencer = {};
    stepIndex.store (-1);
    bpm.store (0);
    for (auto& pan : positions) pan.store (0);
    for (auto& r : rotors) r.store (RotorState {});
    for (auto& s : digitalHz) s.store (0);
    for (auto& s : digitalAmp) s.store (0);
    for (auto& trace : history)
        for (auto& s : trace) s.store (0, std::memory_order_relaxed);
    historyHead.store (0);
    historyClock = 0;
}

Processor::Trace Processor::lfoHistory (int index) const
{
    Trace trace;
    const int first = historyHead.load (std::memory_order_acquire);
    for (int i = 0; i < historySize; ++i)
        trace[i] = history[index][(first + i) % historySize].load (std::memory_order_relaxed);
    return trace;
}

int Processor::readScope (ScopeHistory& buffer)
{
    const auto read = scopeFifo.read (scopeFifo.getNumReady());
    const int available = read.blockSize1 + read.blockSize2;
    const int count = juce::jmin (available, int (buffer.size()));
    if (count == 0) return 0;
    if (count < int (buffer.size()))
        std::move (buffer.begin() + count, buffer.end(), buffer.begin());
    int skip = available - count;
    auto out = buffer.end() - count;
    read.forEach ([&] (int index)
    {
        if (skip > 0) --skip;
        else *out++ = scopeData[index];
    });
    return count;
}

void Processor::handle (const juce::MidiMessage& m)
{
    const int channel = m.getChannel();
    if (m.isNoteOn()) sequencer.note (engine, channel, m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff()) sequencer.note (engine, channel, m.getNoteNumber(), 0);
    else if (m.isPitchWheel()) engine.bend (channel, m.getPitchWheelValue());
    else if (m.isControllerOfType (64)) sequencer.pedal (engine, channel, m.getControllerValue() >= 64);
    else if (m.isAllNotesOff() || m.isAllSoundOff()) sequencer.allOff (engine, channel, m.isAllSoundOff());
}

void Processor::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    // A UI recall may span a block boundary. Keep the preceding complete
    // patch for that block instead of mixing two partially loaded programs.
    const auto revision = programRevision.load();
    if ((revision & 1u) == 0)
    {
        const auto patch = readPatch();
        const auto pattern = readPattern();
        if (revision == programRevision.load())
        {
            engine.setPatch (patch);
            lastPattern = pattern;
        }
    }
    Transport transport;
    if (auto* playHead = getPlayHead())
        if (auto position = playHead->getPosition())
        {
            transport.playing = position->getIsPlaying();
            if (auto tempo = position->getBpm()) transport.bpm = *tempo;
            if (auto beat = position->getPpqPosition())
            {
                transport.hasPosition = std::isfinite (*beat);
                transport.ppq = *beat;
            }
        }
    bpm.store (float (transport.bpm), std::memory_order_relaxed);
    sequencer.begin (engine, lastPattern, rate, transport);
    const int size = audio.getNumSamples();
    // Hosts can flush events before activating the output bus. Preserve notes
    // and releases without touching channel storage or advancing the clock.
    if (size == 0 || audio.getNumChannels() == 0)
    {
        for (const auto event : midi)
            if (event.numBytes <= 3) handle (event.getMessage());
        midi.clear();
        return;
    }
    auto* left = audio.getWritePointer (0);
    auto* right = audio.getNumChannels() == 2 ? audio.getWritePointer (1) : nullptr;
    // Reserve once per block. A full monitor FIFO never stalls audio rendering.
    const auto write = scopeFifo.write (juce::jmin (size, scopeCapacity - 1));
    const int first = size - write.blockSize1 - write.blockSize2;
    int cursor = 0;
    auto renderTo = [&] (int end)
    {
        while (cursor < end)
        {
            sequencer.tick (engine);
            const auto sample = engine.next();
            left[cursor] = right != nullptr ? sample.left : sample.mono();
            if (right != nullptr) right[cursor] = sample.right;
            if (cursor >= first)
            {
                const int offset = cursor - first;
                const int index = offset < write.blockSize1 ? write.startIndex1 + offset
                                                           : write.startIndex2 + offset - write.blockSize1;
                scopeData[index] = { engine.bankSignal (0), engine.bankSignal (1), sample.mono() };
            }
            ++cursor;
            // Downsample the LFO monitors at 60 Hz, independent of host block size.
            historyClock += 60;
            if (historyClock >= rate)
            {
                historyClock -= rate;
                const int head = historyHead.load (std::memory_order_relaxed);
                for (int i = 0; i < 3; ++i)
                    history[i][head].store (engine.lfoValue (i), std::memory_order_relaxed);
                historyHead.store ((head + 1) % historySize, std::memory_order_release);
            }
        }
    };
    for (const auto event : midi)
    {
        renderTo (juce::jlimit (0, size, event.samplePosition));
        if (event.numBytes <= 3) handle (event.getMessage());
    }
    renderTo (size);
    midi.clear();
    stepIndex.store (sequencer.currentStep(), std::memory_order_relaxed);
    for (int i = 0; i < 8; ++i) positions[i].store (engine.pan (i), std::memory_order_relaxed);
    for (int i = 0; i < 4; ++i)
    {
        digitalHz[i].store (engine.dcoHz (i), std::memory_order_relaxed);
        digitalAmp[i].store (engine.dcoEnvelope (i), std::memory_order_relaxed);
    }
    for (int i = 0; i < 8; ++i)
        rotors[i].store (engine.rotor (i), std::memory_order_relaxed);
}

void Processor::getStateInformation (juce::MemoryBlock& destination)
{
    auto tree = state.copyState();
    tree.setProperty ("program", program.load(), nullptr);
    factory.saveNames (tree);
    if (auto xml = tree.createXml()) copyXmlToBinary (*xml, destination);
}

void Processor::setStateInformation (const void* data, int bytes)
{
    if (auto xml = getXmlFromBinary (data, bytes))
        if (xml->hasTagName (state.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            // Older sessions contain neither a routing parameter nor digital voices.
            // Fill absent controls explicitly, even after loading a modulated patch.
            for (auto original : defaults)
            {
                const auto id = original.getProperty ("id");
                if (tree.getChildWithProperty ("id", id).isValid()) continue;
                auto entry = original.createCopy();
                if (id.toString() == "routing" || id.toString() == "dco_level" || id.toString() == gritSpec.id
                    || id.toString() == micSpec.id || id.toString() == ironSpec.id)
                    entry.setProperty ("value", 0.f, nullptr);
                // Preserve the old Mixed (mono) and hard Split placements.
                if (id.toString() == widthSpec.id)
                    entry.setProperty ("value", tree.getChildWithProperty ("id", "routing").getProperty ("value", 0.f), nullptr);
                tree.appendChild (entry, nullptr);
            }
            // Restore the edited state verbatim. Recalling the factory patch
            // here would discard the adjustments saved by the host.
            factory.restoreNames (tree);
            programRevision.fetch_add (1);
            state.replaceState (tree);
            program.store (juce::jlimit (0, getNumPrograms() - 1, int (tree.getProperty ("program", 0))));
            programRevision.fetch_add (1);
            updateHostDisplay (ChangeDetails().withProgramChanged (true));
        }
}

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new motor::Processor(); }
