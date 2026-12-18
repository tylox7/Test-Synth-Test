#pragma once
#include "Processor.h"

namespace motor
{
class Editor final : public juce::AudioProcessorEditor
{
public:
    explicit Editor (Processor&);
    ~Editor() override;
    void resized() override;
private:
    class Panel;
    std::unique_ptr<Panel> panel;
};
}
