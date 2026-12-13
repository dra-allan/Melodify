#include "Harmony/KeyDetector.h"

#include <algorithm>
#include <cmath>

namespace Melodify
{

namespace
{
constexpr std::array<float, 12> kMajorProfile = {
    6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f,
    2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f
};

constexpr std::array<float, 12> kMinorProfile = {
    6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f,
    2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f
};

float pearsonCorrelation(const std::array<float, 12>& chroma,
                         const std::array<float, 12>& profile,
                         int rootOffset) noexcept
{
    float meanC = 0.0f;
    float meanP = 0.0f;
    for (int i = 0; i < 12; ++i)
    {
        meanC += chroma[static_cast<size_t>((i + rootOffset) % 12)];
        meanP += profile[static_cast<size_t>(i)];
    }
    meanC /= 12.0f;
    meanP /= 12.0f;

    float num = 0.0f;
    float denC = 0.0f;
    float denP = 0.0f;
    for (int i = 0; i < 12; ++i)
    {
        const float dc = chroma[static_cast<size_t>((i + rootOffset) % 12)] - meanC;
        const float dp = profile[static_cast<size_t>(i)] - meanP;
        num += dc * dp;
        denC += dc * dc;
        denP += dp * dp;
    }

    const float denom = std::sqrt(denC * denP);
    return denom > 1.0e-8f ? (num / denom) : 0.0f;
}
} // namespace

void KeyDetector::reset() noexcept
{
    chroma_.fill(0.0f);
    totalWeight_ = 0.0f;
}

void KeyDetector::decay(float factor) noexcept
{
    const float f = std::clamp(factor, 0.0f, 1.0f);
    totalWeight_ = 0.0f;
    for (float& bin : chroma_)
    {
        bin *= f;
        totalWeight_ += bin;
    }
}

void KeyDetector::addMidiNote(int midiNote, float weight) noexcept
{
    if (midiNote < 0 || midiNote > 127 || weight <= 0.0f)
        return;

    const int pc = ((midiNote % 12) + 12) % 12;
    chroma_[static_cast<size_t>(pc)] += weight;
    totalWeight_ += weight;
}

void KeyDetector::addChroma(const std::array<float, 12>& chroma, float weight) noexcept
{
    if (weight <= 0.0f)
        return;

    float frameSum = 0.0f;
    for (size_t i = 0; i < 12; ++i)
        frameSum += std::max(0.0f, chroma[i]);

    if (frameSum <= 1.0e-6f)
        return;

    // Normalize per-frame chroma so loud or bass-heavy frames don't swamp the histogram.
    const float inv = weight / frameSum;
    for (size_t i = 0; i < 12; ++i)
    {
        const float v = std::max(0.0f, chroma[i]) * inv;
        chroma_[i] += v;
        totalWeight_ += v;
    }
}

DetectedKey KeyDetector::detect() const noexcept
{
    DetectedKey result;
    if (totalWeight_ < 3.0f)
        return result;

    // Diatonic bitmasks (relative to root) for in-scale energy verification
    constexpr uint16_t kRelMajorMask =
        (1u << 0) | (1u << 2) | (1u << 4) | (1u << 5) | (1u << 7) | (1u << 9) | (1u << 11);
    constexpr uint16_t kRelMinorMask =
        (1u << 0) | (1u << 2) | (1u << 3) | (1u << 5) | (1u << 7) | (1u << 8) | (1u << 10);

    auto diatonicRatio = [&](uint16_t relMask, int root) -> float
    {
        float inScale = 0.0f;
        for (int i = 0; i < 12; ++i)
        {
            if (relMask & (1u << i))
                inScale += chroma_[static_cast<size_t>((i + root) % 12)];
        }
        return totalWeight_ > 0.0f ? (inScale / totalWeight_) : 0.0f;
    };

    float bestScore = -2.0f;
    float bestCorr = -2.0f;
    int bestRoot = 0;
    ScaleType bestType = ScaleType::Major;

    for (int root = 0; root < 12; ++root)
    {
        const float majCorr = pearsonCorrelation(chroma_, kMajorProfile, root);
        const float majRatio = diatonicRatio(kRelMajorMask, root);
        const float majScore = 0.70f * majCorr + 0.30f * (majRatio * 2.0f - 1.0f);
        if (majScore > bestScore)
        {
            bestScore = majScore;
            bestCorr = majCorr;
            bestRoot = root;
            bestType = ScaleType::Major;
        }

        const float minCorr = pearsonCorrelation(chroma_, kMinorProfile, root);
        const float minRatio = diatonicRatio(kRelMinorMask, root);
        const float minScore = 0.70f * minCorr + 0.30f * (minRatio * 2.0f - 1.0f);
        if (minScore > bestScore)
        {
            bestScore = minScore;
            bestCorr = minCorr;
            bestRoot = root;
            bestType = ScaleType::Minor;
        }
    }

    result.valid = bestCorr > 0.15f;
    result.rootPc = bestRoot;
    result.type = bestType;
    const float conf = std::clamp(bestCorr * 100.0f, 0.0f, 99.0f);
    result.confidencePercent = static_cast<int>(std::round(conf));
    return result;
}

} // namespace Melodify
