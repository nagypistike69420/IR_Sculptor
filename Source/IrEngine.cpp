#include "IrEngine.h"

#include <algorithm>
#include <cmath>
#include <memory>

IrEngine::IrEngine()
{
    formatManager.registerBasicFormats();

    // Initialize both preallocated IR buffers to a flat unit impulse (0 dB across all frequencies).
    for (int b = 0; b < 2; ++b)
    {
        publishedBuffers[b].fill(0.0f);
        publishedBuffers[b][0] = kOutputPeakTarget;
        publishedLengths[b] = kFftSize;
    }

    sculptDeltaDb.fill(0.0f);
}

void IrEngine::setSampleRate(double newSampleRate)
{
    if (newSampleRate > 0.0)
        currentSampleRate = newSampleRate;
}

float IrEngine::freqToNormX(float freqHz) noexcept
{
    if (freqHz <= kMinFreqHz) return 0.0f;
    if (freqHz >= kMaxFreqHz) return 1.0f;
    return std::log(freqHz / kMinFreqHz) / std::log(kMaxFreqHz / kMinFreqHz);
}

float IrEngine::normXToFreq(float normX) noexcept
{
    const float clamped = std::clamp(normX, 0.0f, 1.0f);
    return kMinFreqHz * std::pow(kMaxFreqHz / kMinFreqHz, clamped);
}

float IrEngine::binToFreq(int bin) const noexcept
{
    const double binHz = currentSampleRate / static_cast<double>(kFftSize);
    return static_cast<float>(bin * binHz);
}

int IrEngine::freqToBin(float freqHz) const noexcept
{
    const double binHz = currentSampleRate / static_cast<double>(kFftSize);
    const int bin = static_cast<int>(std::lround(static_cast<double>(freqHz) / binHz));
    return std::clamp(bin, 0, kNumBins - 1);
}

float IrEngine::sampleMagnitudeAtFreq(const std::array<float, kNumBins>& mags, float freqHz) const noexcept
{
    const double binHz = currentSampleRate / static_cast<double>(kFftSize);
    const double fBin = std::clamp(static_cast<double>(freqHz) / binHz, 0.0, static_cast<double>(kNumBins - 1));
    const int b0 = static_cast<int>(std::floor(fBin));
    const int b1 = std::min(kNumBins - 1, b0 + 1);
    const float frac = static_cast<float>(fBin - static_cast<double>(b0));
    return mags[b0] * (1.0f - frac) + mags[b1] * frac;
}

void IrEngine::setSculptDeltaDb(int bin, float deltaDb) noexcept
{
    if (bin >= 0 && bin < kNumBins)
        sculptDeltaDb[bin] = std::clamp(deltaDb, kFloorDb, kMaxDb);
}

void IrEngine::resetSculptDelta() noexcept
{
    sculptDeltaDb.fill(0.0f);
}

bool IrEngine::hasSculptEdits() const noexcept
{
    for (float d : sculptDeltaDb)
    {
        if (std::abs(d) > 0.01f)
            return true;
    }
    return false;
}

void IrEngine::resampleLinear(const float* input, int inputLength, double fromRate,
                              float* output, int outputLength) const noexcept
{
    if (inputLength <= 0 || outputLength <= 0)
        return;

    const double ratio = (fromRate > 0.0 && currentSampleRate > 0.0)
                             ? (fromRate / currentSampleRate)
                             : 1.0;

    for (int i = 0; i < outputLength; ++i)
    {
        const double srcPos = static_cast<double>(i) * ratio;
        if (srcPos >= static_cast<double>(inputLength - 1))
        {
            output[i] = (i == 0 && inputLength > 0) ? input[0] : 0.0f;
            continue;
        }
        const int i0 = static_cast<int>(std::floor(srcPos));
        const int i1 = std::min(inputLength - 1, i0 + 1);
        const float frac = static_cast<float>(srcPos - static_cast<double>(i0));
        output[i] = input[i0] * (1.0f - frac) + input[i1] * frac;
    }
}

void IrEngine::computeNormalizedMagnitudes(const float* timeDomain,
                                           std::array<float, kNumBins>& outMags,
                                           float& outPeakMag) noexcept
{
    for (int n = 0; n < kFftSize; ++n)
        scratchIn[n] = { timeDomain[n], 0.0f };

    fft.perform(scratchIn.data(), scratchOut.data(), false);

    float maxMag = 0.0f;
    for (int k = 0; k < kNumBins; ++k)
    {
        const float m = std::hypot(scratchOut[k].real(), scratchOut[k].imag());
        outMags[k] = m;
        if (m > maxMag)
            maxMag = m;
    }

    outPeakMag = maxMag;

    if (maxMag > 1.0e-8f)
    {
        const float inv = 1.0f / maxMag;
        for (int k = 0; k < kNumBins; ++k)
            outMags[k] = std::max(kCepstrumFloor, outMags[k] * inv);
    }
    else
    {
        outMags.fill(1.0f);
    }
}

