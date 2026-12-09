// Latency probe for Melodify streaming pipeline.
// Measures onset latency for (windowSize, noteOnThresholdMs) configs and false
// positives on noise-only input. JUCE-free; links MelodifyCore only.
//
// Usage: latency_probe [--noise] [--window 2048] [--note-on 25] [--min-freq 65]

#include "Streaming/StreamingPitchPipeline.h"
#include "Events/EngineConfiguration.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <random>
#include <vector>

using namespace Melodify;

struct Config
{
    int windowSize = 2048;
    float noteOnThresholdMs = 25.0f;
    float minFrequencyHz = 65.0f;
    bool noiseOnly = false;
};

static Config parseArgs(int argc, char** argv)
{
    Config c;
    for (int i = 1; i < argc; ++i)
    {
        if (strcmp(argv[i], "--window") == 0 && i + 1 < argc)
            c.windowSize = std::atoi(argv[++i]);
        else if (strcmp(argv[i], "--note-on") == 0 && i + 1 < argc)
            c.noteOnThresholdMs = std::atof(argv[++i]);
        else if (strcmp(argv[i], "--min-freq") == 0 && i + 1 < argc)
            c.minFrequencyHz = std::atof(argv[++i]);
        else if (strcmp(argv[i], "--noise") == 0)
            c.noiseOnly = true;
    }
    return c;
}

static void printConfig(const Config& c)
{
    std::printf("  window=%d  noteOn=%.1fms  minFreq=%.0fHz  mode=%s\n",
                c.windowSize, c.noteOnThresholdMs, c.minFrequencyHz,
                c.noiseOnly ? "noise" : "tone");
}

static int runNoiseTest(const Config& cfg, double sampleRate, int maxEventsTotal)
{
    EngineConfiguration e;
    e.sampleRate = sampleRate;
    e.minFrequencyHz = cfg.minFrequencyHz;
    e.maxFrequencyHz = 2000.0f;
    e.confidenceThreshold = 0.80f;
    e.yinThreshold = 0.15f;
    e.noteOnThresholdMs = cfg.noteOnThresholdMs;
    e.noteOffThresholdMs = 80.0f;
    e.minNoteDurationMs = 30.0f;
    e.analysisWindowSize = cfg.windowSize;
    e.validate();

    StreamingPitchPipeline pipeline;
    pipeline.prepare(sampleRate, e);

    std::mt19937 rng(12345);
    std::normal_distribution<float> dist(0.0f, 0.15f);

    const int hop = pipeline.getHopSize();
    std::vector<float> buffer(static_cast<size_t>(hop));
    NoteEvent events[32];

    int remaining = static_cast<int>(sampleRate * 2.0); // 2s of noise
    int falseOns = 0;

    while (remaining > 0)
    {
        const int n = std::min(hop, remaining);
        for (int i = 0; i < n; ++i)
            buffer[static_cast<size_t>(i)] = dist(rng);
        remaining -= n;

        const int count = pipeline.process(buffer.data(), n, events, 32);
        for (int k = 0; k < count; ++k)
            if (events[k].isNoteOn())
                ++falseOns;
    }

    return falseOns;
}

static double runToneTest(const Config& cfg, double sampleRate)
{
    constexpr float toneHz = 220.0f; // A3, within default 65-1100Hz
    // Ensure minFrequencyHz allows 220Hz
    if (cfg.minFrequencyHz > toneHz)
    {
        std::fprintf(stderr, "  ERROR: minFrequency %.0f > tone %.0f Hz\n",
                     cfg.minFrequencyHz, toneHz);
        return -1.0;
    }

    EngineConfiguration e;
    e.sampleRate = sampleRate;
    e.minFrequencyHz = cfg.minFrequencyHz;
    e.maxFrequencyHz = 2000.0f;
    e.confidenceThreshold = 0.80f;
    e.yinThreshold = 0.15f;
    e.noteOnThresholdMs = cfg.noteOnThresholdMs;
    e.noteOffThresholdMs = 80.0f;
    e.minNoteDurationMs = 30.0f;
    e.analysisWindowSize = cfg.windowSize;
    e.validate();

    StreamingPitchPipeline pipeline;
    pipeline.prepare(sampleRate, e);

    const int hop = pipeline.getHopSize();
    std::vector<float> buffer(static_cast<size_t>(hop));
    NoteEvent events[32];

    int64_t sampleIndex = 0;
    // Start with 500ms silence, then 220Hz tone
    int remaining = static_cast<int>(sampleRate * 2.5); // 2.5s total
    const int silenceSamples = static_cast<int>(sampleRate * 0.5);
    int firstToneSample = silenceSamples;
    double latencyMs = -1.0;

    while (remaining > 0)
    {
        const int n = std::min(hop, remaining);
        bool inTone = (sampleIndex >= firstToneSample);
        for (int i = 0; i < n; ++i)
        {
            if (inTone)
            {
                const double t = static_cast<double>(sampleIndex + i - firstToneSample) / sampleRate;
                buffer[static_cast<size_t>(i)] = 0.5f * static_cast<float>(std::sin(2.0 * M_PI * toneHz * t));
            }
            else
            {
                buffer[static_cast<size_t>(i)] = 0.0f;
            }
        }
        sampleIndex += n;
        remaining -= n;

        const int count = pipeline.process(buffer.data(), n, events, 32);
        for (int k = 0; k < count; ++k)
        {
            if (events[k].isNoteOn() && latencyMs < 0.0)
            {
                // Emission time = eventSample (window start) + windowSize
                // Latency = emission - firstToneSample
                int64_t emissionSample = events[k].eventSample + cfg.windowSize;
                latencyMs = static_cast<double>(emissionSample - firstToneSample) / sampleRate * 1000.0;
            }
        }
    }

    return latencyMs;
}

int main(int argc, char** argv)
{
    const Config cfg = parseArgs(argc, argv);
    constexpr double sampleRate = 44100.0;

    std::printf("=== latency_probe ===\n");
    printConfig(cfg);

    if (cfg.noiseOnly)
    {
        int falseOns = runNoiseTest(cfg, sampleRate, 1000);
        std::printf("  false note-ons: %d\n", falseOns);
    }
    else
    {
        double latencyMs = runToneTest(cfg, sampleRate);
        if (latencyMs >= 0.0)
            std::printf("  onset latency: %.2f ms\n", latencyMs);
        else
            std::printf("  FAILED\n");
    }

    return 0;
}
