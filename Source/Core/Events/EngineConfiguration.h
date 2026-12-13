#pragma once

#include <string>
#include <vector>
#include <cstdint>

namespace Melodify
{

/**
 * @brief Central configuration for the Melodify engine.
 *
 * All parameters are externally controllable (UI, preset, automation).
 * The engine reads these atomically from the audio thread.
 */
struct EngineConfiguration
{
    // --- Audio input ---
    float inputGainDb = 0.0f;           ///< Input gain in dB [-48, +24]
    float highPassFreq = 80.0f;         ///< High-pass filter cutoff Hz [20, 200]
    float noiseGateDb = -60.0f;         ///< Noise gate threshold dB [-100, -20]
    bool enableNoiseGate = false;       ///< Enable noise gating

    // --- Pitch detection range ---
    float minFrequencyHz = 65.0f;       ///< Minimum detectable frequency Hz [40, 200]
    float maxFrequencyHz = 1100.0f;     ///< Maximum detectable frequency Hz [800, 2000]

    // --- Pitch detection quality ---
    float confidenceThreshold = 0.60f;  ///< Minimum confidence [0.0, 1.0]
    float yinThreshold = 0.17f;         ///< YIN CMNDF dip threshold [0.10, 0.28] (1 - this = periodicity gate)
    float pitchSmoothingMs = 30.0f;     ///< Temporal smoothing window ms [0, 100]

    // --- Note lifecycle ---
    float noteOnThresholdMs = 25.0f;    ///< Stable pitch confirmation window ms [5, 100]
    float noteOffThresholdMs = 80.0f;   ///< Note release detection window ms [20, 500]
    float minNoteDurationMs = 30.0f;    ///< Minimum note length ms [10, 200]
    float hysteresisMs = 15.0f;         ///< Note transition hysteresis ms [0, 50]

    // --- Velocity ---
    float velocitySensitivity = 0.75f;  ///< Velocity response curve [0.1, 2.0]
    int velocityOffset = 0;             ///< Velocity offset [-32, +32]

    // --- MIDI ---
    int midiChannel = 1;                ///< Output MIDI channel [1, 16]
    int transposeSemitones = 0;         ///< Global transpose [-24, +24]
    int pitchBendRangeSemitones = 2;    ///< Pitch bend range in semitones [0, 24]

    // --- Scale / Harmony ---
    bool enableScaleLock = false;       ///< Quantize to scale
    float pitchStickiness = 70.0f;      ///< Pitch hold stickiness [0, 100]%
    std::string scaleName = "chromatic";///< Scale identifier
    int scaleRoot = 60;                 ///< Scale root MIDI note [0, 127]
    float referenceA4Hz = 440.0f;       ///< Concert A4 reference tuning Hz [430, 450]
    bool enableHarmony = false;         ///< Enable harmony generation
    std::vector<int> harmonyIntervals;  ///< Harmony intervals in semitones

    // --- Expression ---
    bool enableExpression = false;      ///< Enable vocal expression engine
    float expressionSmoothingMs = 50.0f;///< Expression smoothing ms [0, 500]

    // --- Latency / performance ---
    int preferredBlockSize = 256;       ///< Preferred audio block size
    int maxBlockSize = 1024;            ///< Maximum block size for allocation
    int analysisWindowSize = 0;         ///< Fixed analysis window samples (0 = auto: 2048, 4096 above 50 kHz)
    double sampleRate = 44100.0;        ///< Current sample rate

    // --- MIDI output ---
    std::string midiOutputName;         ///< Target MIDI output (empty = first available)
    bool sendToVirtualPort = true;      ///< Create/send to virtual MIDI port
    bool enableMidiThru = false;        ///< Pass incoming MIDI through

    // --- Voice profile ---
    std::string voiceProfile;           ///< Calibration profile name

    void validate() noexcept
    {
        // Clamp to sensible bounds
        if (minFrequencyHz < 40.0f) minFrequencyHz = 40.0f;
        if (maxFrequencyHz > 2000.0f) maxFrequencyHz = 2000.0f;
        if (confidenceThreshold < 0.0f) confidenceThreshold = 0.0f;
        if (confidenceThreshold > 1.0f) confidenceThreshold = 1.0f;
        if (inputGainDb < -48.0f) inputGainDb = -48.0f;
        if (inputGainDb > 24.0f) inputGainDb = 24.0f;
        if (yinThreshold < 0.10f) yinThreshold = 0.10f;
        if (yinThreshold > 0.28f) yinThreshold = 0.28f;
        if (pitchSmoothingMs < 0.0f) pitchSmoothingMs = 0.0f;
        if (pitchSmoothingMs > 100.0f) pitchSmoothingMs = 100.0f;
        if (noteOnThresholdMs < 5.0f) noteOnThresholdMs = 5.0f;
        if (noteOffThresholdMs < 20.0f) noteOffThresholdMs = 20.0f;
        if (velocitySensitivity < 0.1f) velocitySensitivity = 0.1f;
        if (velocitySensitivity > 2.0f) velocitySensitivity = 2.0f;
        if (midiChannel < 1) midiChannel = 1;
        if (midiChannel > 16) midiChannel = 16;
        if (pitchBendRangeSemitones < 0) pitchBendRangeSemitones = 0;
        if (pitchBendRangeSemitones > 24) pitchBendRangeSemitones = 24;
        if (referenceA4Hz < 430.0f) referenceA4Hz = 430.0f;
        if (referenceA4Hz > 450.0f) referenceA4Hz = 450.0f;
    }

    [[nodiscard]] EngineConfiguration withDefaults() const noexcept
    {
        EngineConfiguration cfg = *this;
        cfg.validate();
        return cfg;
    }
};

} // namespace Melodify