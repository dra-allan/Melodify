#include <catch2/catch_test_macros.hpp>

#include "Streaming/StreamingPitchPipeline.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

namespace
{

using namespace Melodify;

EngineConfiguration makeSensitivityConfig()
{
    EngineConfiguration cfg;
    cfg.sampleRate = 44100.0;
    cfg.minFrequencyHz = 65.0f;
    cfg.maxFrequencyHz = 1100.0f;
    cfg.confidenceThreshold = 0.80f;   // unchanged final gate
    cfg.yinThreshold = 0.15f;          // knob default (matches previous hardcode)
    cfg.noteOnThresholdMs = 25.0f;
    cfg.noteOffThresholdMs = 80.0f;
    cfg.minNoteDurationMs = 30.0f;
    return cfg;
}

struct DetectionStats
{
    int windows = 0;        // analysis windows observed
    int voiced = 0;         // windows YIN reported as voiced
    int correct = 0;        // voiced windows within 5% of 220 Hz
    int noteOns = 0;        // emitted note-on events
};

// Feed 220 Hz + white noise and measure detection density. Blocks are the hop
// size so each process() call advances roughly one analysis window, letting us
// read isLastVoiced()/getLastFrequencyHz() per window. The seed is fixed so
// every threshold sees the same noise.
DetectionStats runNoisyTone(float yinThreshold, float noiseSigma, double seconds)
{
    constexpr float targetHz = 220.0f;
    auto cfg = makeSensitivityConfig();
    cfg.yinThreshold = yinThreshold;

    StreamingPitchPipeline pipeline;
    pipeline.prepare(cfg.sampleRate, cfg);

    const int hop = pipeline.getHopSize();

    std::mt19937 rng(42);
    std::normal_distribution<float> dist(0.0f, noiseSigma);

    std::vector<float> buffer(static_cast<size_t>(hop), 0.0f);
    NoteEvent events[32];

    DetectionStats stats;
    int64_t sampleIndex = 0;
    int remaining = static_cast<int>(cfg.sampleRate * seconds);

    while (remaining > 0)
    {
        const int n = std::min(hop, remaining);
        for (int i = 0; i < n; ++i)
        {
            const double t = static_cast<double>(sampleIndex + i) / cfg.sampleRate;
            const float tone = 0.5f * static_cast<float>(std::sin(2.0 * M_PI * targetHz * t));
            const float noise = noiseSigma > 0.0f ? dist(rng) : 0.0f;
            buffer[static_cast<size_t>(i)] = tone + noise;
        }
        sampleIndex += n;
        remaining -= n;

        const int count = pipeline.process(buffer.data(), n, events, 32);
        for (int k = 0; k < count; ++k)
            if (events[k].isNoteOn())
                ++stats.noteOns;

        // Skip the initial fill; count a window once we have a full frame.
        if (pipeline.getStreamPosition() >= pipeline.getWindowSize())
        {
            ++stats.windows;
            if (pipeline.isLastVoiced())
            {
                ++stats.voiced;
                const float hz = pipeline.getLastFrequencyHz();
                if (std::abs(hz - targetHz) <= 0.05f * targetHz)
                    ++stats.correct;
            }
        }
    }

    return stats;
}

} // namespace

TEST_CASE("Noise-only input emits no notes at default sensitivity", "[sensitivity]")
{
    auto cfg = makeSensitivityConfig();

    StreamingPitchPipeline pipeline;
    pipeline.prepare(cfg.sampleRate, cfg);

    std::mt19937 rng(1234);
    std::normal_distribution<float> dist(0.0f, 0.2f);

    std::vector<float> buffer(512, 0.0f);
    NoteEvent events[32];
    int noteOns = 0;

    for (int b = 0; b < 200; ++b)
    {
        for (auto& s : buffer)
            s = dist(rng);

        const int count = pipeline.process(buffer.data(), 512, events, 32);
        for (int k = 0; k < count; ++k)
            if (events[k].isNoteOn())
                ++noteOns;
    }

    REQUIRE(noteOns == 0);
}

TEST_CASE("Clean 220 Hz tone is detected on pitch at default sensitivity", "[sensitivity]")
{
    const auto stats = runNoisyTone(0.15f, 0.0f, 1.5);
    REQUIRE(stats.voiced > 0);
    REQUIRE(stats.correct == stats.voiced);   // every voiced window is on pitch
}

TEST_CASE("Raising sensitivity accepts a noisier tone without dropping clean ones",
          "[sensitivity]")
{
    // A moderately noisy tone (SNR low enough that a strict dip threshold
    // rejects most windows) must be detected more with a permissive threshold.
    // Within the 0.10-0.20 band the knob is monotonic: higher = more sensitive.
    const auto strict    = runNoisyTone(0.10f, 0.12f, 1.5);
    const auto permissive = runNoisyTone(0.20f, 0.12f, 1.5);

    REQUIRE(strict.voiced < permissive.voiced);
    REQUIRE(permissive.voiced == permissive.windows);   // permissive keeps the tone
    // A few edge windows during the initial fill can land off pitch; require the
    // overwhelming majority of voiced windows to be on pitch.
    REQUIRE(permissive.correct * 100 >= permissive.voiced * 95);
}
