#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <vector>

namespace motor
{
class FactoryPresets
{
public:
    static constexpr int size = 24;
    explicit FactoryPresets (juce::AudioProcessorValueTreeState&);
    void recall (int index) const;
    bool modified (int index) const;
    juce::String name (int index) const;
    void rename (int index, const juce::String&);
    void saveNames (juce::ValueTree&) const;
    void restoreNames (const juce::ValueTree&);

private:
    struct Program
    {
        juce::ValueTree snapshot;
        std::vector<float> normalised;
    };
    std::array<Program, size> programs;
    std::vector<juce::RangedAudioParameter*> parameters;
    mutable juce::CriticalSection namesLock;
    std::array<juce::String, size> aliases;
};
}
