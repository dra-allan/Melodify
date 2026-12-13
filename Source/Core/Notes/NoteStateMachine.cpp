#include "Notes/NoteStateMachine.h"
#include <algorithm>
#include <cmath>

namespace Melodify
{

NoteStateMachine::NoteStateMachine(const EngineConfiguration& config)
{
    prepare(config);
}

void NoteStateMachine::prepare(const EngineConfiguration& config)
{
    confidenceThreshold_ = config.confidenceThreshold;
    velocitySensitivity_ = config.velocitySensitivity;
    pitchStickiness_ = std::clamp(config.pitchStickiness, 0.0f, 100.0f);
    velocityOffset_ = config.velocityOffset;
    midiChannel_ = config.midiChannel;

    sampleRate_ = static_cast<int64_t>(config.sampleRate);

    noteOnWindow_     = msToSamples(config.noteOnThresholdMs);
    noteOffWindow_    = msToSamples(config.noteOffThresholdMs);
    minNoteDuration_  = msToSamples(config.minNoteDurationMs);

    noteOnWindow_     = std::max<int64_t>(1, noteOnWindow_);
    noteOffWindow_    = std::max<int64_t>(1, noteOffWindow_);
    minNoteDuration_  = std::max<int64_t>(0, minNoteDuration_);
}

void NoteStateMachine::reset()
{
    state_ = State::Silent;
    currentNote_ = -1;
    previousNote_ = -1;
    confirmedNote_ = -1;
    candidateNote_ = -1;
    candidateStartSample_ = 0;
    noteOnSample_ = 0;
    lastPitchSample_ = 0;
    candidateVelocity_ = 0.0f;
    currentPitchBend_ = 0.0f;
    lastConfidence_ = 0.0f;
}

int NoteStateMachine::update(const PitchFrame& frame, NoteEvent* events, int maxEvents)
{
    int emitted = 0;
    const int64_t samplePos = frame.samplePosition;

    const bool confident = frame.isVoiced && frame.confidence >= confidenceThreshold_;

    switch (state_)
    {
        case State::Silent:
        {
            if (confident)
            {
                if (candidateNote_ != frame.midiNote)
                {
                    candidateNote_ = frame.midiNote;
                    candidateStartSample_ = samplePos;
                    candidateVelocity_ = frame.velocity;
                }
                state_ = State::Attack;
            }
            break;
        }

        case State::Attack:
        {
            if (!confident)
            {
                // Pitch lost during attack window — back to silent
                state_ = State::Silent;
                candidateNote_ = -1;
                break;
            }

            if (candidateNote_ != frame.midiNote)
            {
                // Pitch changed during confirmation — restart candidate
                candidateNote_ = frame.midiNote;
                candidateStartSample_ = samplePos;
                candidateVelocity_ = frame.velocity;
                break;
            }

            if (samplePos - candidateStartSample_ >= noteOnWindow_)
            {
                // Confirmed — emit note-on
                PitchFrame onset = frame;
                onset.velocity = candidateVelocity_;
                enterActive(frame.midiNote, candidateStartSample_, onset, events, maxEvents, emitted);
            }
            break;
        }

        case State::Active:
        {
            if (!confident)
            {
                candidateNote_ = -1;
                // Release window is measured from the last time the note was heard
                if (samplePos - lastPitchSample_ >= noteOffWindow_)
                {
                    emitNoteOff(samplePos, events, maxEvents, emitted);
                    state_ = State::Silent;
                }
                break;
            }

            lastPitchSample_ = samplePos;

            // Fractional pitch distance from the held note, in semitones
            const float offset = static_cast<float>(frame.midiNote - currentNote_)
                                 + frame.centsDeviation / 100.0f;
            const float stickNorm = pitchStickiness_ / 100.0f;
            const float holdThreshold = 0.55f + stickNorm * 0.37f; // 0.55..0.92 semitones (holds vibrato/drift, allows clean half-steps)

            // Same note, vibrato, or within stickiness hold zone: drop any pending change
            if (frame.midiNote == currentNote_ || std::abs(offset) <= holdThreshold)
            {
                candidateNote_ = -1;
                break;
            }

            if (candidateNote_ != frame.midiNote)
            {
                candidateNote_ = frame.midiNote;
                candidateStartSample_ = samplePos;
                candidateVelocity_ = frame.velocity;
                break;
            }

            // Require extra confirmation when switching notes under high stickiness,
            // and guard against sudden +/-12 semitone octave blips on consonants/vowels.
            const bool isOctaveJump = (std::abs(frame.midiNote - currentNote_) == 12);
            const float windowMult = isOctaveJump ? 2.5f : (1.0f + stickNorm * 1.1f);
            const int64_t requiredSwitchWindow = static_cast<int64_t>(
                static_cast<float>(noteOnWindow_) * windowMult);

            if (samplePos - candidateStartSample_ >= requiredSwitchWindow
                && samplePos - noteOnSample_ >= minNoteDuration_)
            {
                PitchFrame onset = frame;
                onset.velocity = candidateVelocity_;
                emitNoteOff(candidateStartSample_, events, maxEvents, emitted);
                enterActive(frame.midiNote, candidateStartSample_, onset, events, maxEvents, emitted);
            }
            break;
        }

        case State::Transition:
        {
            // Reserved for advanced legato handling in a later milestone
            state_ = State::Active;
            break;
        }

        case State::Release:
        {
            state_ = State::Silent;
            break;
        }
    }

    lastConfidence_ = frame.confidence;

    return std::min(emitted, maxEvents);
}

void NoteStateMachine::enterSilent(NoteEvent* events, int maxEvents, int& emitted, int64_t samplePos)
{
    if (currentNote_ >= 0 && emitted < maxEvents)
    {
        emitNoteOff(samplePos, events, maxEvents, emitted);
    }
    state_ = State::Silent;
    currentNote_ = -1;
}

void NoteStateMachine::enterActive(int note, int64_t samplePos, const PitchFrame& frame,
                                   NoteEvent* events, int maxEvents, int& emitted)
{
    if (emitted >= maxEvents)
        return;

    const int velocity = std::clamp(
        static_cast<int>(frame.velocity * 127.0f * velocitySensitivity_
                         + static_cast<float>(velocityOffset_)),
        1, 127);

    previousNote_ = currentNote_;
    currentNote_ = note;
    noteOnSample_ = samplePos;
    lastPitchSample_ = frame.samplePosition;

    events[emitted++] = NoteEvent::makeNoteOn(
        note, velocity, midiChannel_, samplePos,
        static_cast<int>(currentPitchBend_), /*sourceEngine*/ 0, /*sourceTrack*/ 0);

    ++noteOnCount_;
    state_ = State::Active;
    candidateNote_ = -1;
}

void NoteStateMachine::emitNoteOff(int64_t samplePos, NoteEvent* events, int maxEvents, int& emitted)
{
    if (currentNote_ < 0 || emitted >= maxEvents)
        return;

    events[emitted++] = NoteEvent::makeNoteOff(
        currentNote_, midiChannel_, noteOnSample_, samplePos,
        /*releaseVelocity*/ 64, /*sourceEngine*/ 0, /*sourceTrack*/ 0);

    ++noteOffCount_;
    previousNote_ = currentNote_;
    currentNote_ = -1;
}

} // namespace Melodify