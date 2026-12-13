#pragma once

#include <array>
#include <cstdint>

namespace Melodify
{

struct TriggerFeature
{
    float lowRatio = 0.0f;   ///< Low-band energy ratio (< 300 Hz)
    float midRatio = 0.0f;   ///< Mid-band energy ratio (300 - 2000 Hz)
    float zcr = 0.0f;        ///< Normalized zero-crossing rate (high-freq / noise indicator)
};

struct TriggerSlot
{
    static constexpr int kMaxTakes = 12;

    int midiNote = 36;
    bool enabled = false;
    bool velocitySensitive = true;
    int takeCount = 0;
    std::array<TriggerFeature, kMaxTakes> takes {};
    TriggerFeature centroid {};

    void recomputeCentroid() noexcept;
    void clearTakes() noexcept;
    bool addTake(const TriggerFeature& f) noexcept;
};

struct TriggerHit
{
    int slotIndex = -1;
    int midiNote = -1;
    int velocity = 100;
};

/**
 * @brief Real-time beatbox / percussion transient detector and 8-slot classifier.
 */
class TransientDetector
{
public:
    static constexpr int kNumSlots = 8;

    TransientDetector() = default;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    void setRefractoryMs(float ms) noexcept;

    /// Analyze an audio block. If a sharp transient is detected, returns true and populates @p outHit
    /// (and @p outFeature if training a slot).
    bool process(const float* samples,
                 int numSamples,
                 float sensitivity,
                 TriggerHit& outHit,
                 TriggerFeature& outFeature) noexcept;

    TriggerSlot& slot(int idx) noexcept;
    const TriggerSlot& slot(int idx) const noexcept;
    bool hasAnyTrainedSlot() const noexcept;

private:
    double sampleRate_ = 44100.0;
    float prevRms_ = 0.0f;
    float envFast_ = 0.0f;
    float envSlow_ = 0.0f;
    float lpState_ = 0.0f;
    float hpState_ = 0.0f;
    float prevSample_ = 0.0f;
    int cooldownSamples_ = 0;
    float refractoryMs_ = 85.0f;
    std::array<TriggerSlot, kNumSlots> slots_ {};
};

} // namespace Melodify
