#include "Harmony/ScaleEngine.h"

#include <algorithm>
#include <cmath>

namespace Melodify
{
namespace ScaleEngine
{

namespace
{
constexpr int kNumPitchClasses = 12;

// Relative interval bitmasks (bit 0 = root)
constexpr uint16_t kRelChromatic       = 0x0FFF; // all 12
constexpr uint16_t kRelMajor           = (1u << 0) | (1u << 2) | (1u << 4) | (1u << 5) | (1u << 7) | (1u << 9) | (1u << 11);
constexpr uint16_t kRelMinor           = (1u << 0) | (1u << 2) | (1u << 3) | (1u << 5) | (1u << 7) | (1u << 8) | (1u << 10);
constexpr uint16_t kRelPentatonicMajor = (1u << 0) | (1u << 2) | (1u << 4) | (1u << 7) | (1u << 9);
constexpr uint16_t kRelPentatonicMinor = (1u << 0) | (1u << 3) | (1u << 5) | (1u << 7) | (1u << 10);
constexpr uint16_t kRelBlues           = (1u << 0) | (1u << 3) | (1u << 5) | (1u << 6) | (1u << 7) | (1u << 10);
constexpr uint16_t kRelDorian          = (1u << 0) | (1u << 2) | (1u << 3) | (1u << 5) | (1u << 7) | (1u << 9) | (1u << 10);
constexpr uint16_t kRelMixolydian      = (1u << 0) | (1u << 2) | (1u << 4) | (1u << 5) | (1u << 7) | (1u << 9) | (1u << 10);
constexpr uint16_t kRelHarmonicMinor   = (1u << 0) | (1u << 2) | (1u << 3) | (1u << 5) | (1u << 7) | (1u << 8) | (1u << 11);

int wrapPc(int pc) noexcept
{
    const int m = pc % kNumPitchClasses;
    return m < 0 ? m + kNumPitchClasses : m;
}

uint16_t rotateMask(uint16_t relMask, int rootPc) noexcept
{
    const int r = wrapPc(rootPc);
    uint16_t out = 0;
    for (int i = 0; i < kNumPitchClasses; ++i)
    {
        if (relMask & (1u << i))
            out |= static_cast<uint16_t>(1u << ((i + r) % kNumPitchClasses));
    }
    return out;
}

uint16_t relativeMaskFor(ScaleType type) noexcept
{
    switch (type)
    {
        case ScaleType::Chromatic:       return kRelChromatic;
        case ScaleType::Major:           return kRelMajor;
        case ScaleType::Minor:           return kRelMinor;
        case ScaleType::PentatonicMajor: return kRelPentatonicMajor;
        case ScaleType::PentatonicMinor: return kRelPentatonicMinor;
        case ScaleType::Blues:           return kRelBlues;
        case ScaleType::Dorian:          return kRelDorian;
        case ScaleType::Mixolydian:      return kRelMixolydian;
        case ScaleType::HarmonicMinor:   return kRelHarmonicMinor;
        case ScaleType::Custom:
        case ScaleType::Count:
        default:                         return kRelChromatic;
    }
}

int popcount12(uint16_t mask) noexcept
{
    int count = 0;
    for (int i = 0; i < kNumPitchClasses; ++i)
    {
        if (mask & (1u << i))
            ++count;
    }
    return count;
}
} // namespace

uint16_t getScaleMask(ScaleType type, int rootPc, uint16_t customMask) noexcept
{
    const int r = wrapPc(rootPc);
    if (type == ScaleType::Custom)
        return static_cast<uint16_t>((customMask | (1u << r)) & 0x0FFFu);

    return rotateMask(relativeMaskFor(type), r);
}

int quantizeNote(int midiNote,
                 int rootPc,
                 uint16_t mask,
                 int stickinessPercent,
                 float centsDeviation,
                 int previousQuantizedNote) noexcept
{
    const int clamped = std::clamp(midiNote, 0, 127);
    const uint16_t effectiveMask = (mask & 0x0FFFu) == 0 ? 0x0FFFu : static_cast<uint16_t>(mask & 0x0FFFu);

    if (effectiveMask == 0x0FFFu)
        return clamped;

    const int pc = wrapPc(clamped);
    if (effectiveMask & (1u << pc))
    {
        // Even when the detected pitch is an in-scale note, high stickiness (>75%)
        // resists brief 1-semitone boundary chatter when centsDeviation is near the edge.
        if (stickinessPercent >= 80 && previousQuantizedNote >= 0 && previousQuantizedNote <= 127)
        {
            const int prevPc = wrapPc(previousQuantizedNote);
            if ((effectiveMask & (1u << prevPc))
                && std::abs(clamped - previousQuantizedNote) == 1
                && std::abs(centsDeviation) > 30.0f)
            {
                return previousQuantizedNote;
            }
        }
        return clamped;
    }

    // Stickiness: when the input falls on an out-of-scale semitone, hold the previous
    // scale note if within the stickiness window (1 semitone at >=50%, 2 semitones at >=85%).
    if (previousQuantizedNote >= 0 && previousQuantizedNote <= 127)
    {
        const int prevPc = wrapPc(previousQuantizedNote);
        const int dist = std::abs(clamped - previousQuantizedNote);
        const int maxHoldSemi = stickinessPercent >= 85 ? 2 : (stickinessPercent >= 50 ? 1 : 0);
        if ((effectiveMask & (1u << prevPc)) && dist <= maxHoldSemi)
            return previousQuantizedNote;
    }

    int bestNote = clamped;
    int bestDist = 100;
    // Search +/- 6 semitones for the nearest allowed pitch class
    for (int offset = 1; offset <= 6; ++offset)
    {
        const int up = clamped + offset;
        const int down = clamped - offset;
        const bool upOk = up <= 127 && (effectiveMask & (1u << wrapPc(up)));
        const bool downOk = down >= 0 && (effectiveMask & (1u << wrapPc(down)));

        if (upOk && downOk)
        {
            // Tie-break using cents deviation, then root preference, then down
            if (centsDeviation > 0.0f)
                bestNote = up;
            else if (centsDeviation < 0.0f)
                bestNote = down;
            else if (wrapPc(up) == wrapPc(rootPc))
                bestNote = up;
            else
                bestNote = down;
            bestDist = offset;
            break;
        }
        if (upOk)
        {
            bestNote = up;
            bestDist = offset;
            break;
        }
        if (downOk)
        {
            bestNote = down;
            bestDist = offset;
            break;
        }
    }

    (void) bestDist;
    return std::clamp(bestNote, 0, 127);
}

int suggestScales(uint16_t observedMask, std::array<ScaleMatch, 4>& outMatches) noexcept
{
    const uint16_t obs = static_cast<uint16_t>(observedMask & 0x0FFFu);
    const int obsCount = popcount12(obs);

    static constexpr std::array<ScaleType, 7> kCandidateTypes = {{
        ScaleType::Minor,
        ScaleType::Major,
        ScaleType::PentatonicMinor,
        ScaleType::PentatonicMajor,
        ScaleType::Dorian,
        ScaleType::Mixolydian,
        ScaleType::Blues
    }};

    struct Scored
    {
        ScaleMatch match;
        int sortScore = 0;
    };
    std::array<Scored, 12 * kCandidateTypes.size()> all {};
    size_t n = 0;

    for (const auto type : kCandidateTypes)
    {
        for (int root = 0; root < kNumPitchClasses; ++root)
        {
            const uint16_t mask = getScaleMask(type, root);
            const int scaleCount = popcount12(mask);
            int pct = 100;
            int sortScore = 0;

            if (obsCount > 0)
            {
                const int hits = popcount12(static_cast<uint16_t>(obs & mask));
                pct = (hits * 100) / obsCount;
                // Prefer exact coverage, then compact scales (e.g., pentatonic when 5 notes),
                // and prefer root being in the observed set.
                const bool rootHit = (obs & (1u << root)) != 0;
                sortScore = pct * 1000 + (rootHit ? 50 : 0) - scaleCount;
            }
            else
            {
                // Default ranking when nothing sung yet: A Minor, C Major, A Pentatonic, D Dorian
                if (root == 9 && type == ScaleType::Minor) sortScore = 10000;
                else if (root == 0 && type == ScaleType::Major) sortScore = 9900;
                else if (root == 9 && type == ScaleType::PentatonicMinor) sortScore = 8600;
                else if (root == 2 && type == ScaleType::Dorian) sortScore = 7800;
                else sortScore = 5000 - root;
                pct = sortScore / 100;
            }

            all[n++] = { ScaleMatch{ root, type, pct, mask }, sortScore };
        }
    }

    std::partial_sort(all.begin(), all.begin() + 4, all.begin() + static_cast<std::ptrdiff_t>(n),
                      [](const Scored& a, const Scored& b)
                      {
                          if (a.sortScore != b.sortScore)
                              return a.sortScore > b.sortScore;
                          return a.match.rootPc < b.match.rootPc;
                      });

    for (size_t i = 0; i < 4; ++i)
        outMatches[i] = all[i].match;

    return 4;
}

int expandChord(int rootMidiNote,
                ChordMode mode,
                uint16_t scaleMask,
                std::array<int, 4>& outNotes) noexcept
{
    const int root = std::clamp(rootMidiNote, 0, 127);
    outNotes = { root, -1, -1, -1 };

    if (mode == ChordMode::Off || mode == ChordMode::Count)
        return 1;

    const uint16_t mask = static_cast<uint16_t>(scaleMask & 0x0FFFu);
    const bool hasDiatonicScale = mask != 0 && mask != 0x0FFFu && popcount12(mask) >= 5;

    auto nthScaleDegreeAbove = [&](int startNote, int degreeOffset) -> int
    {
        if (!hasDiatonicScale)
            return -1;

        int found = 0;
        for (int semi = 1; semi <= 24; ++semi)
        {
            const int candidate = startNote + semi;
            if (candidate > 127)
                break;
            if (mask & (1u << wrapPc(candidate)))
            {
                if (++found == degreeOffset)
                    return candidate;
            }
        }
        return -1;
    };

    int count = 1;
    auto pushNote = [&](int n)
    {
        if (n >= 0 && n <= 127 && count < 4)
            outNotes[static_cast<size_t>(count++)] = n;
    };

    switch (mode)
    {
        case ChordMode::Triads:
        {
            const int third = hasDiatonicScale ? nthScaleDegreeAbove(root, 2) : (root + 4);
            const int fifth = hasDiatonicScale ? nthScaleDegreeAbove(root, 4) : (root + 7);
            pushNote(third >= 0 ? third : root + 4);
            pushNote(fifth >= 0 ? fifth : root + 7);
            break;
        }
        case ChordMode::Sevenths:
        {
            const int third = hasDiatonicScale ? nthScaleDegreeAbove(root, 2) : (root + 4);
            const int fifth = hasDiatonicScale ? nthScaleDegreeAbove(root, 4) : (root + 7);
            const int seventh = hasDiatonicScale ? nthScaleDegreeAbove(root, 6) : (root + 10);
            pushNote(third >= 0 ? third : root + 4);
            pushNote(fifth >= 0 ? fifth : root + 7);
            pushNote(seventh >= 0 ? seventh : root + 10);
            break;
        }
        case ChordMode::Sus4:
        {
            const int fourth = hasDiatonicScale ? nthScaleDegreeAbove(root, 3) : (root + 5);
            const int fifth  = hasDiatonicScale ? nthScaleDegreeAbove(root, 4) : (root + 7);
            pushNote(fourth >= 0 ? fourth : root + 5);
            pushNote(fifth >= 0 ? fifth : root + 7);
            break;
        }
        case ChordMode::Add9:
        {
            const int third = hasDiatonicScale ? nthScaleDegreeAbove(root, 2) : (root + 4);
            const int fifth = hasDiatonicScale ? nthScaleDegreeAbove(root, 4) : (root + 7);
            const int ninth = hasDiatonicScale ? nthScaleDegreeAbove(root, 8) : (root + 14);
            pushNote(third >= 0 ? third : root + 4);
            pushNote(fifth >= 0 ? fifth : root + 7);
            pushNote(ninth >= 0 ? ninth : root + 14);
            break;
        }
        case ChordMode::Power5th:
        {
            const int fifth = hasDiatonicScale ? nthScaleDegreeAbove(root, 4) : (root + 7);
            pushNote(fifth >= 0 ? fifth : root + 7);
            pushNote(root + 12);
            break;
        }
        case ChordMode::Octave:
            pushNote(root + 12);
            break;
        case ChordMode::Advanced:
        {
            // Advanced Spread: Triad [R, 3rd, 5th] -> move 3rd up an octave (3rd+12)
            // and duplicate bass note up an octave (R+12) -> [R, 5th, R+12, 3rd+12].
            const int third = hasDiatonicScale ? nthScaleDegreeAbove(root, 2) : (root + 4);
            const int fifth = hasDiatonicScale ? nthScaleDegreeAbove(root, 4) : (root + 7);
            const int t = third >= 0 ? third : (root + 4);
            const int f = fifth >= 0 ? fifth : (root + 7);
            pushNote(f);
            pushNote(root + 12);
            pushNote(t + 12);
            break;
        }
        case ChordMode::Off:
        case ChordMode::Count:
        default:
            break;
    }

    return count;
}

int quantizeChord(std::array<int, 4>& notes,
                  int count,
                  int rootPc,
                  uint16_t mask,
                  int stickinessPercent) noexcept
{
    const int n = std::clamp(count, 0, 4);
    if (n <= 0)
        return 0;

    std::array<int, 4> out { -1, -1, -1, -1 };
    int outCount = 0;

    for (int i = 0; i < n; ++i)
    {
        if (notes[static_cast<size_t>(i)] < 0)
            continue;
        const int q = quantizeNote(notes[static_cast<size_t>(i)], rootPc, mask, stickinessPercent, 0.0f, -1);
        bool dup = false;
        for (int j = 0; j < outCount; ++j)
        {
            if (out[static_cast<size_t>(j)] == q)
            {
                dup = true;
                break;
            }
        }
        if (!dup && outCount < 4)
            out[static_cast<size_t>(outCount++)] = q;
    }

    std::sort(out.begin(), out.begin() + outCount);
    notes = out;
    return outCount;
}

void voiceLeadChord(std::array<int, 4>& notes, int count, int targetCenterMidi) noexcept
{
    if (count <= 1 || targetCenterMidi <= 0)
        return;

    // Shift each chord voice by +/-12 semitones to minimize distance to targetCenterMidi
    // while keeping voices inside a comfortable [36..88] range.
    for (int i = 0; i < count; ++i)
    {
        int n = notes[static_cast<size_t>(i)];
        if (n < 0)
            continue;
        while (n - targetCenterMidi > 6 && n - 12 >= 36)
            n -= 12;
        while (targetCenterMidi - n > 6 && n + 12 <= 88)
            n += 12;
        notes[static_cast<size_t>(i)] = n;
    }

    // Deduplicate in case two voices collapsed onto the same octave, then sort ascending
    std::sort(notes.begin(), notes.begin() + count);
}

std::string identifyChordName(const int* notes, int count)
{
    if (notes == nullptr || count <= 0)
        return "--";

    if (count == 1)
    {
        const int n = std::clamp(notes[0], 0, 127);
        const int oct = (n / 12) - 1;
        return std::string(pitchClassName(n % 12)) + std::to_string(oct);
    }

    uint16_t pcMask = 0;
    int lowestNote = 128;
    for (int i = 0; i < count; ++i)
    {
        if (notes[i] < 0)
            continue;
        const int n = std::clamp(notes[i], 0, 127);
        pcMask |= static_cast<uint16_t>(1u << (n % 12));
        lowestNote = std::min(lowestNote, n);
    }

    if (pcMask == 0 || lowestNote > 127)
        return "--";

    const int uniquePcs = popcount12(pcMask);
    const int bassPc = lowestNote % 12;

    if (uniquePcs == 1)
        return std::string(pitchClassName(bassPc)) + " oct";

    struct Pattern { uint16_t relMask; const char* suffix; };
    static constexpr std::array<Pattern, 10> kPatterns = {{
        { (1u << 0) | (1u << 4) | (1u << 7) | (1u << 11), "maj7" },
        { (1u << 0) | (1u << 3) | (1u << 7) | (1u << 10), "m7"   },
        { (1u << 0) | (1u << 4) | (1u << 7) | (1u << 10), "7"    },
        { (1u << 0) | (1u << 2) | (1u << 4) | (1u << 7),  "add9" },
        { (1u << 0) | (1u << 4) | (1u << 7),              "maj"  },
        { (1u << 0) | (1u << 3) | (1u << 7),              "m"    },
        { (1u << 0) | (1u << 3) | (1u << 6),              "dim"  },
        { (1u << 0) | (1u << 4) | (1u << 8),              "aug"  },
        { (1u << 0) | (1u << 5) | (1u << 7),              "sus4" },
        { (1u << 0) | (1u << 7),                          "5"    }
    }};

    // Try bass note first as root, then other present pitch classes (inversions)
    for (int pass = 0; pass < 2; ++pass)
    {
        for (int root = 0; root < 12; ++root)
        {
            if (pass == 0 && root != bassPc)
                continue;
            if ((pcMask & (1u << root)) == 0)
                continue;

            // Rotate pcMask down by root
            uint16_t rel = 0;
            for (int i = 0; i < 12; ++i)
            {
                if (pcMask & (1u << ((root + i) % 12)))
                    rel |= static_cast<uint16_t>(1u << i);
            }

            for (const auto& pat : kPatterns)
            {
                if (rel == pat.relMask)
                    return std::string(pitchClassName(root)) + pat.suffix;
            }
        }
    }

    // Fallback: partial triad match (e.g., 3rd+root or root+fifth+ext)
    if ((pcMask & (1u << ((bassPc + 4) % 12))) != 0)
        return std::string(pitchClassName(bassPc)) + "maj";
    if ((pcMask & (1u << ((bassPc + 3) % 12))) != 0)
        return std::string(pitchClassName(bassPc)) + "m";

    return std::string(pitchClassName(bassPc)) + " chd";
}

const char* pitchClassName(int pc) noexcept
{
    static constexpr const char* kNames[12] = {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
    };
    return kNames[wrapPc(pc)];
}

const char* scaleTypeName(ScaleType type) noexcept
{
    switch (type)
    {
        case ScaleType::Chromatic:       return "Chromatic";
        case ScaleType::Major:           return "Major";
        case ScaleType::Minor:           return "Minor";
        case ScaleType::PentatonicMajor: return "Pentatonic Maj";
        case ScaleType::PentatonicMinor: return "Pentatonic Min";
        case ScaleType::Blues:           return "Blues";
        case ScaleType::Dorian:          return "Dorian";
        case ScaleType::Mixolydian:      return "Mixolydian";
        case ScaleType::HarmonicMinor:   return "Harmonic Min";
        case ScaleType::Custom:          return "Custom";
        case ScaleType::Count:
        default:                         return "Chromatic";
    }
}

const char* chordModeName(ChordMode mode) noexcept
{
    switch (mode)
    {
        case ChordMode::Off:      return "Off";
        case ChordMode::Triads:   return "Triads";
        case ChordMode::Sevenths: return "7ths";
        case ChordMode::Sus4:     return "Sus4";
        case ChordMode::Add9:     return "Add9";
        case ChordMode::Power5th: return "Power 5th";
        case ChordMode::Octave:   return "Octave";
        case ChordMode::Advanced: return "Adv Spread";
        case ChordMode::Count:
        default:                  return "Off";
    }
}

std::string formatScaleNotes(uint16_t mask, int rootPc)
{
    std::string out;
    const int r = wrapPc(rootPc);
    for (int offset = 0; offset < kNumPitchClasses; ++offset)
    {
        const int pc = (r + offset) % kNumPitchClasses;
        if (mask & (1u << pc))
        {
            if (!out.empty())
                out += ' ';
            out += pitchClassName(pc);
        }
    }
    return out;
}

int countNotesInMask(uint16_t mask) noexcept
{
    return popcount12(static_cast<uint16_t>(mask & 0x0FFFu));
}

} // namespace ScaleEngine
} // namespace Melodify
