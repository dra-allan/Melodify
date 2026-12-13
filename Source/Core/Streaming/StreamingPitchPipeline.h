#pragma once

#include "Events/PitchFrame.h"
#include "Events/NoteEvent.h"
#include "Events/AudioFrameMetadata.h"
#include "Events/EngineConfiguration.h"
#include "Pitch/YinDetector.h"
#include "Notes/NoteStateMachine.h"

#include <cstdint>
#include <vector>

namespace Melodify
{

/**
 * @brief JUCE-independent streaming pitch-to-note pipeline.
 *
 * Owns the sliding analysis window and drives the YIN detector and note state
 * machine. Everything is sized up front by prepare(), so both process() and
 * setConfiguration() are safe to call from the audio thread:
 *
 *   - no allocation in process()
 *   - no allocation in setConfiguration() (YIN is pre-sized for the lowest
 *     allowed pitch, so a later minFrequency change only resizes in place)
 *
 * process() returns note events with absolute stream sample positions; the host
 * adapter converts them to block-relative MIDI offsets.
 */
class StreamingPitchPipeline
{
public:
    StreamingPitchPipeline() = default;

    /// Allocation allowed here (message thread). Sizes all buffers.
    void prepare(double sampleRate, const EngineConfiguration& config);

    /// Reset detector and note state; keep allocations.
    void reset();

    /**
     * @brief Apply a new configuration from the audio thread.
     *
     * Allocation-free. Expected to receive the same sample rate the pipeline
     * was prepared with (config.sampleRate is read by the pitch detector).
     */
    void setConfiguration(const EngineConfiguration& config);

    /**
     * @brief Feed mono audio and collect note events.
     * @param mono        Mono samples (numSamples)
     * @param numSamples  Number of samples in this block
     * @param events      Caller-owned output buffer (fixed capacity)
     * @param maxEvents   Capacity of @p events
     * @return Number of events written (0..maxEvents)
     */
    int process(const float* mono, int numSamples,
                NoteEvent* events, int maxEvents) noexcept;

    [[nodiscard]] int64_t getStreamPosition() const noexcept { return streamSample_; }
    [[nodiscard]] int getWindowSize() const noexcept { return windowSize_; }
    [[nodiscard]] int getHopSize() const noexcept { return hopSize_; }
    [[nodiscard]] double getSampleRate() const noexcept { return sampleRate_; }
    [[nodiscard]] int getCurrentNote() const noexcept { return noteStateMachine_.getCurrentNote(); }
    [[nodiscard]] float getLastConfidence() const noexcept { return lastConfidence_; }
    [[nodiscard]] float getLastRms() const noexcept { return lastFrame_.rms; }
    [[nodiscard]] float getLastFrequencyHz() const noexcept { return lastFrame_.frequencyHz; }
    [[nodiscard]] float getLastCents() const noexcept { return lastFrame_.centsDeviation; }
    [[nodiscard]] float getLastVelocity() const noexcept { return lastFrame_.velocity; }
    [[nodiscard]] bool isLastVoiced() const noexcept { return lastFrame_.isVoiced; }
    [[nodiscard]] int getNoteOnCount() const noexcept { return noteStateMachine_.getNoteOnCount(); }
    [[nodiscard]] int getNoteOffCount() const noexcept { return noteStateMachine_.getNoteOffCount(); }
    [[nodiscard]] bool isPrepared() const noexcept { return prepared_; }

private:
    void processWindow(int64_t windowStart, NoteEvent* events, int maxEvents, int& count);
    void snapshotConfig(const EngineConfiguration& config) noexcept;
    [[nodiscard]] bool configMatches(const EngineConfiguration& config) const noexcept;

    double sampleRate_ = 44100.0;
    int windowSize_ = 2048;
    int hopSize_ = 256;

    std::vector<float> frameBuffer_;
    int frameFill_ = 0;
    int64_t streamSample_ = 0;
    float lastConfidence_ = 0.0f;
    PitchFrame lastFrame_;
    bool prepared_ = false;

    // Scalar snapshot used for change detection (avoids copying the string /
    // vector members of EngineConfiguration on the audio thread).
    double cfgSampleRate_ = -1.0;
    float cfgMinFreq_ = -1.0f;
    float cfgMaxFreq_ = -1.0f;
    float cfgConfidence_ = -1.0f;
    float cfgYinThreshold_ = -1.0f;
    float cfgPitchSmoothing_ = -1.0f;
    float cfgNoteOn_ = -1.0f;
    float cfgNoteOff_ = -1.0f;
    float cfgMinDuration_ = -1.0f;
    float cfgVelocitySens_ = -1.0f;
    int cfgVelocityOffset_ = 0;
    int cfgMidiChannel_ = -1;
    float cfgReferenceA4Hz_ = 440.0f;
    float cfgPitchStickiness_ = 70.0f;

    YinDetector yinDetector_;
    NoteStateMachine noteStateMachine_;
};

} // namespace Melodify
