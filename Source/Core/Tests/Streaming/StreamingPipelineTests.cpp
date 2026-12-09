#include <catch2/catch_test_macros.hpp>

#include "Streaming/StreamingPitchPipeline.h"

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <new>
#include <vector>

// ---------------------------------------------------------------------------
// Allocation probe: replaces global operator new/delete so tests can assert
// that a code path performs zero heap allocations.
// ---------------------------------------------------------------------------
namespace
{
std::atomic<bool> gAllocProbeActive { false };
std::atomic<long long> gAllocCount { 0 };

inline void noteAllocation() noexcept
{
    if (gAllocProbeActive.load(std::memory_order_relaxed))
        gAllocCount.fetch_add(1, std::memory_order_relaxed);
}

template <typename Fn>
long long countAllocations(Fn&& fn)
{
    gAllocCount.store(0, std::memory_order_relaxed);
    gAllocProbeActive.store(true, std::memory_order_relaxed);
    fn();
    gAllocProbeActive.store(false, std::memory_order_relaxed);
    return gAllocCount.load(std::memory_order_relaxed);
}
} // namespace

void* operator new(std::size_t size)
{
    noteAllocation();
    if (void* p = std::malloc(size == 0 ? 1 : size))
        return p;
    throw std::bad_alloc();
}

void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

void* operator new(std::size_t size, std::align_val_t alignment)
{
    noteAllocation();
    void* p = nullptr;
    const std::size_t align = static_cast<std::size_t>(alignment);
    if (posix_memalign(&p, align, size == 0 ? 1 : size) != 0)
        throw std::bad_alloc();
    return p;
}

void operator delete(void* p, std::align_val_t) noexcept { std::free(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { std::free(p); }

void* operator new[](std::size_t size, std::align_val_t alignment)
{
    return ::operator new(size, alignment);
}
void operator delete[](void* p, std::align_val_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { std::free(p); }

namespace
{

using namespace Melodify;

EngineConfiguration makeConfig(double sampleRate)
{
    EngineConfiguration cfg;
    cfg.sampleRate = sampleRate;
    cfg.minFrequencyHz = 65.0f;
    cfg.maxFrequencyHz = 1100.0f;
    cfg.confidenceThreshold = 0.5f; // permissive for synthetic sines
    cfg.noteOnThresholdMs = 25.0f;
    cfg.noteOffThresholdMs = 80.0f;
    cfg.minNoteDurationMs = 30.0f;
    return cfg;
}

// Fills `buffer` with a continuous sine, given the absolute sample index so
// phase stays continuous across blocks.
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

TEST_CASE("StreamingPitchPipeline detects a sustained note", "[streaming][integration]")
{
    constexpr double sr = 44100.0;
    constexpr int blockSize = 256;

    StreamingPitchPipeline pipeline;
    pipeline.prepare(sr, makeConfig(sr));

    std::vector<float> block(static_cast<size_t>(blockSize), 0.0f);
    NoteEvent events[32];
    int64_t sampleIndex = 0;

    bool sawNoteOn = false;
    int noteOnValue = -1;

    for (int b = 0; b < 120; ++b)
    {
        fillSine(block, sampleIndex, sr, 220.0f); // A3
        const int n = pipeline.process(block.data(), blockSize, events, 32);
        for (int i = 0; i < n; ++i)
        {
            if (events[i].isNoteOn())
            {
                sawNoteOn = true;
                noteOnValue = events[i].note;
            }
        }
    }

    REQUIRE(sawNoteOn);
    REQUIRE(noteOnValue == 57); // A3
    REQUIRE(pipeline.getCurrentNote() == 57);
}

TEST_CASE("StreamingPitchPipeline reconfiguration does not allocate",
          "[streaming][rt-safe]")
{
    constexpr double sr = 44100.0;
    constexpr int blockSize = 256;

    auto cfg = makeConfig(sr);
    StreamingPitchPipeline pipeline;
    pipeline.prepare(sr, cfg);

    std::vector<float> block(static_cast<size_t>(blockSize), 0.0f);
    NoteEvent events[32];

    // Warm up outside the probe: first re-prepare allocates nothing either, but
    // doing one pass guarantees all buffers exist before we measure.
    cfg.minFrequencyHz = 80.0f;
    pipeline.setConfiguration(cfg);
    (void) pipeline.process(block.data(), blockSize, events, 32);

    const long long allocations = countAllocations([&] {
        for (int i = 0; i < 200; ++i)
        {
            // Force the detector to recompute its period bounds every iteration.
            cfg.minFrequencyHz = (i % 2 == 0) ? 65.0f : 200.0f;
            pipeline.setConfiguration(cfg);
            (void) pipeline.process(block.data(), blockSize, events, 32);
        }
    });

    REQUIRE(allocations == 0);
}

TEST_CASE("StreamingPitchPipeline releases a held note when minFrequency excludes it",
          "[streaming][regression]")
{
    constexpr double sr = 44100.0;
    constexpr int blockSize = 256;
    constexpr float holdingHz = 220.0f; // A3

    auto cfg = makeConfig(sr);
    StreamingPitchPipeline pipeline;
    pipeline.prepare(sr, cfg);

    std::vector<float> block(static_cast<size_t>(blockSize), 0.0f);
    NoteEvent events[32];
    int64_t sampleIndex = 0;

    bool sawNoteOn = false;
    int noteOnValue = -1;

    // Hold A3 long enough to get a stable note and keep it active.
    for (int b = 0; b < 90; ++b)
    {
        fillSine(block, sampleIndex, sr, holdingHz);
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
    REQUIRE(pipeline.getCurrentNote() == 57); // still held

    // Raise minFrequency above the held pitch: the detector can no longer see
    // it, so the state machine must release the note instead of hanging.
    cfg.minFrequencyHz = 400.0f;
    pipeline.setConfiguration(cfg);

    bool sawNoteOff = false;
    for (int b = 0; b < 120; ++b)
    {
        fillSine(block, sampleIndex, sr, holdingHz);
        const int n = pipeline.process(block.data(), blockSize, events, 32);
        for (int i = 0; i < n; ++i)
            if (events[i].isNoteOff() && events[i].note == 57)
                sawNoteOff = true;
    }

    REQUIRE(sawNoteOff);
    REQUIRE(pipeline.getCurrentNote() == -1);
}
