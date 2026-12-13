#pragma once

#include "Events/PitchFrame.h"
#include "Events/NoteEvent.h"
#include "Events/EngineConfiguration.h"
#include <vector>
#include <cstdint>

namespace Melodify
{

/**
 * @brief Note event state machine.
 *
 * Converts a stream of PitchFrames into stable NoteEvents.
 * State flow: SILENT -> ATTACK -> ACTIVE -> (TRANSITION) -> RELEASE -> SILENT
 *
 * Real-time safe: no allocation, no locks in update().
 * Emits into a caller-owned fixed-capacity buffer.
 */
class NoteStateMachine
{
public:
    enum class State : uint8_t
    {
        Silent     = 0,
        Attack     = 1,  // Pitch seen, waiting for confirmation
        Active     = 2,  // Stable note playing
        Transition = 3,  // Pitch moving between notes (legato/slide)
        Release    = 4   // Voice ended, note decaying
    };

    explicit NoteStateMachine(const EngineConfiguration& config = EngineConfiguration{});

    /// Configure from engine configuration (safe to call on parameter change).
    void prepare(const EngineConfiguration& config);

    /**
     * @brief Feed a pitch frame into the state machine.
     * @param frame Current pitch frame
     * @param events Output event buffer (caller-owned, fixed capacity)
     * @param maxEvents Maximum events to emit this call
     * @return Number of events emitted (0..maxEvents)
     */
    int update(const PitchFrame& frame, NoteEvent* events, int maxEvents);

    /// Reset to Silent state (e.g., on transport stop).
    void reset();

    [[nodiscard]] State getState() const noexcept { return state_; }
    [[nodiscard]] int getCurrentNote() const noexcept { return currentNote_; }
    [[nodiscard]] int64_t getNoteOnSample() const noexcept { return noteOnSample_; }
    [[nodiscard]] int getNoteOnCount() const noexcept { return noteOnCount_; }
    [[nodiscard]] int getNoteOffCount() const noexcept { return noteOffCount_; }

private:
    // Only the scalar parameters the state machine needs are stored: copying an
    // EngineConfiguration would touch its std::string/std::vector members and
    // allocate, which is not allowed on the audio thread during prepare().
    float confidenceThreshold_ = 0.80f;
    float velocitySensitivity_ = 0.75f;
    float pitchStickiness_ = 70.0f;
    int velocityOffset_ = 0;
    int midiChannel_ = 1;

    State state_ = State::Silent;

    int currentNote_ = -1;
    int previousNote_ = -1;
    int confirmedNote_ = -1;
    int candidateNote_ = -1;

    int64_t candidateStartSample_ = 0;
    int64_t noteOnSample_ = 0;
    int64_t lastPitchSample_ = 0;

    float currentPitchBend_ = 0.0f;
    float lastConfidence_ = 0.0f;
    float candidateVelocity_ = 0.0f; // velocity at attack onset
    int64_t sampleRate_ = 44100;

    // Confirmation windows in samples
    int64_t noteOnWindow_ = 0;
    int64_t noteOffWindow_ = 0;
    int64_t minNoteDuration_ = 0;

    int noteOnCount_ = 0;
    int noteOffCount_ = 0;

    // --- Internal helpers ---
    void enterSilent(NoteEvent* events, int maxEvents, int& emitted, int64_t samplePos);
    void enterActive(int note, int64_t samplePos, const PitchFrame& frame,
                     NoteEvent* events, int maxEvents, int& emitted);
    void emitNoteOff(int64_t samplePos, NoteEvent* events, int maxEvents, int& emitted);

    [[nodiscard]] int64_t msToSamples(float ms) const noexcept
    {
        return static_cast<int64_t>(ms * 0.001f * static_cast<float>(sampleRate_));
    }
};

} // namespace Melodify