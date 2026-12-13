#pragma once

#include "Events/PitchFrame.h"
#include "Events/AudioFrameMetadata.h"
#include "Events/EngineConfiguration.h"
#include "Pitch/PitchDetector.h"
#include <vector>
#include <cmath>

namespace Melodify
{

/**
 * @brief YIN pitch detection algorithm implementation.
 *
 * Based on "YIN, a fundamental frequency estimator for speech and music"
 * by de Cheveigné and Kawahara (2002).
 *
 * Real-time safe: all buffers pre-allocated in prepare(), no allocation in process().
 * Uses difference function with cumulative mean normalization.
 */
class YinDetector final : public PitchDetector
{
public:
    YinDetector() = default;
    ~YinDetector() override = default;

    bool prepare(const EngineConfiguration& config) override;
    bool process(const float* input, int numSamples,
                 const AudioFrameMetadata& metadata,
                 PitchFrame& outFrame) override;
    void reset() override;
    const char* getName() const noexcept override { return "yin"; }
    bool isPrepared() const noexcept override { return prepared_; }

private:
    // --- Configuration (set in prepare) ---
    double sampleRate_ = 44100.0;
    int minPeriodSamples_ = 0;
    int maxPeriodSamples_ = 0;
    float confidenceThreshold_ = 0.80f;
    float yinThreshold_ = 0.15f;
    float pitchSmoothingMs_ = 30.0f;
    float referenceA4Hz_ = 440.0f;

    // --- Pre-allocated buffers ---
    std::vector<float> yinBuffer_;
    std::vector<float> cmndf_;       // Cumulative Mean Normalized Difference Function
    std::vector<float> window_;      // Window function (Hanning)

    // --- State ---
    float lastFrequencyHz_ = 0.0;
    float smoothedFrequencyHz_ = 0.0;
    bool prepared_ = false;
    int frameCount_ = 0;

    // --- Internal methods ---
    bool computeDifferenceFunction(const float* input, int numSamples, int maxTau);
    void computeCMNDF(int maxTau);
    int findBestTau(int maxTau);
    float refineTau(int tau);
    float estimateConfidence(int tau, int maxTau);
    void applyParabolicInterpolation(int tau, float& refinedTau);
    float calculateSpectralCentroid(const float* input, int numSamples);
    float calculateRMS(const float* input, int numSamples);
    float frequencyToMidiNote(float freqHz) const noexcept;
    float midiNoteToFrequency(int midiNote) const noexcept;

    // --- Autocorrelation-based detection (used instead of classic YIN CMNDF) ---
    float findPitchByAutocorrelation(const float* input, int numSamples);
    float calculateConfidence(const float* input, int numSamples, float freqHz);
};

} // namespace Melodify