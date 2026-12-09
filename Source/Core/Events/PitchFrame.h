#pragma once

#include <cstdint>

namespace Melodify
{

/**
 * @brief A single pitch-analysis frame produced by the Pitch Intelligence Engine.
 *
 * Timing convention: timestamps are seconds since stream start (double);
 * sample positions are int64_t samples at the current sample rate. Both are
 * set by the audio processing path; the audio thread is the sole producer.
 *
 * Real-time notes: trivially copyable POD-style struct; safe to pass through
 * lock-free FIFOs between the audio thread and message thread.
 */
struct PitchFrame
{
    // --- Frequency information ---
    double frequencyHz = 0.0;      ///< Detected fundamental frequency in Hz (0 = none)
    int midiNote = -1;             ///< Nearest MIDI note (60 = middle C); -1 = no pitch
    float centsDeviation = 0.0f;   ///< Deviation from the nearest semitone, in cents [-50, +50]

    // --- Detection quality ---
    float confidence = 0.0f;       ///< Detector confidence in [0.0, 1.0]
    float stability = 0.0f;        ///< Temporal pitch stability in [0.0, 1.0]
    bool isVoiced = false;         ///< True when a reliable pitch is present
    bool isStable = false;         ///< True when pitch held stable for the confirmation window

    // --- Dynamics ---
    float rms = 0.0f;              ///< Frame RMS amplitude [0.0, 1.0]
    float velocity = 0.0f;         ///< Estimated MIDI velocity in [0.0, 1.0]

    // --- Timbre (for the future expression engine) ---
    float spectralCentroid = 0.0f; ///< Spectral centroid in Hz (brightness indicator)
    float spectralFlatness = 0.0f; ///< Spectral flatness in [0.0, 1.0] (tonality indicator)

    // --- Vibrato ---
    float vibratoRate = 0.0f;      ///< Vibrato rate in Hz (0 = none detected)
    float vibratoExtent = 0.0f;    ///< Vibrato extent in cents

    // --- Timing ---
    double timestampSeconds = 0.0; ///< Seconds since stream start
    int64_t samplePosition = 0;    ///< Sample index in the audio stream
    int midiChannel = 1;           ///< Destination MIDI channel [1, 16]

    /// Returns true when this frame carries a usable pitch estimate.
    [[nodiscard]] bool hasPitch() const noexcept { return isVoiced && frequencyHz > 0.0; }

    /// Resets every field to its default state (used between buffers/voices).
    void reset() noexcept { *this = PitchFrame{}; }
};

} // namespace Melodify