void IrEngine::synthesizeMinimumPhase(const std::array<float, kNumBins>& mags,
                                      std::array<float, kFftSize>& outImpulse) noexcept
{
    // 1. Real log-magnitude spectrum with even symmetry around Nyquist
    for (int k = 0; k < kNumBins; ++k)
    {
        const float m = std::max(mags[k], kCepstrumFloor);
        scratchIn[k] = { std::log(m), 0.0f };
    }
    for (int k = 1; k < kFftSize / 2; ++k)
        scratchIn[kFftSize - k] = scratchIn[k];

    // 2. Inverse FFT -> real cepstrum c[n] (JUCE dsp::FFT::perform already scales by 1/N)
    fft.perform(scratchIn.data(), scratchOut.data(), true);

    // 3. Causal Hilbert liftering window to obtain minimum-phase complex cepstrum
    constexpr int halfN = kFftSize / 2;
    for (int n = 0; n < kFftSize; ++n)
    {
        float scale = 0.0f;
        if (n == 0 || n == halfN)
            scale = 1.0f;
        else if (n > 0 && n < halfN)
            scale = 2.0f;

        scratchIn[n] = { scratchOut[n].real() * scale, 0.0f };
    }

    // 4. Forward FFT -> ln|H_min(k)| + j * theta_min(k)
    fft.perform(scratchIn.data(), scratchOut.data(), false);

    // 5. Complex exponentiation with guard to prevent NaN/Inf
    for (int k = 0; k < kFftSize; ++k)
    {
        const float u = std::clamp(scratchOut[k].real(), -20.0f, 20.0f);
        const float v = scratchOut[k].imag();
        const float mag = std::exp(u);
        scratchIn[k] = { mag * std::cos(v), mag * std::sin(v) };
    }

    // 6. Inverse FFT -> causal minimum-phase impulse response
    fft.perform(scratchIn.data(), scratchOut.data(), true);

    for (int n = 0; n < kFftSize; ++n)
        outImpulse[n] = scratchOut[n].real();

    normalizeTimePeak(outImpulse, kOutputPeakTarget);
}

void IrEngine::normalizeTimePeak(std::array<float, kFftSize>& buffer, float targetPeak) noexcept
{
    float peak = 0.0f;
    for (float s : buffer)
        peak = std::max(peak, std::abs(s));

    if (peak > 1.0e-8f)
    {
        const float scale = targetPeak / peak;
        for (float& s : buffer)
            s *= scale;
    }
}

void IrEngine::normalizeFreqPeak(std::array<float, kFftSize>& buffer,
                                 std::array<float, kNumBins>& outMags,
                                 juce::dsp::FFT& fftRef,
                                 std::array<juce::dsp::Complex<float>, kFftSize>& inBuf,
                                 std::array<juce::dsp::Complex<float>, kFftSize>& outBuf) noexcept
{
    for (int n = 0; n < kFftSize; ++n)
        inBuf[n] = { buffer[n], 0.0f };

    fftRef.perform(inBuf.data(), outBuf.data(), false);

    float maxMag = 0.0f;
    for (int k = 0; k < kNumBins; ++k)
    {
        const float m = std::hypot(outBuf[k].real(), outBuf[k].imag());
        outMags[k] = m;
        if (m > maxMag)
            maxMag = m;
    }

    if (maxMag > 1.0e-8f)
    {
        const float inv = 1.0f / maxMag;
        for (int n = 0; n < kFftSize; ++n)
            buffer[n] *= inv;
        for (int k = 0; k < kNumBins; ++k)
            outMags[k] = std::max(kCepstrumFloor, outMags[k] * inv);
    }
    else
    {
        outMags.fill(1.0f);
    }
}

bool IrEngine::loadSlotFromFile(int slotIndex, const juce::File& file, juce::String& outError)
{
    if (slotIndex < 0 || slotIndex >= kNumSlots)
    {
        outError = "Invalid slot index.";
        return false;
    }

    if (!file.existsAsFile())
    {
        outError = "File does not exist.";
        return false;
    }

    std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
    if (reader == nullptr)
    {
        outError = "Unsupported or invalid audio file.";
        return false;
    }

    const int numSourceSamples = static_cast<int>(std::min<juce::int64>(
        reader->lengthInSamples,
        static_cast<juce::int64>(kFftSize * std::max(1.0, reader->sampleRate / currentSampleRate) + 64.0)));

    if (numSourceSamples <= 0)
    {
        outError = "Audio file is empty.";
        return false;
    }

    juce::AudioBuffer<float> tempBuffer(1, numSourceSamples);
    tempBuffer.clear();
    reader->read(&tempBuffer, 0, numSourceSamples, 0, true, false);

    scratchRaw.fill(0.0f);
    if (std::abs(reader->sampleRate - currentSampleRate) > 1.0)
    {
        resampleLinear(tempBuffer.getReadPointer(0), numSourceSamples, reader->sampleRate,
                       scratchRaw.data(), kFftSize);
    }
    else
    {
        const int copyCount = std::min(numSourceSamples, kFftSize);
        std::copy_n(tempBuffer.getReadPointer(0), copyCount, scratchRaw.begin());
    }

    SlotData& slot = slots[slotIndex];
    slot.rawSamples = scratchRaw;
    slot.lengthSamples = std::min(kFftSize, numSourceSamples);

    // 1. Pre-normalize raw time-domain IR so its FFT magnitude peak equals 1.0 (0 dB).
    normalizeFreqPeak(slot.rawSamples, slot.magnitudes, fft, scratchIn, scratchOut);

    // 2. Build the minimum-phase aligned version (energy front-loaded at sample 0 like Pulse 2)
    //    and frequency-peak-normalize it to 0 dB for notch-free blending across slots.
    synthesizeMinimumPhase(slot.magnitudes, slot.mptSamples);
    normalizeFreqPeak(slot.mptSamples, slot.magnitudes, fft, scratchIn, scratchOut);

    slot.name = file.getFileNameWithoutExtension();
    slot.filePath = file.getFullPathName();
    slot.loaded = true;
    return true;
}

