#pragma once
#include <type_traits>
#include "Engine.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace motor
{
juce::String paramID (int layer, int parameter);
juce::String lfoID (int index, int parameter);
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
    RotorState motorState (int index) const { return rotors[index].load (std::memory_order_relaxed); }
    float motorHz (int index) const { return motorState (index).hz(); }

    float dcoEnvelope (int index) const { return digitalAmp[index].load (std::memory_order_relaxed); }
    float dcoHz (int index) const { return digitalHz[index].load (std::memory_order_relaxed); }
    static constexpr int historySize = 131;
    using Trace = std::array<float, historySize>;
    Trace lfoHistory (int index) const;

    // One audio producer and one editor consumer. Channels are V1, V2, mono output.
    using ScopeFrame = std::array<float, 3>;
    using ScopeHistory = std::array<ScopeFrame, 2048>;
    int readScope (ScopeHistory& historyBuffer);
    void discardScope() { scopeFifo.read (scopeFifo.getNumReady()); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    Patch readPatch() const;
    void handle (const juce::MidiMessage&);
    Engine engine;
    static constexpr int scopeCapacity = 16384;
    juce::AbstractFifo scopeFifo { scopeCapacity };
    std::unique_ptr<ScopeFrame[]> scopeData { new ScopeFrame[scopeCapacity] };
    float rate = 48000;
    std::array<std::array<std::atomic<float>*, count>, 3> values {};
    std::array<std::array<std::atomic<float>*, lfoCount>, 3> lfoValues {};
    std::atomic<float> *splitValue, *modeValue;
    juce::ValueTree defaults;
    std::array<std::atomic<float>, 4> digitalHz {}, digitalAmp {};
    std::array<std::array<std::atomic<float>, historySize>, 3> history {};
    std::atomic<int> historyHead { 0 };
    float historyClock = 0;
    std::atomic<float> *crossValue, *masterValue;
    std::atomic<float> *crosstalkValue, *chassisValue, *widthValue;
    std::array<std::atomic<float>*, 8> panValues {};
    std::array<std::atomic<float>*, 2> distortionValues {};
    static_assert (std::atomic<RotorState>::is_always_lock_free);
    std::array<std::atomic<RotorState>, 8> rotors {};
};
}
