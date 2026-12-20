#pragma once
#include <type_traits>
#include "Engine.h"
#include "FactoryPresets.h"
#include "Sequencer.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace motor
{
juce::String paramID (int layer, int parameter);
juce::String lfoID (int index, int parameter);
inline constexpr Spec gateSpec { "arpGate", "Arp Gate", "%", 10, 100, 55, 70 };
inline constexpr Spec tempoSpec { "arpTempo", "Internal Tempo", "BPM", 30, 300, 120, 120 };
inline constexpr const char* circuitID[] { "voice1DistType", "voice2DistType" };
inline juce::String stepID (int i, const char* suffix) { return "seq" + juce::String (i + 1) + suffix; }
juce::String displayValue (const Spec&, float);

class Processor final : public juce::AudioProcessor
{
public:
    Processor();
    const juce::String getName() const override { return "MotorSynthClone"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }
    int getNumPrograms() override { return FactoryPresets::size; }
    int getCurrentProgram() override { return program.load(); }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override { return factory.name (index); }
    void changeProgramName (int index, const juce::String&) override;
    bool isProgramEdited() const { return factory.modified (program.load()); }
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
    int currentStep() const { return stepIndex.load (std::memory_order_relaxed); }
    float currentPan (int i) const { return positions[i].load (std::memory_order_relaxed); }
    float hostTempo() const { return bpm.load (std::memory_order_relaxed); }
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
    FactoryPresets factory;
    std::atomic<int> program { 0 };
    std::atomic<unsigned> programRevision { 0 };
    Pattern lastPattern;
    Engine engine;
    Sequencer sequencer;
    Pattern readPattern() const;
    struct StepValues { std::atomic<float> *active, *tie, *ratchet, *pitch; };
    std::array<StepValues, 8> stepValues {};
    std::array<std::atomic<float>*, 2> circuitValues {};
    std::atomic<float> *arpOn, *arpMode, *arpRate, *arpOctaves, *arpGate, *arpTempo;
    std::array<std::atomic<float>, 8> positions {};
    std::atomic<int> stepIndex { -1 };
    std::atomic<float> bpm { 0 };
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
    std::atomic<float> *crosstalkValue, *chassisValue, *widthValue, *gritValue;
    std::atomic<float> *micValue, *ironValue;
    std::array<std::atomic<float>*, 8> panValues {};
    std::array<std::atomic<float>*, 2> distortionValues {};
    static_assert (std::atomic<RotorState>::is_always_lock_free);
    std::array<std::atomic<RotorState>, 8> rotors {};
};
}
