#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>
#include <memory>
#include <vector>

juce::String CabinetIRSculptorAudioProcessor::slotGainId(int slotIndex)
{
    return "slot" + juce::String(slotIndex + 1) + "_gain";
}

juce::String CabinetIRSculptorAudioProcessor::slotMuteId(int slotIndex)
{
    return "slot" + juce::String(slotIndex + 1) + "_mute";
}

juce::String CabinetIRSculptorAudioProcessor::slotSoloId(int slotIndex)
{
    return "slot" + juce::String(slotIndex + 1) + "_solo";
}

juce::String CabinetIRSculptorAudioProcessor::slotPhaseId(int slotIndex)
{
    return "slot" + juce::String(slotIndex + 1) + "_phase";
}

juce::AudioProcessorValueTreeState::ParameterLayout CabinetIRSculptorAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;
    params.reserve(IrEngine::kNumSlots * 4 + 3);

    for (int i = 0; i < IrEngine::kNumSlots; ++i)
    {
        const juce::String slotLabel = "IR " + juce::String(i + 1) + " ";

        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { slotGainId(i), 1 },
            slotLabel + "Gain",
            juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f),
            1.0f));

        params.push_back(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID { slotMuteId(i), 1 },
            slotLabel + "Mute",
            false));

        params.push_back(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID { slotSoloId(i), 1 },
            slotLabel + "Solo",
            false));

        params.push_back(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID { slotPhaseId(i), 1 },
            slotLabel + "Phase Invert",
            false));
    }

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { kMinPhaseParamId, 1 },
        "Minimum Phase",
        true));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { kTrimDbParamId, 1 },
        "Output Trim",
        juce::NormalisableRange<float>(-24.0f, 12.0f, 0.01f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { kBypassParamId, 1 },
        "Bypass",
        false));

    return { params.begin(), params.end() };
}

CabinetIRSculptorAudioProcessor::CabinetIRSculptorAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createParameterLayout())
{
    for (int i = 0; i < IrEngine::kNumSlots; ++i)
    {
        slotGainParams[i] = apvts.getRawParameterValue(slotGainId(i));
        slotMuteParams[i] = apvts.getRawParameterValue(slotMuteId(i));
        slotSoloParams[i] = apvts.getRawParameterValue(slotSoloId(i));
        slotPhaseParams[i] = apvts.getRawParameterValue(slotPhaseId(i));

        apvts.addParameterListener(slotGainId(i), this);
        apvts.addParameterListener(slotMuteId(i), this);
        apvts.addParameterListener(slotSoloId(i), this);
        apvts.addParameterListener(slotPhaseId(i), this);
    }

    minPhaseParam = apvts.getRawParameterValue(kMinPhaseParamId);
    trimDbParam = apvts.getRawParameterValue(kTrimDbParamId);
    bypassParam = apvts.getRawParameterValue(kBypassParamId);

    apvts.addParameterListener(kMinPhaseParamId, this);
}

CabinetIRSculptorAudioProcessor::~CabinetIRSculptorAudioProcessor()
{
    cancelPendingUpdate();

    for (int i = 0; i < IrEngine::kNumSlots; ++i)
    {
        apvts.removeParameterListener(slotGainId(i), this);
        apvts.removeParameterListener(slotMuteId(i), this);
        apvts.removeParameterListener(slotSoloId(i), this);
        apvts.removeParameterListener(slotPhaseId(i), this);
    }

    apvts.removeParameterListener(kMinPhaseParamId, this);
}

const juce::String CabinetIRSculptorAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

bool CabinetIRSculptorAudioProcessor::acceptsMidi() const
{
    return false;
}

bool CabinetIRSculptorAudioProcessor::producesMidi() const
{
    return false;
}

bool CabinetIRSculptorAudioProcessor::isMidiEffect() const
{
    return false;
}

double CabinetIRSculptorAudioProcessor::getTailLengthSeconds() const
{
    return (currentSampleRate > 0.0)
               ? (static_cast<double>(IrEngine::kFftSize) / currentSampleRate)
               : 0.0;
}

int CabinetIRSculptorAudioProcessor::getNumPrograms()
{
    return 1;
}

int CabinetIRSculptorAudioProcessor::getCurrentProgram()
{
    return 0;
}

void CabinetIRSculptorAudioProcessor::setCurrentProgram(int)
{
}

const juce::String CabinetIRSculptorAudioProcessor::getProgramName(int)
{
    return {};
}

void CabinetIRSculptorAudioProcessor::changeProgramName(int, const juce::String&)
{
}

juce::AudioProcessorParameter* CabinetIRSculptorAudioProcessor::getBypassParameter() const
{
    return apvts.getParameter(kBypassParamId);
}

bool CabinetIRSculptorAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto mainIn = layouts.getMainInputChannelSet();
    const auto mainOut = layouts.getMainOutputChannelSet();

    if (mainOut != juce::AudioChannelSet::mono() && mainOut != juce::AudioChannelSet::stereo())
        return false;

    if (mainIn == juce::AudioChannelSet::mono() && mainOut == juce::AudioChannelSet::mono())
        return true;

    if (mainIn == juce::AudioChannelSet::mono() && mainOut == juce::AudioChannelSet::stereo())
        return true;

    if (mainIn == juce::AudioChannelSet::stereo() && mainOut == juce::AudioChannelSet::stereo())
        return true;

    return false;
}

void CabinetIRSculptorAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    const double safeSampleRate = (sampleRate > 0.0) ? sampleRate : IrEngine::kDefaultSampleRate;
    const bool sampleRateChanged = std::abs(safeSampleRate - currentSampleRate) > 1.0;
    currentSampleRate = safeSampleRate;

    irEngine.setSampleRate(currentSampleRate);
    if (sampleRateChanged)
        reloadLoadedSlotsForSampleRate();

    const int numChannels = juce::jmax(1, juce::jmax(getTotalNumInputChannels(), getTotalNumOutputChannels()));
    const int safeBlockSize = juce::jmax(1, samplesPerBlock);

    // Preallocate dry buffer so processBlock never allocates memory.
    dryBuffer.setSize(numChannels, safeBlockSize, false, false, true);
    dryBuffer.clear();

    // Smooth parameter changes click-free (20 ms trim, 15 ms bypass crossfade).
    trimSmoothed.reset(currentSampleRate, 0.02);
    trimSmoothed.setCurrentAndTargetValue(
        juce::Decibels::decibelsToGain(trimDbParam->load(std::memory_order_relaxed), -100.0f));

    bypassMixSmoothed.reset(currentSampleRate, 0.015);
    bypassMixSmoothed.setCurrentAndTargetValue(
        (bypassParam->load(std::memory_order_relaxed) >= 0.5f) ? 0.0f : 1.0f);

    juce::dsp::ProcessSpec spec;
    spec.sampleRate = currentSampleRate;
    spec.maximumBlockSize = static_cast<juce::uint32>(safeBlockSize);
    spec.numChannels = static_cast<juce::uint32>(juce::jmax(1, getTotalNumOutputChannels()));

    convolution.prepare(spec);
    convolution.reset();

    isPrepared = true;
    rebuildAndPushIr();
    setLatencySamples(static_cast<int>(convolution.getLatency()));
}

void CabinetIRSculptorAudioProcessor::releaseResources()
{
    convolution.reset();
    isPrepared = false;
}

void CabinetIRSculptorAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                                   juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int totalNumInputChannels = getTotalNumInputChannels();
    const int totalNumOutputChannels = getTotalNumOutputChannels();
    const int totalSamples = buffer.getNumSamples();

    // Clear any extra output channels that lack matching inputs.
    for (int ch = totalNumInputChannels; ch < totalNumOutputChannels; ++ch)
        buffer.clear(ch, 0, totalSamples);

    if (totalSamples == 0 || totalNumOutputChannels == 0)
        return;

    // Duplicate mono input to right channel for mono-to-stereo bus layouts.
    if (totalNumInputChannels == 1 && totalNumOutputChannels >= 2)
    {
        for (int ch = 1; ch < totalNumOutputChannels; ++ch)
            buffer.copyFrom(ch, 0, buffer, 0, 0, totalSamples);
    }

    // Update smoothers strictly from atomic parameter pointers (no allocations, no locks).
    const float targetTrimGain = juce::Decibels::decibelsToGain(
        trimDbParam->load(std::memory_order_relaxed), -100.0f);
    const float targetWet = (bypassParam->load(std::memory_order_relaxed) >= 0.5f) ? 0.0f : 1.0f;

    trimSmoothed.setTargetValue(targetTrimGain);
    bypassMixSmoothed.setTargetValue(targetWet);

    const int maxChunkSize = dryBuffer.getNumSamples();
    const int numProcessChannels = juce::jmin(totalNumOutputChannels, dryBuffer.getNumChannels());

    if (maxChunkSize <= 0 || numProcessChannels <= 0)
        return;

    // Process in chunks bounded by the preallocated dryBuffer so oversized host blocks stay RT-safe.
    for (int start = 0; start < totalSamples; start += maxChunkSize)
    {
        const int chunkSamples = juce::jmin(maxChunkSize, totalSamples - start);

        for (int ch = 0; ch < numProcessChannels; ++ch)
            dryBuffer.copyFrom(ch, 0, buffer, ch, start, chunkSamples);

        juce::dsp::AudioBlock<float> fullBlock(buffer);
        auto subBlock = fullBlock.getSubBlock(static_cast<size_t>(start),
                                              static_cast<size_t>(chunkSamples));
        juce::dsp::ProcessContextReplacing<float> context(subBlock);
        convolution.process(context);

        for (int n = 0; n < chunkSamples; ++n)
        {
            const float wet = bypassMixSmoothed.getNextValue();
            const float dry = 1.0f - wet;
            const float trim = trimSmoothed.getNextValue();

            for (int ch = 0; ch < numProcessChannels; ++ch)
            {
                float* outPtr = buffer.getWritePointer(ch, start);
                const float* dryPtr = dryBuffer.getReadPointer(ch);
                outPtr[n] = (dryPtr[n] * dry + outPtr[n] * wet) * trim;
            }
        }
    }
}

