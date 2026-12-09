#include "Takes/TakeMusicalizer.h"

#include <algorithm>
#include <cmath>

namespace Melodify
{

namespace
{
double clamped(double value, double low, double high)
{
    return std::max(low, std::min(value, high));
}

bool isNearWholeNumber(double value)
{
    return std::abs(value - std::round(value)) < 1.0e-6;
}

double msToBeats(double milliseconds, double bpm)
{
    return milliseconds * bpm / 60000.0;
}
} // namespace

void musicalizeTake(std::vector<TakeNote>& notes, const TakeMusicalizeOptions& options)
{
    if (notes.empty() || !options.enabled)
        return;

    std::sort(notes.begin(), notes.end(),
              [](const TakeNote& a, const TakeNote& b)
              {
                  return a.startBeats < b.startBeats;
              });

    const double bpm = options.bpm > 0.0 ? options.bpm : 120.0;
    const double grid = std::max(options.gridBeats, 1.0e-6);
    const double tolerance = msToBeats(std::max(0.0, options.quantizeToleranceMs), bpm);
    const double tick = 1.0 / std::max(1, options.ticksPerQuarter);
    const double beatsPerBar = std::max(1.0e-6, options.beatsPerBar);

    // Quantise starts only, moving the whole note so its performed length is
    // preserved. A note is skipped if the pull would collide with a neighbour.
    for (size_t i = 0; i < notes.size(); ++i)
    {
        auto& note = notes[i];
        const double nearest = std::round(note.startBeats / grid) * grid;
        const double delta = nearest - note.startBeats;

        if (std::abs(delta) > tolerance)
            continue;

        const bool onBeat = isNearWholeNumber(nearest);
        double strength = options.subdivisionStrength;

        if (onBeat)
        {
            const double bars = (nearest - options.barStartBeats) / beatsPerBar;
            const bool onDownbeat = isNearWholeNumber(bars);
            strength = onDownbeat ? options.downbeatStrength : options.beatStrength;
        }

        const double shift = delta * clamped(strength, 0.0, 1.0);
        const double candidateStart = note.startBeats + shift;
        const double candidateEnd = note.endBeats + shift;

        if (i > 0 && candidateStart < notes[i - 1].endBeats - 1.0e-9)
            continue;
        if (i + 1 < notes.size() && candidateEnd > notes[i + 1].startBeats + 1.0e-9)
            continue;

        note.startBeats = candidateStart;
        note.endBeats = candidateEnd;
    }

    const double legatoGap = std::min(options.legatoGapBeats,
                                      msToBeats(std::max(0.0, options.legatoGapMaxMs), bpm));
    const double minLength = std::min(options.minLengthBeats,
                                      msToBeats(std::max(0.0, options.minLengthMaxMs), bpm));

    // Join close notes first, then enforce the minimum length without crossing
    // the next onset. Same-pitch neighbours keep one tick so they retrigger.
    for (size_t i = 0; i < notes.size(); ++i)
    {
        auto& note = notes[i];
        const bool hasNext = i + 1 < notes.size();

        if (hasNext)
        {
            auto& next = notes[i + 1];
            const bool samePitch = note.note == next.note && note.channel == next.channel;
            const double cap = next.startBeats - (samePitch ? tick : 0.0);

            if (note.endBeats > cap)
                note.endBeats = cap;

            const double gap = next.startBeats - note.endBeats;
            if (gap >= -1.0e-9 && gap <= legatoGap)
                note.endBeats = cap;
            else if (note.endBeats < note.startBeats + minLength)
                note.endBeats = std::min(note.startBeats + minLength, cap);
        }
        else if (note.endBeats < note.startBeats + minLength)
        {
            note.endBeats = note.startBeats + minLength;
        }

        if (note.endBeats <= note.startBeats)
            note.endBeats = note.startBeats + tick;
    }

    const auto first = std::min_element(
        notes.begin(), notes.end(),
        [](const TakeNote& a, const TakeNote& b)
        {
            return a.startBeats < b.startBeats;
        });
    const double origin = first->startBeats;

    if (origin != 0.0)
        for (auto& note : notes)
        {
            note.startBeats -= origin;
            note.endBeats -= origin;
        }
}

} // namespace Melodify
