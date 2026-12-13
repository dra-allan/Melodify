#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace Melodify
{

enum class ScaleType : int
{
    Chromatic = 0,
    Major,
    Minor,
    PentatonicMajor,
    PentatonicMinor,
    Blues,
    Dorian,
    Mixolydian,
    HarmonicMinor,
    Custom,
    Count
};

enum class ChordMode : int
{
    Off = 0,
    Triads,
    Sevenths,
    Sus4,
    Add9,
    Power5th,
    Octave,
    Advanced,
    Count
};

struct ScaleMatch
{
    int rootPc = 0;
    ScaleType type = ScaleType::Major;
    int matchPercent = 0;
    uint16_t mask = 0x0FFF;
};

namespace ScaleEngine
{

/// Return the 12-bit absolute pitch-class bitmask (bit 0 = C .. bit 11 = B).
/// For ScaleType::Custom, returns (customMask | (1u << rootPc)) & 0x0FFF.
uint16_t getScaleMask(ScaleType type, int rootPc, uint16_t customMask = 0x0FFF) noexcept;

/// Quantize a MIDI note to the nearest pitch class allowed by @p mask.
/// @p stickinessPercent (0..100) biases toward @p previousQuantizedNote when
/// the input is near a boundary between two scale degrees.
int quantizeNote(int midiNote,
                 int rootPc,
                 uint16_t mask,
                 int stickinessPercent = 70,
                 float centsDeviation = 0.0f,
                 int previousQuantizedNote = -1) noexcept;

/// Rank built-in scales against @p observedMask (12-bit pitch-class set) and
/// write up to 4 best matches into @p outMatches. Returns number of matches.
int suggestScales(uint16_t observedMask, std::array<ScaleMatch, 4>& outMatches) noexcept;

/// Expand a quantized MIDI note into a chord according to @p mode and @p scaleMask.
/// Writes up to 4 MIDI notes into @p outNotes and returns the note count (1..4).
int expandChord(int rootMidiNote,
                ChordMode mode,
                uint16_t scaleMask,
                std::array<int, 4>& outNotes) noexcept;

/// Quantize up to 4 simultaneous MIDI notes to @p mask, deduplicate, and sort ascending.
/// Returns the deduplicated note count (0..4).
int quantizeChord(std::array<int, 4>& notes,
                  int count,
                  int rootPc,
                  uint16_t mask,
                  int stickinessPercent = 70) noexcept;

/// Invert/shift chord voices by +/-12 semitones so they stay close to @p targetCenterMidi
/// (keeping chords in the same octave zone across a progression).
void voiceLeadChord(std::array<int, 4>& notes, int count, int targetCenterMidi) noexcept;

/// Identify a human-readable chord symbol (e.g. "Emaj", "C#m7", "G5") from 1..4 MIDI notes.
std::string identifyChordName(const int* notes, int count);

const char* pitchClassName(int pc) noexcept;
const char* scaleTypeName(ScaleType type) noexcept;
const char* chordModeName(ChordMode mode) noexcept;
std::string formatScaleNotes(uint16_t mask, int rootPc);
int countNotesInMask(uint16_t mask) noexcept;

} // namespace ScaleEngine

} // namespace Melodify
