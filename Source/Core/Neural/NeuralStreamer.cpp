#include "Neural/NeuralStreamer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace Melodify
{

namespace
{
constexpr double kHopSeconds = 0.45;    // how often a new window is evaluated
constexpr double kGuardSeconds = 0.30;  // leave the most recent audio to settle
constexpr double kMatchSeconds = 0.12;  // same-note tolerance between windows
constexpr double kCloseSeconds = 0.10;  // how far inside the window counts as ended
constexpr double kRetriggerSeconds = 0.04; // minimum gap before the same pitch can retrigger
constexpr double kHistorySeconds = 20.0;// duplicate suppression memory

int64_t secondsToSamples(double seconds, double sr)
{
    return static_cast<int64_t>(std::llround(seconds * sr));
}
} // namespace

NeuralStreamer::NeuralStreamer() = default;

NeuralStreamer::~NeuralStreamer()
{
    stop();
}

bool NeuralStreamer::start(const std::string& engineName,
                           const std::string& modelPath,
                           const std::string& auxModelPath,
                           double sampleRate)
{
    stop();

    if (sampleRate <= 0.0)
        sampleRate = 44100.0;

    std::lock_guard<std::mutex> lock(stateMutex);

    engineName_ = engineName;
    modelPath_ = modelPath;
    auxModelPath_ = auxModelPath;
    sampleRate_ = sampleRate;

    // 24 seconds of history leaves plenty of room for the largest window plus
    // the write head. Power-of-two size keeps the ring indexing cheap. The
    // buffer is allocated once and reused: it must never be reallocated while
    // the audio thread may be writing into it.
    if (ring.empty())
    {
        size_t ringSize = 1;
        const size_t wanted = static_cast<size_t>(sampleRate * 24.0);
        while (ringSize < wanted)
            ringSize <<= 1;
        ring.assign(ringSize, 0.0f);
        ringMask = ringSize - 1;
    }
    writeIndex.store(0, std::memory_order_relaxed);

    {
        std::lock_guard<std::mutex> ev(eventMutex);
        pendingEvents.clear();
    }
    activeNotes.clear();
    recentNotes.clear();
    windowBuffer.clear();
    lastWindowEnd = 0;
    resetRequested.store(false, std::memory_order_relaxed);
    windowSec.store(0.0, std::memory_order_relaxed);
    ready.store(false, std::memory_order_relaxed);
    failed.store(false, std::memory_order_relaxed);

    setStatus(1, "Loading " + engineName);
    running.store(true, std::memory_order_relaxed);
    worker = std::thread(&NeuralStreamer::workerLoop, this);
    return true;
}

void NeuralStreamer::stop()
{
    running.store(false, std::memory_order_relaxed);
    cv.notify_all();

    if (worker.joinable())
        worker.join();

    ready.store(false, std::memory_order_relaxed);
    windowSec.store(0.0, std::memory_order_relaxed);
    writeIndex.store(0, std::memory_order_relaxed);

    setStatus(0, "Engine stopped");
}

std::string NeuralStreamer::statusMessage() const
{
    std::lock_guard<std::mutex> lock(statusMutex);
    return statusText_;
}

void NeuralStreamer::setStatus(int code, const std::string& text)
{
    std::lock_guard<std::mutex> lock(statusMutex);
    statusCode_ = code;
    statusText_ = text;
}

const char* NeuralStreamer::engineName() const
{
    return engineName_.c_str();
}

void NeuralStreamer::configure(const NeuralConfig& cfg)
{
    std::lock_guard<std::mutex> lock(configMutex);
    config_ = cfg;
}

void NeuralStreamer::pushAudio(const float* mono, int numSamples) noexcept
{
    if (mono == nullptr || numSamples <= 0 || ring.empty())
        return;

    if (!running.load(std::memory_order_relaxed))
        return;

    int64_t w = writeIndex.load(std::memory_order_relaxed);
    const size_t mask = ringMask;

    for (int i = 0; i < numSamples; ++i)
        ring[static_cast<size_t>(w + i) & mask] = mono[i];

    writeIndex.store(w + numSamples, std::memory_order_release);
}

void NeuralStreamer::drainEvents(std::vector<NeuralEvent>& out)
{
    std::lock_guard<std::mutex> lock(eventMutex);
    out.insert(out.end(), pendingEvents.begin(), pendingEvents.end());
    pendingEvents.clear();
}

void NeuralStreamer::reset() noexcept
{
    writeIndex.store(0, std::memory_order_relaxed);
    resetRequested.store(true, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lock(eventMutex);
    pendingEvents.clear();
}

void NeuralStreamer::workerLoop()
{
    std::unique_ptr<NeuralEngine> engine = createNeuralEngine(engineName_);

    if (!engine)
    {
        failed.store(true, std::memory_order_relaxed);
        setStatus(4, "Neural engine '" + engineName_ + "' is not available in this build");
        running.store(false, std::memory_order_relaxed);
        return;
    }

    if (!auxModelPath_.empty())
        engine->setAuxModel(auxModelPath_);

    std::string error;
    if (!engine->load(modelPath_, error))
    {
        failed.store(true, std::memory_order_relaxed);
        setStatus(4, "Could not load " + modelPath_ + ": " + error);
        std::fprintf(stderr, "melodify: neural model load failed: %s (%s)\n",
                     modelPath_.c_str(), error.c_str());
        running.store(false, std::memory_order_relaxed);
        return;
    }

    double recommended = engine->recommendedWindowSeconds();
    if (recommended < 0.5)
        recommended = 2.5;
    windowSec.store(recommended, std::memory_order_relaxed);

    {
        NeuralConfig cfg;
        {
            std::lock_guard<std::mutex> lock(configMutex);
            cfg = config_;
        }
        engine->configure(cfg);
    }

    ready.store(true, std::memory_order_relaxed);
    setStatus(2, std::string("Ready - ") + engine->getName());
    std::fprintf(stderr, "melodify: neural %s ready (%s, %.1f s window)\n",
                 engine->getName(), modelPath_.c_str(), recommended);

    const int64_t hop = std::max<int64_t>(256, secondsToSamples(kHopSeconds, sampleRate_));
    const int64_t guard = std::max<int64_t>(512, secondsToSamples(kGuardSeconds, sampleRate_));
    const int64_t matchTol = std::max<int64_t>(1, secondsToSamples(kMatchSeconds, sampleRate_));
    const int64_t closeMargin = std::max<int64_t>(1, secondsToSamples(kCloseSeconds, sampleRate_));
    const int64_t retriggerGap = std::max<int64_t>(1, secondsToSamples(kRetriggerSeconds, sampleRate_));
    const int64_t history = secondsToSamples(kHistorySeconds, sampleRate_);

    while (running.load(std::memory_order_relaxed))
    {
        {
            std::unique_lock<std::mutex> lock(stateMutex);
            cv.wait_for(lock, std::chrono::milliseconds(100), [this]
            {
                return !running.load(std::memory_order_relaxed);
            });
        }

        if (!running.load(std::memory_order_relaxed))
            break;

        if (resetRequested.exchange(false, std::memory_order_relaxed))
        {
            activeNotes.clear();
            recentNotes.clear();
            lastWindowEnd = 0;
            std::lock_guard<std::mutex> lock(eventMutex);
            pendingEvents.clear();
        }

        const int64_t written = writeIndex.load(std::memory_order_acquire);
        const int64_t windowSamples = secondsToSamples(windowSec.load(std::memory_order_relaxed),
                                                       sampleRate_);
        if (windowSamples <= 0)
            continue;

        const int64_t settledEnd = written - guard;
        if (settledEnd < windowSamples / 2)
            continue;
        if (settledEnd - lastWindowEnd < hop)
            continue;

        const int64_t winEnd = settledEnd;
        const int64_t winStart = std::max<int64_t>(0, winEnd - windowSamples);
        const int64_t count = winEnd - winStart;
        if (count < 1024)
            continue;

        if (static_cast<int64_t>(windowBuffer.size()) < count)
            windowBuffer.resize(static_cast<size_t>(count));

        const size_t mask = ringMask;
        for (int64_t i = 0; i < count; ++i)
            windowBuffer[static_cast<size_t>(i)] = ring[static_cast<size_t>(winStart + i) & mask];

        NeuralConfig cfg;
        {
            std::lock_guard<std::mutex> lock(configMutex);
            cfg = config_;
        }
        engine->configure(cfg);

        std::string err;
        std::vector<NeuralNote> notes;
        try
        {
            notes = engine->transcribe(windowBuffer.data(), static_cast<size_t>(count),
                                       sampleRate_, err);
        }
        catch (const std::exception& e)
        {
            setStatus(5, std::string("Transcription error: ") + e.what());
            lastWindowEnd = winEnd;
            continue;
        }

        if (!err.empty())
            setStatus(5, err);

        std::vector<NeuralEvent> events;
        events.reserve(notes.size() * 2);

        auto closeActive = [&](size_t index)
        {
            const auto& a = activeNotes[index];
            NeuralEvent off;
            off.sample = a.end;
            off.note = a.note;
            off.velocity = a.velocity;
            off.noteOn = false;
            events.push_back(off);

            for (auto& r : recentNotes)
            {
                if (r.note == a.note && std::llabs(r.start - a.start) <= matchTol)
                {
                    r.end = std::max(r.end, a.end);
                    break;
                }
            }

            activeNotes.erase(activeNotes.begin() + static_cast<long>(index));
        };

        for (const auto& n : notes)
        {
            int64_t absStart = winStart + n.startSample;
            int64_t absEnd = winStart + n.endSample;

            if (absStart < winStart) absStart = winStart;
            if (absEnd > winEnd) absEnd = winEnd;
            if (absStart >= winEnd || absEnd <= absStart)
                continue;

            const int note = std::clamp(n.note, 0, 127);
            const int velocity = std::clamp(n.velocity, 1, 127);

            // Match against a note we are already holding.
            int found = -1;
            int64_t bestDist = matchTol + 1;
            for (size_t i = 0; i < activeNotes.size(); ++i)
            {
                if (activeNotes[i].note != note)
                    continue;

                const int64_t dist = std::llabs(activeNotes[i].start - absStart);
                const bool overlaps = absStart <= activeNotes[i].end + matchTol
                                   && absEnd >= activeNotes[i].start;
                if (dist <= matchTol || overlaps)
                {
                    if (dist < bestDist)
                    {
                        bestDist = dist;
                        found = static_cast<int>(i);
                    }
                }
            }

            if (found >= 0)
            {
                auto& a = activeNotes[static_cast<size_t>(found)];
                a.end = std::max(a.end, absEnd);
                a.velocity = std::max(a.velocity, velocity);
                if (a.end <= winEnd - closeMargin)
                    closeActive(static_cast<size_t>(found));
                continue;
            }

            // Suppress notes that were already reported, and do not retrigger a
            // pitch that just ended: overlapping windows re-detect the same note.
            bool recent = false;
            for (auto& r : recentNotes)
            {
                if (r.note == note && absStart <= r.end + retriggerGap)
                {
                    recent = true;
                    if (absEnd > r.end)
                        r.end = absEnd;
                    break;
                }
            }
            if (recent)
                continue;

            NeuralEvent on;
            on.sample = absStart;
            on.note = note;
            on.velocity = velocity;
            on.noteOn = true;
            events.push_back(on);

            ActiveNote a;
            a.note = note;
            a.start = absStart;
            a.end = absEnd;
            a.velocity = velocity;
            activeNotes.push_back(a);

            recentNotes.push_back({ note, absStart, absEnd });

            if (absEnd <= winEnd - closeMargin)
                closeActive(activeNotes.size() - 1);
        }

        // Close notes that vanished from the new window.
        for (size_t i = 0; i < activeNotes.size();)
        {
            if (activeNotes[i].end <= winEnd - closeMargin)
                closeActive(i);
            else
                ++i;
        }

        // Trim history.
        const int64_t oldest = winEnd - history;
        recentNotes.erase(std::remove_if(recentNotes.begin(), recentNotes.end(),
                                         [oldest](const RecentNote& r)
                                         {
                                             return r.start < oldest;
                                         }),
                          recentNotes.end());

        if (!events.empty())
        {
            std::lock_guard<std::mutex> lock(eventMutex);
            pendingEvents.insert(pendingEvents.end(), events.begin(), events.end());
        }

        lastWindowEnd = winEnd;
    }

    engine.reset();
    ready.store(false, std::memory_order_relaxed);
}

} // namespace Melodify