void CabinetIRSculptorAudioProcessor::parameterChanged(const juce::String&, float)
{
    // Defer IR blending and convolution reload to the message thread.
    triggerAsyncUpdate();
}

void CabinetIRSculptorAudioProcessor::handleAsyncUpdate()
{
    rebuildAndPushIr();
}

IrEngine::BlendSettings CabinetIRSculptorAudioProcessor::readBlendSettingsFromParams() const noexcept
{
    IrEngine::BlendSettings settings;

    for (int i = 0; i < IrEngine::kNumSlots; ++i)
    {
        auto& s = settings.slots[i];
        s.gain = (slotGainParams[i] != nullptr)
                     ? slotGainParams[i]->load(std::memory_order_relaxed)
                     : 1.0f;
        s.muted = (slotMuteParams[i] != nullptr)
                      && (slotMuteParams[i]->load(std::memory_order_relaxed) >= 0.5f);
        s.solo = (slotSoloParams[i] != nullptr)
                     && (slotSoloParams[i]->load(std::memory_order_relaxed) >= 0.5f);
        s.phaseInvert = (slotPhaseParams[i] != nullptr)
                            && (slotPhaseParams[i]->load(std::memory_order_relaxed) >= 0.5f);
    }

    settings.minPhaseEnabled = (minPhaseParam == nullptr)
                               || (minPhaseParam->load(std::memory_order_relaxed) >= 0.5f);
    return settings;
}

void CabinetIRSculptorAudioProcessor::rebuildAndPushIr()
{
    const auto settings = readBlendSettingsFromParams();
    irEngine.rebuildIr(settings);

    if (!isPrepared)
        return;

    int irLength = 0;
    const float* irData = irEngine.getActiveIrData(irLength);
    if (irData == nullptr || irLength <= 0)
        return;

    juce::AudioBuffer<float> irBuffer(1, irLength);
    irBuffer.copyFrom(0, 0, irData, irLength);

    // juce::dsp::Convolution internally prepares on a background thread and swaps lock-free.
    convolution.loadImpulseResponse(
        std::move(irBuffer),
        currentSampleRate,
        juce::dsp::Convolution::Stereo::no,
        juce::dsp::Convolution::Trim::no,
        static_cast<size_t>(irLength),
        juce::dsp::Convolution::Normalise::no);

    setLatencySamples(static_cast<int>(convolution.getLatency()));
}

void CabinetIRSculptorAudioProcessor::reloadLoadedSlotsForSampleRate()
{
    for (int i = 0; i < IrEngine::kNumSlots; ++i)
    {
        const auto info = irEngine.getSlotInfo(i);
        if (!info.loaded || info.filePath.isEmpty())
            continue;

        const juce::File file(info.filePath);
        if (!file.existsAsFile())
            continue;

        juce::String ignoredError;
        irEngine.loadSlotFromFile(i, file, ignoredError);
    }
}

bool CabinetIRSculptorAudioProcessor::loadIrFile(int slotIndex,
                                                 const juce::File& file,
                                                 juce::String& outError)
{
    const bool ok = irEngine.loadSlotFromFile(slotIndex, file, outError);
    if (ok)
        rebuildAndPushIr();
    return ok;
}

void CabinetIRSculptorAudioProcessor::clearIrSlot(int slotIndex)
{
    irEngine.clearSlot(slotIndex);
    rebuildAndPushIr();
}

IrEngine::SlotInfo CabinetIRSculptorAudioProcessor::getSlotInfo(int slotIndex) const
{
    return irEngine.getSlotInfo(slotIndex);
}

void CabinetIRSculptorAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    if (xml == nullptr)
        return;

    for (int i = 0; i < IrEngine::kNumSlots; ++i)
    {
        const auto info = irEngine.getSlotInfo(i);
        xml->setAttribute("slot" + juce::String(i + 1) + "_path", info.filePath);
    }

    copyXmlToBinary(*xml, destData);
}

void CabinetIRSculptorAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState == nullptr)
        return;

    if (xmlState->hasTagName(apvts.state.getType()))
        apvts.replaceState(juce::ValueTree::fromXml(*xmlState));

    for (int i = 0; i < IrEngine::kNumSlots; ++i)
    {
        const juce::String path = xmlState->getStringAttribute("slot" + juce::String(i + 1) + "_path");
        if (path.isNotEmpty())
        {
            const juce::File file(path);
            if (file.existsAsFile())
            {
                juce::String ignoredError;
                irEngine.loadSlotFromFile(i, file, ignoredError);
            }
            else
            {
                irEngine.clearSlot(i);
            }
        }
        else
        {
            irEngine.clearSlot(i);
        }
    }

    rebuildAndPushIr();
}

bool CabinetIRSculptorAudioProcessor::hasEditor() const
{
    return true;
}

juce::AudioProcessorEditor* CabinetIRSculptorAudioProcessor::createEditor()
{
    return new CabinetIRSculptorAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new CabinetIRSculptorAudioProcessor();
}
