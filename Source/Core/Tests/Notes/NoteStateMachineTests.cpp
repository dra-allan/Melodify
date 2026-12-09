#include "MelodifyCore.h"
#include <catch2/catch_test_macros.hpp>

using namespace Melodify;

static PitchFrame makePitchFrame(int midiNote, float confidence, int64_t samplePos)
{
    PitchFrame frame;
    frame.frequencyHz = 440.0 * std::pow(2.0, (midiNote - 69) / 12.0);
    frame.midiNote = midiNote;
    frame.confidence = confidence;
    frame.isVoiced = true;
    frame.isStable = confidence > 0.8f;
    frame.samplePosition = samplePos;
    frame.timestampSeconds = samplePos / 44100.0;
    frame.rms = 0.5f;
    frame.velocity = 0.7f;
    return frame;
}

static PitchFrame makeSilentFrame(int64_t samplePos)
{
    PitchFrame frame;
    frame.frequencyHz = 0.0;
    frame.midiNote = -1;
    frame.confidence = 0.0f;
    frame.isVoiced = false;
    frame.isStable = false;
    frame.samplePosition = samplePos;
    frame.timestampSeconds = samplePos / 44100.0;
    frame.rms = 0.0f;
    frame.velocity = 0.0f;
    return frame;
}

TEST_CASE("NoteStateMachine default state")
{
    EngineConfiguration config;
    config.sampleRate = 44100.0;

    NoteStateMachine fsm(config);
    REQUIRE(fsm.getState() == NoteStateMachine::State::Silent);
    REQUIRE(fsm.getCurrentNote() == -1);
    REQUIRE(fsm.getNoteOnSample() == 0);
    REQUIRE(fsm.getNoteOnCount() == 0);
    REQUIRE(fsm.getNoteOffCount() == 0);
}

TEST_CASE("NoteStateMachine reset")
{
    EngineConfiguration config;
    config.sampleRate = 44100.0;
    config.noteOnThresholdMs = 25.0f;
    config.noteOffThresholdMs = 80.0f;
    config.confidenceThreshold = 0.8f;

    NoteStateMachine fsm(config);

    // Simulate a note-on
    NoteEvent events[16];
    int emitted = 0;
    auto frame = makePitchFrame(60, 0.9f, 1000);
    fsm.update(frame, events, 16);

    // Now reset
    fsm.reset();
    REQUIRE(fsm.getState() == NoteStateMachine::State::Silent);
    REQUIRE(fsm.getCurrentNote() == -1);
    REQUIRE(fsm.getNoteOnSample() == 0);
}

TEST_CASE("NoteStateMachine silent to attack to active")
{
    EngineConfiguration config;
    config.sampleRate = 44100.0;
    config.noteOnThresholdMs = 25.0f;
    config.noteOffThresholdMs = 80.0f;
    config.confidenceThreshold = 0.8f;
    config.velocitySensitivity = 1.0f;

    NoteStateMachine fsm(config);
    NoteEvent events[16];

    // Frame 1: confident pitch at sample 1000 (A4 = 69)
    auto frame1 = makePitchFrame(69, 0.9f, 1000);
    int emitted = fsm.update(frame1, events, 16);
    REQUIRE(emitted == 0);  // Still in Attack window
    REQUIRE(fsm.getState() == NoteStateMachine::State::Attack);

    // Frame 2: after note-on window (25ms = ~1102 samples at 44100)
    auto frame2 = makePitchFrame(69, 0.9f, 1000 + 2000);
    int emitted2 = fsm.update(frame2, events, 16);
    REQUIRE(emitted2 == 1);
    REQUIRE(events[0].type == NoteEvent::Type::NoteOn);
    REQUIRE(events[0].note == 69);
    REQUIRE(events[0].velocity > 0);
    REQUIRE(fsm.getState() == NoteStateMachine::State::Active);
    REQUIRE(fsm.getCurrentNote() == 69);
}

TEST_CASE("NoteStateMachine note-off on silence")
{
    EngineConfiguration config;
    config.sampleRate = 44100.0;
    config.noteOnThresholdMs = 25.0f;
    config.noteOffThresholdMs = 80.0f;
    config.confidenceThreshold = 0.8f;

    NoteStateMachine fsm(config);
    NoteEvent events[16];

    // Note on
    fsm.update(makePitchFrame(60, 0.9f, 1000), events, 16);
    fsm.update(makePitchFrame(60, 0.9f, 1000 + 2000), events, 16);

    // Silence for note-off window (80ms = ~3528 samples)
    auto silent = makeSilentFrame(1000 + 2000 + 4000);
    int emitted = fsm.update(silent, events, 16);
    REQUIRE(emitted == 1);
    REQUIRE(events[0].type == NoteEvent::Type::NoteOff);
    REQUIRE(events[0].note == 60);
    REQUIRE(fsm.getState() == NoteStateMachine::State::Silent);
}

