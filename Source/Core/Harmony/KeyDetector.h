#pragma once

#include "Harmony/ScaleEngine.h"
#include <array>

namespace Melodify
{

struct DetectedKey
{
    int rootPc = 9;
    ScaleType type = ScaleType::Minor;
    int confidencePercent = 0;
    bool valid = false;
};

/**
 * @brief Real-time Krumhansl-Schmuckler key detector over a 12-bin chroma histogram.
 */
class KeyDetector
{
public:
    KeyDetector() = default;

    void reset() noexcept;
    void decay(float factor) noexcept;
    void addMidiNote(int midiNote, float weight = 1.0f) noexcept;
    void addChroma(const std::array<float, 12>& chroma, float weight = 1.0f) noexcept;

    [[nodiscard]] DetectedKey detect() const noexcept;

private:
    std::array<float, 12> chroma_ {};
    float totalWeight_ = 0.0f;
};

} // namespace Melodify
