#pragma once

#include <vector>

namespace Melodify
{

/// A captured note expressed in quarter-note beats (PPQ units).
struct TakeNote
{
    int note = 60;
    int channel = 1;
    int velocity = 64;
    double startBeats = 0.0;
    double endBeats = 0.0;
};

/// Light, groove-preserving cleanup applied to a finished take.
struct TakeMusicalizeOptions
{
    double bpm = 120.0;
    double gridBeats = 0.25;              // 1/16 note
    double quantizeToleranceMs = 45.0;
    double downbeatStrength = 0.90;
    double beatStrength = 0.65;
    double subdivisionStrength = 0.45;
    double legatoGapBeats = 0.25;         // 1/16 note
    double minLengthBeats = 0.25;         // 1/16 note
    double legatoGapMaxMs = 120.0;        // don't over-fill at slow tempos
    double minLengthMaxMs = 120.0;
    double barStartBeats = 0.0;
    double beatsPerBar = 4.0;
    int ticksPerQuarter = 960;
    bool enabled = true;
};

/// Pulls near-grid note starts lightly toward the grid, then joins close
/// neighbours and enforces a short minimum length. Timing is in quarter-note
/// beats; the first note is normalised to zero.
void musicalizeTake(std::vector<TakeNote>& notes,
                    const TakeMusicalizeOptions& options = {});

} // namespace Melodify
