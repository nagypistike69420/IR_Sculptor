#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "IrEngine.h"

#include <array>
#include <atomic>

class CabinetIRSculptorAudioProcessor final : public juce::AudioProcessor,
                                              private juce::AudioProcessorValueTreeState::Listener,
                                              private juce::AsyncUpdater
{
public:
    CabinetIRSculptorAudioProcessor();
    ~CabinetIRSculptorAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;

    // Message-thread IR slot management used by the editor
    bool loadIrFile(int slotIndex, const juce::File& file, juce::String& outError);
    void clearIrSlot(int slotIndex);
    IrEngine::SlotInfo getSlotInfo(int slotIndex) const;

    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // Parameter ID helpers
    static juce::String slotGainId(int slotIndex);
    static juce::String slotMuteId(int slotIndex);
    static juce::String slotSoloId(int slotIndex);
    static juce::String slotPhaseId(int slotIndex);

    static constexpr const char* kMinPhaseParamId = "min_phase";
    static constexpr const char* kTrimDbParamId = "trim_db";
    static constexpr const char* kBypassParamId = "bypass";

private:
    void parameterChanged(const juce::String& parameterID, float newValue) override;
    void handleAsyncUpdate() override;

    IrEngine::BlendSettings readBlendSettingsFromParams() const noexcept;
    void rebuildAndPushIr();
    void reloadLoadedSlotsForSampleRate();

    juce::AudioProcessorValueTreeState apvts;
    IrEngine irEngine;

    juce::dsp::Convolution convolution;

    // Preallocated scratch buffer for click-free dry/wet bypass crossfading
    juce::AudioBuffer<float> dryBuffer;

    // Smoothers updated and stepped on the audio thread (zero allocations)
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> trimSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> bypassMixSmoothed;

    // Cached atomic raw parameter pointers (safe to read in processBlock without lookups or locks)
    std::array<std::atomic<float>*, IrEngine::kNumSlots> slotGainParams {};
    std::array<std::atomic<float>*, IrEngine::kNumSlots> slotMuteParams {};
    std::array<std::atomic<float>*, IrEngine::kNumSlots> slotSoloParams {};
    std::array<std::atomic<float>*, IrEngine::kNumSlots> slotPhaseParams {};
    std::atomic<float>* minPhaseParam = nullptr;
    std::atomic<float>* trimDbParam = nullptr;
    std::atomic<float>* bypassParam = nullptr;

    double currentSampleRate = IrEngine::kDefaultSampleRate;
    bool isPrepared = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CabinetIRSculptorAudioProcessor)
};
