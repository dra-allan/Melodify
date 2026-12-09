#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <vector>
#include <algorithm>

namespace Melodify
{

/**
 * @brief Lock-free ring buffer for audio thread.
 * Single-producer (processBlock), single-consumer (engine processing).
 * No locks, no allocation after construction.
 */
class RingBuffer
{
public:
    explicit RingBuffer(int capacity) : buffer(capacity, 0.0f), capacity(capacity) {}

    ~RingBuffer() = default;

    // Non-copyable, movable
    RingBuffer(const RingBuffer&) = delete;
    RingBuffer& operator=(const RingBuffer&) = delete;
    RingBuffer(RingBuffer&&) = default;
    RingBuffer& operator=(RingBuffer&&) = default;

    /**
     * @brief Push samples into the buffer (producer: processBlock).
     * @return Number of samples actually written.
     */
    int push(const float* data, int numSamples)
    {
        int written = 0;
        while (written < numSamples)
        {
            const int space = capacity - size.load(std::memory_order_acquire);
            if (space == 0) break;

            const int chunk = std::min(numSamples - written, space);
            const int writePos = writePos_.load(std::memory_order_relaxed);

            const int firstChunk = std::min(chunk, capacity - writePos);
            std::copy_n(data + written, firstChunk, buffer.data() + writePos);
            if (firstChunk < chunk)
                std::copy_n(data + written + firstChunk, chunk - firstChunk, buffer.data());

            writePos_.store((writePos + chunk) % capacity, std::memory_order_release);
            size.fetch_add(chunk, std::memory_order_release);
            written += chunk;
        }
        return written;
    }

    /**
     * @brief Peek at available samples without consuming (consumer: engine).
     * @return Pointer to contiguous readable region, and number of samples.
     */
    std::pair<const float*, int> peek(int minSamples) const noexcept
    {
        const int avail = size.load(std::memory_order_acquire);
        if (avail < minSamples) return { nullptr, 0 };

        const int readPos = readPos_.load(std::memory_order_relaxed);
        const int contiguous = std::min(avail, capacity - readPos);
        return { buffer.data() + readPos, contiguous };
    }

    /**
     * @brief Consume samples after processing (consumer: engine).
     */
    void pop(int numSamples) noexcept
    {
        const int readPos = readPos_.load(std::memory_order_relaxed);
        readPos_.store((readPos + numSamples) % capacity, std::memory_order_release);
        size.fetch_sub(numSamples, std::memory_order_release);
    }

    int size() const noexcept { return size.load(std::memory_order_acquire); }
    int capacity() const noexcept { return capacity; }
    bool empty() const noexcept { return size.load(std::memory_order_acquire) == 0; }

    void clear() noexcept
    {
        writePos_.store(0, std::memory_order_relaxed);
        readPos_.store(0, std::memory_order_relaxed);
        size.store(0, std::memory_order_release);
    }

private:
    std::vector<float> buffer;
    const int capacity;

    std::atomic<int> writePos_{0};
    std::atomic<int> readPos_{0};
    std::atomic<int> size_{0};
};

/**
 * @brief Engine configuration snapshot for audio thread.
 * Immutable after construction; rebuilt on parameter changes (message thread only).
 */
struct EngineConfigSnapshot
{
    float minFrequencyHz = 65.0f;
    float maxFrequencyHz = 1100.0f;
    float confidenceThreshold = 0.80f;
    float noteOnThresholdMs = 25.0f;
    float noteOffThresholdMs = 80.0f;
    float minNoteDurationMs = 30.0f;
    float velocitySensitivity = 1.0f;
    int midiChannel = 1;
    double sampleRate = 48000.0;
    int maxBlockSize = 1024;
    int windowSize = 2048;
    int hopSize = 256;
};

/**
 * @brief Thread-safe parameter bridge.
 * Message thread updates atomics; audio thread reads via load().
 */
class AtomicParameters
{
public:
    AtomicParameters() = default;

    void updateFromAPVTS(const juce::AudioProcessorValueTreeState& apvts)
    {
        confidenceThreshold.store(apvts.getRawParameterValue("confidenceThreshold")->load());
        velocitySensitivity.store(apvts.getRawParameterValue("velocitySensitivity")->load());
    }

    float getConfidenceThreshold() const noexcept { return confidenceThreshold.load(); }
    float getVelocitySensitivity() const noexcept { return velocitySensitivity.load(); }

private:
    std::atomic<float> confidenceThreshold{0.80f};
    std::atomic<float> velocitySensitivity{1.0f};
};

} // namespace Melodify