#pragma once

#include "Neural/NeuralEngine.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace Melodify
{

/**
 * @brief Turns a batch neural transcriber into a live stream.
 *
 * Audio is pushed in from the realtime thread into a lock-free ring buffer.
 * A worker thread copies the trailing window, runs the neural model over it
 * and diffs the result against the notes it has already announced. New notes
 * become note-on events, notes that stop being detected become note-off
 * events.
 *
 * The neural models are offline: expect one to three seconds of detection
 * latency depending on the engine. The DSP path remains available for
 * low-latency playing.
 */
struct NeuralEvent
{
    int64_t sample = 0;   ///< Absolute stream sample of the onset / release
    int note = 60;
    int velocity = 96;
    bool noteOn = true;
};

class NeuralStreamer
{
public:
    NeuralStreamer();
    ~NeuralStreamer();

    /// Start (or restart) the streamer. Model loading happens on the worker
    /// thread, so this returns immediately. Call from the message thread.
    bool start(const std::string& engineName,
               const std::string& modelPath,
               const std::string& auxModelPath,
               double sampleRate);

    /// Stop the worker and release the model. Call from the message thread.
    void stop();

    bool isStarted() const noexcept { return running.load(std::memory_order_relaxed); }
    bool isReady() const noexcept { return ready.load(std::memory_order_relaxed); }
    bool hasFailed() const noexcept { return failed.load(std::memory_order_relaxed); }

    /// Human-readable model / error state (message thread).
    std::string statusMessage() const;

    /// Seconds of look-back used by the current engine (0 while loading).
    double windowSeconds() const noexcept { return windowSec.load(std::memory_order_relaxed); }

    const char* engineName() const;

    /// Message thread: update thresholds for the next window.
    void configure(const NeuralConfig& cfg);

    /// Realtime thread: append mono samples. Allocation-free.
    void pushAudio(const float* mono, int numSamples) noexcept;

    /// Realtime thread: move pending events into `out` (appends).
    void drainEvents(std::vector<NeuralEvent>& out);

    /// Realtime thread: forget buffered audio and note history.
    void reset() noexcept;

private:
    struct ActiveNote
    {
        int note = 60;
        int64_t start = 0;
        int64_t end = 0;
        int velocity = 96;
    };

    struct RecentNote
    {
        int note = 60;
        int64_t start = 0;
        int64_t end = 0;
    };

    void workerLoop();
    void setStatus(int code, const std::string& text);
    float sampleAt(int64_t absolute) const noexcept;

    std::thread worker;
    std::condition_variable cv;
    std::mutex stateMutex;
    mutable std::mutex statusMutex;
    std::mutex eventMutex;
    std::mutex configMutex;

    std::atomic<bool> running { false };
    std::atomic<bool> ready { false };
    std::atomic<bool> failed { false };
    std::atomic<bool> resetRequested { false };
    std::atomic<double> windowSec { 0.0 };

    std::string engineName_;
    std::string modelPath_;
    std::string auxModelPath_;
    std::string statusText_ = "Engine stopped";
    int statusCode_ = 0;

    double sampleRate_ = 44100.0;
    NeuralConfig config_;

    // Realtime-written ring buffer.
    std::vector<float> ring;
    size_t ringMask = 0;
    std::atomic<int64_t> writeIndex { 0 };

    // Worker-owned.
    std::vector<NeuralEvent> pendingEvents;
    std::vector<ActiveNote> activeNotes;
    std::vector<RecentNote> recentNotes;
    std::vector<float> windowBuffer;
    int64_t lastWindowEnd = 0;
};

} // namespace Melodify
