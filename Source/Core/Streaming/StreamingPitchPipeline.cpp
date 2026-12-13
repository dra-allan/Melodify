#include "Streaming/StreamingPitchPipeline.h"

#include <algorithm>
#include <cstring>

namespace Melodify
{

void StreamingPitchPipeline::prepare(double sampleRate, const EngineConfiguration& config)
{
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    const int autoWindow = sampleRate_ > 50000.0 ? 4096 : 2048;
    windowSize_ = config.analysisWindowSize > 0 ? config.analysisWindowSize : autoWindow;
    windowSize_ = std::clamp(windowSize_, 256, 8192);
    hopSize_ = std::max(32, windowSize_ / 8);

    frameBuffer_.assign(static_cast<size_t>(windowSize_), 0.0f);
    frameFill_ = 0;
    streamSample_ = 0;
    lastConfidence_ = 0.0f;
    lastFrame_ = PitchFrame{};

    EngineConfiguration cfg = config;
    cfg.sampleRate = sampleRate_;
    cfg.validate();

    yinDetector_.prepare(cfg);
    noteStateMachine_.prepare(cfg);
    yinDetector_.reset();
    noteStateMachine_.reset();

    snapshotConfig(cfg);
    prepared_ = true;
}

void StreamingPitchPipeline::reset()
{
    yinDetector_.reset();
    noteStateMachine_.reset();
    frameFill_ = 0;
    streamSample_ = 0;
    lastConfidence_ = 0.0f;
    lastFrame_ = PitchFrame{};
}

void StreamingPitchPipeline::setConfiguration(const EngineConfiguration& config)
{
    if (!prepared_ || configMatches(config))
        return;

    // Both prepare() implementations only read scalar fields and resize within
    // existing capacity, so this is allocation-free.
    yinDetector_.prepare(config);
    noteStateMachine_.prepare(config);

    snapshotConfig(config);
}

int StreamingPitchPipeline::process(const float* mono, int numSamples,
                                    NoteEvent* events, int maxEvents) noexcept
{
    if (!prepared_ || mono == nullptr || events == nullptr
        || numSamples <= 0 || maxEvents <= 0)
        return 0;

    if (static_cast<int>(frameBuffer_.size()) < windowSize_)
        return 0;

    int count = 0;
    int pos = 0;

    while (pos < numSamples)
    {
        const int space = windowSize_ - frameFill_;
        const int chunk = std::min(space, numSamples - pos);

        std::copy_n(mono + pos, chunk, frameBuffer_.data() + frameFill_);

        frameFill_ += chunk;
        pos += chunk;
        streamSample_ += chunk;

        if (frameFill_ >= windowSize_)
        {
            const int64_t windowStart = streamSample_ - windowSize_;
            processWindow(windowStart, events, maxEvents, count);

            const int keep = windowSize_ - hopSize_;
            std::memmove(frameBuffer_.data(), frameBuffer_.data() + hopSize_,
                         static_cast<size_t>(keep) * sizeof(float));
            frameFill_ = keep;
        }
    }

    return count;
}

void StreamingPitchPipeline::processWindow(int64_t windowStart, NoteEvent* events,
                                           int maxEvents, int& count)
{
    AudioFrameMetadata metadata;
    metadata.sampleRate = sampleRate_;
    metadata.numSamples = windowSize_;
    metadata.samplePosition = windowStart;
    metadata.timestampSeconds = static_cast<double>(windowStart) / sampleRate_;

    PitchFrame frame;
    yinDetector_.process(frameBuffer_.data(), windowSize_, metadata, frame);
    frame.samplePosition = windowStart;

    lastConfidence_ = frame.confidence;
    lastFrame_ = frame;

    if (count < maxEvents)
        count += noteStateMachine_.update(frame, events + count, maxEvents - count);
}

void StreamingPitchPipeline::snapshotConfig(const EngineConfiguration& config) noexcept
{
    cfgSampleRate_ = config.sampleRate;
    cfgMinFreq_ = config.minFrequencyHz;
    cfgMaxFreq_ = config.maxFrequencyHz;
    cfgConfidence_ = config.confidenceThreshold;
    cfgYinThreshold_ = config.yinThreshold;
    cfgPitchSmoothing_ = config.pitchSmoothingMs;
    cfgNoteOn_ = config.noteOnThresholdMs;
    cfgNoteOff_ = config.noteOffThresholdMs;
    cfgMinDuration_ = config.minNoteDurationMs;
    cfgVelocitySens_ = config.velocitySensitivity;
    cfgVelocityOffset_ = config.velocityOffset;
    cfgMidiChannel_ = config.midiChannel;
    cfgReferenceA4Hz_ = config.referenceA4Hz;
    cfgPitchStickiness_ = config.pitchStickiness;
}

bool StreamingPitchPipeline::configMatches(const EngineConfiguration& config) const noexcept
{
    return cfgSampleRate_ == config.sampleRate
        && cfgMinFreq_ == config.minFrequencyHz
        && cfgMaxFreq_ == config.maxFrequencyHz
        && cfgConfidence_ == config.confidenceThreshold
        && cfgYinThreshold_ == config.yinThreshold
        && cfgPitchSmoothing_ == config.pitchSmoothingMs
        && cfgNoteOn_ == config.noteOnThresholdMs
        && cfgNoteOff_ == config.noteOffThresholdMs
        && cfgMinDuration_ == config.minNoteDurationMs
        && cfgVelocitySens_ == config.velocitySensitivity
        && cfgVelocityOffset_ == config.velocityOffset
        && cfgMidiChannel_ == config.midiChannel
        && cfgReferenceA4Hz_ == config.referenceA4Hz
        && cfgPitchStickiness_ == config.pitchStickiness;
}

} // namespace Melodify
