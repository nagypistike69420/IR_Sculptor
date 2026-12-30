#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>

#include <array>
#include <atomic>
#include <cstdint>

class IrEngine
{
public:
    static constexpr int kNumSlots = 4;
    static constexpr int kFftOrder = 12;                  // 2^12 = 4096
    static constexpr int kFftSize = 1 << kFftOrder;       // 4096 samples
    static constexpr int kNumBins = kFftSize / 2 + 1;     // 2049 bins
    static constexpr double kDefaultSampleRate = 44100.0;

    static constexpr float kMinFreqHz = 20.0f;
    static constexpr float kMaxFreqHz = 20000.0f;
    static constexpr float kFloorDb = -80.0f;
    static constexpr float kSpanDb = 24.0f;
    static constexpr float kMaxDb = 24.0f;
    static constexpr float kCepstrumFloor = 1.0e-5f;      // -100 dB log-mag guard
    static constexpr float kOutputPeakTarget = 0.95f;     // -0.45 dBFS

    struct SlotParams
    {
        float gain = 1.0f;        // 0.0 .. 1.0
        bool muted = false;
        bool solo = false;
        bool phaseInvert = false;
    };

    struct BlendSettings
    {
        std::array<SlotParams, kNumSlots> slots {};
        bool minPhaseEnabled = true;
    };

    struct SlotInfo
    {
        bool loaded = false;
        juce::String name;
        juce::String filePath;
        int lengthSamples = 0;
    };

    IrEngine();

    // Message-thread only: configures target sample rate used when resampling loaded WAVs.
    void setSampleRate(double newSampleRate);
    double getSampleRate() const noexcept { return currentSampleRate; }

    // Message-thread only: loads and decodes an IR file into slot [0..3].
    // Pre-computes both raw and minimum-phase FFT-peak-normalized versions.
    bool loadSlotFromFile(int slotIndex, const juce::File& file, juce::String& outError);
    void clearSlot(int slotIndex);
    SlotInfo getSlotInfo(int slotIndex) const;

    // 20 Hz - 20 kHz logarithmic curve mapping helpers
    static float freqToNormX(float freqHz) noexcept;
    static float normXToFreq(float normX) noexcept;
    float binToFreq(int bin) const noexcept;
    int freqToBin(float freqHz) const noexcept;
    float sampleMagnitudeAtFreq(const std::array<float, kNumBins>& mags, float freqHz) const noexcept;

    // Optional sculpt EQ delta (dB per bin, applied on top of normalized blend)
    void setSculptDeltaDb(int bin, float deltaDb) noexcept;
    void resetSculptDelta() noexcept;
    bool hasSculptEdits() const noexcept;

    // Message-thread only: blends active slots, auto-normalizes magnitude peak to 0 dB,
    // optionally reconstructs minimum-phase IR, and swaps it into the inactive buffer lock-free.
    void rebuildIr(const BlendSettings& settings);

    // Lock-free, allocation-free read access to the currently published IR buffer.
    const float* getActiveIrData(int& outLength) const noexcept;
    uint64_t getGeneration() const noexcept { return generation.load(std::memory_order_acquire); }

private:
    struct SlotData
    {
        bool loaded = false;
        juce::String name;
        juce::String filePath;
        int lengthSamples = 0;

        // Frequency-peak-normalized raw time-domain samples
        std::array<float, kFftSize> rawSamples {};
        // Frequency-peak-normalized minimum-phase samples aligned at sample 0
        std::array<float, kFftSize> mptSamples {};
        // Normalized magnitude spectrum (peak = 1.0 / 0 dB)
        std::array<float, kNumBins> magnitudes {};
    };

    void resampleLinear(const float* input, int inputLength, double fromRate,
                        float* output, int outputLength) const noexcept;
    void computeNormalizedMagnitudes(const float* timeDomain,
                                     std::array<float, kNumBins>& outMags,
                                     float& outPeakMag) noexcept;
    void synthesizeMinimumPhase(const std::array<float, kNumBins>& mags,
                                std::array<float, kFftSize>& outImpulse) noexcept;
    static void normalizeTimePeak(std::array<float, kFftSize>& buffer, float targetPeak) noexcept;
    static void normalizeFreqPeak(std::array<float, kFftSize>& buffer,
                                  std::array<float, kNumBins>& outMags,
                                  juce::dsp::FFT& fft,
                                  std::array<juce::dsp::Complex<float>, kFftSize>& fftIn,
                                  std::array<juce::dsp::Complex<float>, kFftSize>& fftOut) noexcept;

    double currentSampleRate = kDefaultSampleRate;

    juce::AudioFormatManager formatManager;
    juce::dsp::FFT fft { kFftOrder };

    // Preallocated scratch buffers (message-thread only, zero dynamic allocation during rebuilds)
    std::array<juce::dsp::Complex<float>, kFftSize> scratchIn {};
    std::array<juce::dsp::Complex<float>, kFftSize> scratchOut {};
    std::array<float, kFftSize> scratchRaw {};
    std::array<float, kFftSize> scratchBlend {};
    std::array<float, kNumBins> scratchMags {};
    std::array<float, kNumBins> sculptDeltaDb {};

    std::array<SlotData, kNumSlots> slots {};

    // Preallocated double-buffer for lock-free publication
    std::array<std::array<float, kFftSize>, 2> publishedBuffers {};
    std::array<int, 2> publishedLengths { kFftSize, kFftSize };
    std::atomic<int> activeBufferIndex { 0 };
    std::atomic<uint64_t> generation { 0 };
};
