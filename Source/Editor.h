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
   #if JUCE_WINDOWS
    void parentHierarchyChanged() override;
   #endif
private:
    class Panel;
    std::unique_ptr<Panel> panel;
};
}
