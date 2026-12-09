#pragma once

#include <cstdint>

namespace Melodify
{

/**
 * @brief Represents a single MIDI note event with full lifecycle information.
 *
 * All timing uses sample positions for exact audio-thread alignment.
 * The struct is trivially copyable for lock-free FIFO transport.
 */
struct NoteEvent
{
    enum class Type : uint8_t
    {
        NoteOn  = 0,
        NoteOff = 1
    };

    Type type = Type::NoteOn;

    int note = 60;                 ///< MIDI note number [0, 127]
    int velocity = 64;             ///< Note-on velocity [0, 127]; note-off uses release velocity
    int channel = 1;               ///< MIDI channel [1, 16]

    int64_t startSample = 0;       ///< Sample position of note-on (audio stream origin)
    int64_t endSample = 0;         ///< Sample position of note-off (0 = still active)
    int64_t eventSample = 0;       ///< Sample position of this specific event

    // Pitch bend associated with this note
    int pitchBend = 0;             ///< 14-bit pitch bend value [-8192, +8191] (center = 0)
    float centsOffset = 0.0f;      ///< Micro-tuning offset in cents

    // Expression at note onset
    float onsetVelocity = 1.0f;    ///< Normalized velocity at note start [0.0, 1.0]
    float onsetBrightness = 0.0f;  ///< Spectral centroid at onset (normalized)

    // Legato/portamento tracking
    bool isLegato = false;         ///< True when transitioning from previous note without release
    int previousNote = -1;         ///< Previous note for legato transitions (-1 = none)

    // Source identification
    int sourceEngine = 0;          ///< 0 = Live, 1 = Studio, 2+ = reserved
    int sourceTrack = 0;           ///< Track/index for multi-voice sources

    [[nodiscard]] bool isNoteOn() const noexcept { return type == Type::NoteOn; }
    [[nodiscard]] bool isNoteOff() const noexcept { return type == Type::NoteOff; }

    static NoteEvent makeNoteOn(int note, int velocity, int channel,
                                int64_t samplePos, int pitchBend = 0,
                                int sourceEngine = 0, int sourceTrack = 0) noexcept
    {
        NoteEvent e{};
        e.type = Type::NoteOn;
        e.note = note;
        e.velocity = velocity;
        e.channel = channel;
        e.startSample = samplePos;
        e.eventSample = samplePos;
        e.pitchBend = pitchBend;
        e.sourceEngine = sourceEngine;
        e.sourceTrack = sourceTrack;
        return e;
    }

    static NoteEvent makeNoteOff(int note, int channel,
                                 int64_t startSample, int64_t endSample,
                                 int releaseVelocity = 64,
                                 int sourceEngine = 0, int sourceTrack = 0) noexcept
    {
        NoteEvent e{};
        e.type = Type::NoteOff;
        e.note = note;
        e.velocity = releaseVelocity;
        e.channel = channel;
        e.startSample = startSample;
        e.endSample = endSample;
        e.eventSample = endSample;
        e.sourceEngine = sourceEngine;
        e.sourceTrack = sourceTrack;
        return e;
    }
};

} // namespace Melodify