TEST_CASE("NoteStateMachine note transition (legato)")
{
    EngineConfiguration config;
    config.sampleRate = 44100.0;
    config.noteOnThresholdMs = 25.0f;
    config.noteOffThresholdMs = 80.0f;
    config.minNoteDurationMs = 30.0f;
    config.confidenceThreshold = 0.8f;

    NoteStateMachine fsm(config);
    NoteEvent events[16];

    // Note A
    fsm.update(makePitchFrame(60, 0.9f, 1000), events, 16);
    fsm.update(makePitchFrame(60, 0.9f, 1000 + 2000), events, 16);  // note on

    // Transition to C (62)
    auto frameC = makePitchFrame(62, 0.9f, 1000 + 5000);
    REQUIRE(fsm.update(frameC, events, 16) == 0);  // must hold first
    int emitted = fsm.update(makePitchFrame(62, 0.9f, 1000 + 7000), events, 16);

    // Should emit note-off for 60 and note-on for 62
    REQUIRE(emitted == 2);
    REQUIRE(events[0].type == NoteEvent::Type::NoteOff);
    REQUIRE(events[0].note == 60);
    REQUIRE(events[1].type == NoteEvent::Type::NoteOn);
    REQUIRE(events[1].note == 62);
}

TEST_CASE("NoteStateMachine ignores brief pitch glitches")
{
    EngineConfiguration config;
    config.sampleRate = 44100.0;
    config.noteOnThresholdMs = 25.0f;
    config.noteOffThresholdMs = 80.0f;
    config.confidenceThreshold = 0.8f;

    NoteStateMachine fsm(config);
    NoteEvent events[16];

    // Valid note
    fsm.update(makePitchFrame(60, 0.9f, 1000), events, 16);
    fsm.update(makePitchFrame(60, 0.9f, 1000 + 2000), events, 16);

    // Brief glitch to different pitch (below min duration)
    auto glitch = makePitchFrame(72, 0.9f, 1000 + 3000);
    int emitted = fsm.update(glitch, events, 16);

    // Should not emit anything (below minNoteDurationMs = 30ms)
    REQUIRE(emitted == 0);
    REQUIRE(fsm.getCurrentNote() == 60);
}

TEST_CASE("NoteStateMachine vibrato does not cause retrigger")
{
    EngineConfiguration config;
    config.sampleRate = 44100.0;
    config.noteOnThresholdMs = 25.0f;
    config.noteOffThresholdMs = 80.0f;
    config.confidenceThreshold = 0.8f;
    config.minNoteDurationMs = 30.0f;

    NoteStateMachine fsm(config);
    NoteEvent events[16];

    // Establish note
    fsm.update(makePitchFrame(60, 0.9f, 1000), events, 16);
    fsm.update(makePitchFrame(60, 0.9f, 1000 + 2000), events, 16);

    // Simulate vibrato: small pitch oscillations around 60
    for (int i = 0; i < 5; ++i)
    {
        // Slight pitch variation (vibrato) - stay within ~1 semitone
        auto frame = makePitchFrame(60 + (i % 2), 0.9f, 1000 + 2000 + i * 1000);
        int emitted = fsm.update(frame, events, 16);
        // Vibrato within same semitone should not retrigger
        REQUIRE(emitted == 0);
    }

    // Only initial note-on should have been emitted
    REQUIRE(fsm.getNoteOnCount() == 1);
}

TEST_CASE("NoteStateMachine velocity mapping")
{
    EngineConfiguration config;
    config.sampleRate = 44100.0;
    config.noteOnThresholdMs = 25.0f;
    config.velocitySensitivity = 1.0f;
    config.velocityOffset = 0;

    NoteStateMachine fsm(config);
    NoteEvent events[16];

    // Low velocity frame
    auto frameLow = makePitchFrame(60, 0.9f, 1000);
    frameLow.velocity = 0.3f;  // Quiet
    fsm.update(frameLow, events, 16);
    fsm.update(makePitchFrame(60, 0.9f, 1000 + 2000), events, 16);

    int velocityLow = events[0].velocity;
    REQUIRE(velocityLow > 0);
    REQUIRE(velocityLow < 64);  // Should be in lower range

    // Reset and test high velocity
    NoteStateMachine fsm2(config);
    NoteEvent events2[16];
    auto frameHigh = makePitchFrame(60, 0.9f, 1000);
    frameHigh.velocity = 0.9f;  // Loud
    fsm2.update(frameHigh, events2, 16);
    fsm2.update(makePitchFrame(60, 0.9f, 1000 + 2000), events2, 16);

    int velocityHigh = events2[0].velocity;
    REQUIRE(velocityHigh > velocityLow);
}

TEST_CASE("NoteStateMachine registers a held half step")
{
    NoteStateMachine fsm;
    NoteEvent events[16];
    fsm.update(makePitchFrame(60, 0.9f, 1000), events, 16);
    fsm.update(makePitchFrame(60, 0.9f, 3000), events, 16);
    fsm.update(makePitchFrame(61, 0.9f, 6000), events, 16);
    REQUIRE(fsm.update(makePitchFrame(61, 0.9f, 8000), events, 16) == 2);
    REQUIRE(fsm.getCurrentNote() == 61);
}

TEST_CASE("NoteStateMachine ignores vibrato across the semitone boundary")
{
    NoteStateMachine fsm;
    NoteEvent events[16];
    fsm.update(makePitchFrame(60, 0.9f, 1000), events, 16);
    fsm.update(makePitchFrame(60, 0.9f, 3000), events, 16);
    for (int i = 1; i <= 20; ++i)
    {
        auto frame = makePitchFrame(61, 0.9f, 3000 + i * 512);
        frame.centsDeviation = -45.0f;  // 55 cents above note 60
        REQUIRE(fsm.update(frame, events, 16) == 0);
    }
    REQUIRE(fsm.getCurrentNote() == 60);
}
