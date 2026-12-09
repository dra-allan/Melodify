#pragma once

#include <cstdint>

namespace Melodify
{

/**
 * @brief Metadata accompanying each audio processing frame.
 *
 * Carried alongside raw audio buffers through the processing pipeline.
 * Provides context for pitch detection and downstream engines.
 */
struct AudioFrameMetadata
{
    double timestampSeconds = 0.0;    ///< Seconds since stream start
    int64_t samplePosition = 0;       ///< Sample index at frame start
    int numSamples = 0;               ///< Number of samples in this frame
    int numChannels = 1;              ///< Channel count (1 = mono, 2 = stereo)
    double sampleRate = 44100.0;      ///< Sample rate in Hz

    // Signal quality
    float inputRms = 0.0f;            ///< RMS of input frame [0.0, 1.0]
    float inputPeak = 0.0f;           ///< Peak amplitude [0.0, 1.0]
    bool isClipping = false;          ///< True if any sample >= 1.0
    bool isSilent = false;            ///< True if RMS below silence threshold

    // Channel info (for stereo)
    float leftRms = 0.0f;
    float rightRms = 0.0f;

    // Calibration state
    bool isCalibrated = false;        ///< True after input calibration completes
    float calibrationGain = 1.0f;     ///< Applied calibration gain

    void reset() noexcept { *this = AudioFrameMetadata{}; }
};

} // namespace Melodify