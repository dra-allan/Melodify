#pragma once

#include "Events/ExpressionFrame.h"
#include "Events/PitchFrame.h"
#include <array>
#include <cstdint>

namespace Melodify
{

/**
 * @brief Real-time vocal expression extractor (amplitude, brightness, warmth, vibrato).
 *
 * Pure C++23, allocation-free after prepare(). Produces an ExpressionFrame
 * aligned with PitchFrame telemetry for MIDI CC and UI expression gauges.
 */
class ExpressionEngine
{
public:
    ExpressionEngine() = default;

    void prepare(double sampleRate, float smoothingMs = 50.0f) noexcept;
    void reset() noexcept;

    /// Process a mono audio block alongside the latest PitchFrame telemetry.
    void process(const float* mono,
                 int numSamples,
                 bool isVoiced,
                 float centsDeviation,
                 float rms,
                 ExpressionFrame& outFrame) noexcept;

    /// Normalized vibrato modulation [0.0, 1.0] derived from vibratoExtent.
    [[nodiscard]] float getNormalizedVibrato() const noexcept { return smoothedVibrato_; }

    /// Normalized vowel warmth [0.0, 1.0] (inverse of brightness / spectral tilt).
    [[nodiscard]] float getNormalizedWarmth() const noexcept { return smoothedWarmth_; }

private:
    double sampleRate_ = 44100.0;
    float smoothingMs_ = 50.0f;

    float smoothedAmp_ = 0.0f;
    float smoothedBright_ = 0.0f;
    float smoothedWarmth_ = 0.5f;
    float smoothedVibrato_ = 0.0f;
    float smoothedBreath_ = 0.0f;

    // Vibrato tracking over recent voiced blocks
    static constexpr int kCentsHistorySize = 32;
    std::array<float, kCentsHistorySize> centsHistory_ {};
    int centsWriteIdx_ = 0;
    int centsCount_ = 0;
    float lastSample_ = 0.0f;
    float lpState_ = 0.0f;
};

} // namespace Melodify