void IrEngine::clearSlot(int slotIndex)
{
    if (slotIndex < 0 || slotIndex >= kNumSlots)
        return;

    slots[slotIndex] = SlotData {};
}

IrEngine::SlotInfo IrEngine::getSlotInfo(int slotIndex) const
{
    if (slotIndex < 0 || slotIndex >= kNumSlots)
        return {};

    const auto& s = slots[slotIndex];
    return { s.loaded, s.name, s.filePath, s.lengthSamples };
}

void IrEngine::rebuildIr(const BlendSettings& settings)
{
    // TODO: Verify whether the HTML's exact 24 dB span refers to the default analyzer viewport
    //       or an internal dynamic clamp; currently kFloorDb = -80 dB and kMaxDb = +24 dB match
    //       the HTML internal sculpt clamps, with kSpanDb = 24 dB kept available for UI range mapping.

    bool anySolo = false;
    for (int i = 0; i < kNumSlots; ++i)
    {
        if (slots[i].loaded && settings.slots[i].solo)
        {
            anySolo = true;
            break;
        }
    }

    scratchBlend.fill(0.0f);
    int activeCount = 0;

    for (int i = 0; i < kNumSlots; ++i)
    {
        const auto& slot = slots[i];
        const auto& p = settings.slots[i];

        if (!slot.loaded || p.muted || p.gain <= 1.0e-4f || (anySolo && !p.solo))
            continue;

        const float weight = p.gain * (p.phaseInvert ? -1.0f : 1.0f);
        const auto& src = settings.minPhaseEnabled ? slot.mptSamples : slot.rawSamples;

        for (int n = 0; n < kFftSize; ++n)
            scratchBlend[n] += src[n] * weight;

        ++activeCount;
    }

    const int writeIndex = 1 - activeBufferIndex.load(std::memory_order_acquire);
    auto& dest = publishedBuffers[writeIndex];

    if (activeCount == 0)
    {
        // Default state: flat straight 0 dB impulse
        scratchMags.fill(1.0f);
        if (hasSculptEdits())
        {
            for (int k = 0; k < kNumBins; ++k)
            {
                const float db = std::clamp(sculptDeltaDb[k], kFloorDb, kMaxDb);
                scratchMags[k] = std::pow(10.0f, db / 20.0f);
            }
            synthesizeMinimumPhase(scratchMags, dest);
        }
        else
        {
            dest.fill(0.0f);
            dest[0] = kOutputPeakTarget;
        }
    }
    else
    {
        // Compute normalized magnitude spectrum of the weighted IR sum (peak pinned at 0 dB)
        float peakMag = 0.0f;
        computeNormalizedMagnitudes(scratchBlend.data(), scratchMags, peakMag);

        if (peakMag <= 1.0e-8f)
        {
            dest.fill(0.0f);
            dest[0] = kOutputPeakTarget;
        }
        else if (hasSculptEdits())
        {
            for (int k = 0; k < kNumBins; ++k)
            {
                const float baseDb = 20.0f * std::log10(std::max(kCepstrumFloor, scratchMags[k]));
                const float sculptedDb = std::clamp(baseDb + sculptDeltaDb[k], kFloorDb, kMaxDb);
                scratchMags[k] = std::pow(10.0f, sculptedDb / 20.0f);
            }
            synthesizeMinimumPhase(scratchMags, dest);
        }
        else
        {
            // Keep exact blended IR phase (MPT-aligned if minPhaseEnabled is true, raw otherwise)
            dest = scratchBlend;
            normalizeTimePeak(dest, kOutputPeakTarget);
        }
    }

    publishedLengths[writeIndex] = kFftSize;
    activeBufferIndex.store(writeIndex, std::memory_order_release);
    generation.fetch_add(1, std::memory_order_release);
}

const float* IrEngine::getActiveIrData(int& outLength) const noexcept
{
    const int idx = activeBufferIndex.load(std::memory_order_acquire);
    outLength = publishedLengths[idx];
    return publishedBuffers[idx].data();
}
