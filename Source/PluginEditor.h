#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"

#include <array>
#include <memory>

class CabinetIRSculptorAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                                    public juce::FileDragAndDropTarget,
                                                    private juce::Timer
{
public:
    explicit CabinetIRSculptorAudioProcessorEditor(CabinetIRSculptorAudioProcessor& processorRef);
    ~CabinetIRSculptorAudioProcessorEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragMove(const juce::StringArray& files, int x, int y) override;
    void fileDragExit(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    struct SlotControls
    {
        juce::Rectangle<int> bounds;
        juce::Colour accent;

        juce::Label titleLabel;
        juce::Label fileLabel;
        juce::TextButton loadButton { "Load" };
        juce::TextButton clearButton { "X" };

        juce::Slider gainSlider;
        juce::ToggleButton phaseButton { juce::CharPointer_UTF8("\xc3\x98") };
        juce::ToggleButton soloButton { "S" };
        juce::ToggleButton muteButton { "M" };

        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> gainAttachment;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> phaseAttachment;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> soloAttachment;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> muteAttachment;
    };

    void timerCallback() override;
    void openFileChooserForSlot(int slotIndex);
    void refreshSlotLabels();
    int findSlotIndexAt(int x, int y) const noexcept;
    static bool isSupportedAudioFile(const juce::String& path);

    CabinetIRSculptorAudioProcessor& audioProcessor;

    std::array<SlotControls, IrEngine::kNumSlots> slots;
    std::unique_ptr<juce::FileChooser> activeChooser;
    int dragOverSlot = -1;

    juce::ToggleButton minPhaseButton { "Min-Phase" };
    juce::Label trimLabel;
    juce::Slider trimSlider;
    juce::ToggleButton bypassButton { "Bypass" };
    juce::Label statusLabel;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> minPhaseAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> trimAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CabinetIRSculptorAudioProcessorEditor)
};
