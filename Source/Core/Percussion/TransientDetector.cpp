#include "Percussion/TransientDetector.h"

#include <algorithm>
#include <cmath>

namespace Melodify
{

void TriggerSlot::recomputeCentroid() noexcept
{
    if (takeCount <= 0)
    {
        centroid = {};
        enabled = false;
        return;
    }

    float sumLow = 0.0f, sumMid = 0.0f, sumZcr = 0.0f;
    for (int i = 0; i < takeCount; ++i)
    {
        sumLow += takes[static_cast<size_t>(i)].lowRatio;
        sumMid += takes[static_cast<size_t>(i)].midRatio;
        sumZcr += takes[static_cast<size_t>(i)].zcr;
    }
    const float inv = 1.0f / static_cast<float>(takeCount);
    centroid.lowRatio = sumLow * inv;
    centroid.midRatio = sumMid * inv;
    centroid.zcr = sumZcr * inv;
    enabled = true;
}

void TriggerSlot::clearTakes() noexcept
{
    takeCount = 0;
    centroid = {};
    enabled = false;
}

bool TriggerSlot::addTake(const TriggerFeature& f) noexcept
{
    if (takeCount >= kMaxTakes)
        return false;
    takes[static_cast<size_t>(takeCount++)] = f;
    recomputeCentroid();
    return true;
}

void TransientDetector::prepare(double sampleRate) noexcept
{
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    // Default GM drum notes for the 8 slots: Kick, Snare, Closed Hat, Open Hat, Clap, Rim, Tom, Crash
    static constexpr std::array<int, kNumSlots> kDefaultNotes = { 36, 38, 42, 46, 39, 37, 45, 49 };
    for (int i = 0; i < kNumSlots; ++i)
        slots_[static_cast<size_t>(i)].midiNote = kDefaultNotes[static_cast<size_t>(i)];
    reset();
}

void TransientDetector::setRefractoryMs(float ms) noexcept
{
    refractoryMs_ = std::clamp(ms, 10.0f, 500.0f);
}

void TransientDetector::reset() noexcept
{
    prevRms_ = 0.0f;
    envFast_ = 0.0f;
    envSlow_ = 0.0f;
    lpState_ = 0.0f;
    hpState_ = 0.0f;
    prevSample_ = 0.0f;
    cooldownSamples_ = 0;
}

TriggerSlot& TransientDetector::slot(int idx) noexcept
{
    return slots_[static_cast<size_t>(std::clamp(idx, 0, kNumSlots - 1))];
}

const TriggerSlot& TransientDetector::slot(int idx) const noexcept
{
    return slots_[static_cast<size_t>(std::clamp(idx, 0, kNumSlots - 1))];
}

bool TransientDetector::hasAnyTrainedSlot() const noexcept
{
    for (const auto& s : slots_)
        if (s.enabled && s.takeCount > 0)
            return true;
    return false;
}

bool TransientDetector::process(const float* samples,
                                int numSamples,
                                float sensitivity,
                                TriggerHit& outHit,
                                TriggerFeature& outFeature) noexcept
{
    outHit = {};
    outFeature = {};
    if (samples == nullptr || numSamples <= 0)
        return false;

    if (cooldownSamples_ > 0)
        cooldownSamples_ = std::max(0, cooldownSamples_ - numSamples);

    const float sens = std::clamp(sensitivity, 0.0f, 1.0f);
    const float minRms = 0.035f - sens * 0.025f; // 0.035 (low sens) .. 0.010 (high sens)
    const float ratioThreshold = 2.6f - sens * 1.0f;

    const float lpAlpha = std::clamp(2.0f * 3.1415926f * 300.0f / static_cast<float>(sampleRate_), 0.005f, 0.3f);
    const float hpAlpha = std::clamp(2.0f * 3.1415926f * 2000.0f / static_cast<float>(sampleRate_), 0.05f, 0.7f);

    double totalSq = 0.0;
    double lowSq = 0.0;
    double midSq = 0.0;
    int zcrCount = 0;

    for (int i = 0; i < numSamples; ++i)
    {
        const float x = samples[i];
        totalSq += static_cast<double>(x) * x;

        lpState_ += lpAlpha * (x - lpState_);
        const float high = x - lpState_;
        hpState_ += hpAlpha * (high - hpState_);
        const float mid = high - hpState_;

        lowSq += static_cast<double>(lpState_) * lpState_;
        midSq += static_cast<double>(mid) * mid;

        if ((x >= 0.0f) != (prevSample_ >= 0.0f))
            ++zcrCount;
        prevSample_ = x;
    }

    const float rms = static_cast<float>(std::sqrt(totalSq / static_cast<double>(numSamples)));
    envFast_ = 0.5f * rms + 0.5f * envFast_;
    envSlow_ = 0.08f * rms + 0.92f * envSlow_;

    const bool onset = cooldownSamples_ == 0
                    && rms >= minRms
                    && rms > prevRms_ * ratioThreshold
                    && envFast_ > envSlow_ * 1.45f;

    prevRms_ = rms;
    if (!onset)
        return false;

    cooldownSamples_ = static_cast<int>(sampleRate_ * refractoryMs_ * 0.001);

    const double eps = 1.0e-9;
    outFeature.lowRatio = static_cast<float>(lowSq / (totalSq + eps));
    outFeature.midRatio = static_cast<float>(midSq / (totalSq + eps));
    outFeature.zcr = std::clamp(static_cast<float>(zcrCount) / static_cast<float>(numSamples) * 2.5f, 0.0f, 1.0f);

    // Match against nearest trained slot
    int bestSlot = -1;
    float bestDist = 1.0e9f;
    for (int i = 0; i < kNumSlots; ++i)
    {
        const auto& s = slots_[static_cast<size_t>(i)];
        if (!s.enabled || s.takeCount <= 0)
            continue;
        const float dl = outFeature.lowRatio - s.centroid.lowRatio;
        const float dm = outFeature.midRatio - s.centroid.midRatio;
        const float dz = outFeature.zcr - s.centroid.zcr;
        const float dist = dl * dl + dm * dm + dz * dz;
        if (dist < bestDist)
        {
            bestDist = dist;
            bestSlot = i;
        }
    }

    if (bestSlot >= 0)
    {
        const auto& s = slots_[static_cast<size_t>(bestSlot)];
        outHit.slotIndex = bestSlot;
        outHit.midiNote = s.midiNote;
        if (s.velocitySensitive)
        {
            const float db = 20.0f * std::log10(std::max(rms, 1.0e-6f));
            const float norm = std::clamp((db + 42.0f) / 36.0f, 0.0f, 1.0f);
            outHit.velocity = std::clamp(static_cast<int>(std::round(40.0f + norm * 87.0f)), 1, 127);
        }
        else
        {
            outHit.velocity = 110;
        }
    }

    return true;
}

} // namespace Melodify
