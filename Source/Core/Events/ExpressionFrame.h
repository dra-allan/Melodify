#pragma once

#include <cstdint>

namespace Melodify
{

/**
 * @brief Expressive vocal features extracted independently from pitch.
 *
 * Produced by the Vocal Expression Engine (later milestone).
 * Frame-aligned with PitchFrame timestamps.
 */
struct ExpressionFrame
{
    // --- Amplitude / dynamics ---
    float amplitude = 0.0f;         ///< Overall amplitude envelope [0.0, 1.0]
    float velocity = 0.0f;          ///< Instantaneous velocity estimate [0.0, 1.0]
    float dynamicSlope = 0.0f;      ///< Rate of amplitude change

    // --- Vibrato ---
    float vibratoRate = 0.0f;       ///< Vibrato rate in Hz (0 = none)
    float vibratoExtent = 0.0f;     ///< Vibrato extent in cents
    float vibratoJitter = 0.0f;     ///< Cycle-to-cycle rate variation

    // --- Timbre / spectral ---
    float brightness = 0.0f;        ///< Normalized spectral centroid [0.0, 1.0]
    float spectralTilt = 0.0f;      ///< High/low frequency energy ratio
    float harmonicRatio = 0.0f;     ///< Harmonic-to-noise ratio [0.0, 1.0]

    // --- Breath / vocal onsets ---
    float breathIntensity = 0.0f;   ///< Breath noise detection [0.0, 1.0]
    float onsetSharpness = 0.0f;    ///< Attack transient sharpness

    // --- Vowel / formant (future) ---
    float formant1 = 0.0f;          ///< First formant frequency (normalized)
    float formant2 = 0.0f;          ///< Second formant frequency (normalized)
    int vowelClass = -1;            ///< Discrete vowel classification (-1 = unknown)

    // --- Timing ---
    double timestampSeconds = 0.0;
    int64_t samplePosition = 0;
    int midiChannel = 1;

    void reset() noexcept { *this = ExpressionFrame{}; }
};

} // namespace Melodify