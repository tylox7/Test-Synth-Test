#pragma once
#include <type_traits>
#include "Engine.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace motor
{
juce::String paramID (int layer, int parameter);
juce::String displayValue (const Spec&, float);

class Processor final : public juce::AudioProcessor
{
public:
    Processor();
    const juce::String getName() const override { return "MotorSynthClone"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 8.1; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Init"; }
    void changeProgramName (int, const juce::String&) override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override;
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;

    juce::AudioProcessorValueTreeState state;
    float motorHz (int index) const { return speeds[index].load (std::memory_order_relaxed); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    Patch readPatch() const;
    void handle (const juce::MidiMessage&);
    Engine engine;
    float rate = 48000;
    std::array<std::array<std::atomic<float>*, count>, 2> values {};
    std::atomic<float> *crossValue, *masterValue;
    std::array<std::atomic<float>, 8> speeds {};
};
}
