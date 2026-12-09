#include <catch2/catch_test_macros.hpp>

#include "Streaming/StreamingPitchPipeline.h"

#include <cmath>
#include <cstdint>
#include <vector>

namespace
{

using namespace Melodify;

EngineConfiguration makeBlockSizeConfig(double sampleRate)
{
    EngineConfiguration cfg;
    cfg.sampleRate = sampleRate;
    cfg.minFrequencyHz = 65.0f;
    cfg.maxFrequencyHz = 1100.0f;
    cfg.confidenceThreshold = 0.5f;
    cfg.noteOnThresholdMs = 25.0f;
    cfg.noteOffThresholdMs = 80.0f;
    cfg.minNoteDurationMs = 30.0f;
    return cfg;
}

void fillSine(std::vector<float>& buffer, int64_t& sampleIndex,
              double sampleRate, float frequencyHz, float amplitude = 0.5f)
{
    for (size_t i = 0; i < buffer.size(); ++i)
    {
        const double t = static_cast<double>(sampleIndex + static_cast<int64_t>(i)) / sampleRate;
        buffer[i] = amplitude * static_cast<float>(std::sin(2.0 * M_PI * frequencyHz * t));
    }
    sampleIndex += static_cast<int64_t>(buffer.size());
}

} // namespace

TEST_CASE("StreamingPitchPipeline detects notes across block sizes 64-1024",
          "[streaming][block-size]")
{
    for (const int blockSize : { 64, 128, 256, 512, 1024 })
    {
        INFO("block size = " << blockSize);

        constexpr double sr = 44100.0;
        auto cfg = makeBlockSizeConfig(sr);

        StreamingPitchPipeline pipeline;
        pipeline.prepare(sr, cfg);

        std::vector<float> block(static_cast<size_t>(blockSize), 0.0f);
        NoteEvent events[32];
        int64_t sampleIndex = 0;

        bool sawNoteOn = false;
        int noteOnValue = -1;

        // Enough blocks to cover the analysis window + confirmation for every size.
        const int blocks = (44100 * 2) / blockSize; // ~2 seconds of audio
        for (int b = 0; b < blocks; ++b)
        {
            fillSine(block, sampleIndex, sr, 220.0f); // A3
            const int n = pipeline.process(block.data(), blockSize, events, 32);
            for (int i = 0; i < n; ++i)
                if (events[i].isNoteOn())
                {
                    sawNoteOn = true;
                    noteOnValue = events[i].note;
                }
        }

        REQUIRE(sawNoteOn);
        REQUIRE(noteOnValue == 57);
    }
}

TEST_CASE("StreamingPitchPipeline detects notes at 96 kHz (4096 window)",
          "[streaming][block-size]")
{
    constexpr double sr = 96000.0;
    constexpr int blockSize = 256;

    auto cfg = makeBlockSizeConfig(sr);
    StreamingPitchPipeline pipeline;
    pipeline.prepare(sr, cfg);

    REQUIRE(pipeline.getWindowSize() == 4096);

    std::vector<float> block(static_cast<size_t>(blockSize), 0.0f);
    NoteEvent events[32];
    int64_t sampleIndex = 0;

    bool sawNoteOn = false;
    int noteOnValue = -1;

    for (int b = 0; b < 400; ++b)
    {
        fillSine(block, sampleIndex, sr, 220.0f);
        const int n = pipeline.process(block.data(), blockSize, events, 32);
        for (int i = 0; i < n; ++i)
            if (events[i].isNoteOn())
            {
                sawNoteOn = true;
                noteOnValue = events[i].note;
            }
    }

    REQUIRE(sawNoteOn);
    REQUIRE(noteOnValue == 57);
}
