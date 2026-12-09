#pragma once

#include <cstdint>
#include <array>

namespace Melodify
{

/**
 * @brief Unified MIDI event representation for the Melodify engine.
 *
 * Covers all event types the engine generates or processes.
 * Uses sample-accurate positioning for audio-thread precision.
 */
struct MelodifyMidiEvent
{
    enum class Type : uint8_t
    {
        NoteOn         = 0x90,
        NoteOff        = 0x80,
        PolyPressure   = 0xA0,
        ControlChange  = 0xB0,
        ProgramChange  = 0xC0,
        ChannelPressure= 0xD0,
        PitchBend      = 0xE0,
        SystemExclusive= 0xF0,
        Meta           = 0xFF
    };

    Type type = Type::NoteOn;
    int channel = 1;                  ///< MIDI channel [1, 16]

    // Note events
    int note = 60;                    ///< Note number [0, 127]
    int velocity = 64;                ///< Velocity [0, 127]

    // Control Change
    int controller = 0;               ///< CC number [0, 127]
    int value = 0;                    ///< CC value [0, 127]

    // Program Change
    int program = 0;                  ///< Program number [0, 127]

    // Pitch Bend
    int pitchBend = 0;                ///< 14-bit pitch bend [-8192, +8191] (center = 0)

    // Channel Pressure
    int pressure = 0;                 ///< Pressure value [0, 127]

    // Timing
    int64_t samplePosition = 0;       ///< Sample position in audio stream
    double timestampSeconds = 0.0;    ///< Seconds since stream start

    // Source
    int sourceEngine = 0;             ///< 0 = Live, 1 = Studio, 2+ = reserved
    int sourceTrack = 0;              ///< Track/index for multi-voice

    // --- Factory methods ---

    static MelodifyMidiEvent makeNoteOn(int note, int velocity, int channel,
                                        int64_t samplePos, int sourceEngine = 0, int sourceTrack = 0) noexcept
    {
        MelodifyMidiEvent e{};
        e.type = Type::NoteOn;
        e.note = note;
        e.velocity = velocity;
        e.channel = channel;
        e.samplePosition = samplePos;
        e.sourceEngine = sourceEngine;
        e.sourceTrack = sourceTrack;
        return e;
    }

    static MelodifyMidiEvent makeNoteOff(int note, int channel,
                                         int64_t samplePos, int releaseVelocity = 64,
                                         int sourceEngine = 0, int sourceTrack = 0) noexcept
    {
        MelodifyMidiEvent e{};
        e.type = Type::NoteOff;
        e.note = note;
        e.velocity = releaseVelocity;
        e.channel = channel;
        e.samplePosition = samplePos;
        e.sourceEngine = sourceEngine;
        e.sourceTrack = sourceTrack;
        return e;
    }

    static MelodifyMidiEvent makeControlChange(int controller, int value, int channel,
                                               int64_t samplePos, int sourceEngine = 0, int sourceTrack = 0) noexcept
    {
        MelodifyMidiEvent e{};
        e.type = Type::ControlChange;
        e.controller = controller;
        e.value = value;
        e.channel = channel;
        e.samplePosition = samplePos;
        e.sourceEngine = sourceEngine;
        e.sourceTrack = sourceTrack;
        return e;
    }

    static MelodifyMidiEvent makePitchBend(int bend, int channel,
                                           int64_t samplePos, int sourceEngine = 0, int sourceTrack = 0) noexcept
    {
        MelodifyMidiEvent e{};
        e.type = Type::PitchBend;
        e.pitchBend = bend;
        e.channel = channel;
        e.samplePosition = samplePos;
        e.sourceEngine = sourceEngine;
        e.sourceTrack = sourceTrack;
        return e;
    }

    static MelodifyMidiEvent makeProgramChange(int program, int channel,
                                               int64_t samplePos, int sourceEngine = 0, int sourceTrack = 0) noexcept
    {
        MelodifyMidiEvent e{};
        e.type = Type::ProgramChange;
        e.program = program;
        e.channel = channel;
        e.samplePosition = samplePos;
        e.sourceEngine = sourceEngine;
        e.sourceTrack = sourceTrack;
        return e;
    }

    [[nodiscard]] bool isNoteEvent() const noexcept
    {
        return type == Type::NoteOn || type == Type::NoteOff;
    }
};

} // namespace Melodify