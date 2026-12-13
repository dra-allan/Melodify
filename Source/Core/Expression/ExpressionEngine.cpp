#include "Expression/ExpressionEngine.h"

#include <algorithm>
#include <cmath>

namespace Melodify
{

void ExpressionEngine::prepare(double sampleRate, float smoothingMs) noexcept
{
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    smoothingMs_ = std::clamp(smoothingMs, 5.0f, 500.0f);
    reset();
}

void ExpressionEngine::reset() noexcept
{
    smoothedAmp_ = 0.0f;
    smoothedBright_ = 0.0f;
    smoothedWarmth_ = 0.5f;
    smoothedVibrato_ = 0.0f;
    smoothedBreath_ = 0.0f;
    centsHistory_.fill(0.0f);
    centsWriteIdx_ = 0;
    centsCount_ = 0;
    lastSample_ = 0.0f;
    lpState_ = 0.0f;
}

void ExpressionEngine::process(const float* mono,
                               int numSamples,
                               bool isVoiced,
                               float centsDeviation,
                               float rms,
                               ExpressionFrame& outFrame) noexcept
{
    if (mono == nullptr || numSamples <= 0)
        return;

    const float blockMs = static_cast<float>(numSamples) * 1000.0f / static_cast<float>(sampleRate_);
    const float alpha = 1.0f - std::exp(-blockMs / std::max(1.0f, smoothingMs_));

    // 1. Amplitude envelope: map -48..0 dB RMS to [0, 1]
    const float db = 20.0f * std::log10(std::max(rms, 1.0e-6f));
    const float rawAmp = std::clamp((db + 48.0f) / 42.0f, 0.0f, 1.0f);
    smoothedAmp_ += alpha * (rawAmp - smoothedAmp_);

    // 2. Spectral brightness (zero-crossing rate) & warmth (low-band energy ratio)
    int zeroCrossings = 0;
    float lowEnergy = 0.0f;
    float totalEnergy = 0.0f;
    const float lpCoeff = 0.12f;

    for (int i = 0; i < numSamples; ++i)
    {
        const float x = mono[i];
        if (i > 0 && ((x >= 0.0f) != (lastSample_ >= 0.0f)))
            ++zeroCrossings;
        lastSample_ = x;

        lpState_ += lpCoeff * (x - lpState_);
        lowEnergy += lpState_ * lpState_;
        totalEnergy += x * x;
    }

    const float zcr = static_cast<float>(zeroCrossings) / static_cast<float>(numSamples);
    const float rawBright = std::clamp(zcr * 6.0f, 0.0f, 1.0f);
    const float rawWarmth = totalEnergy > 1.0e-8f
        ? std::clamp(lowEnergy / totalEnergy, 0.0f, 1.0f)
        : 0.5f;

    smoothedBright_ += alpha * (rawBright - smoothedBright_);
    smoothedWarmth_ += alpha * (rawWarmth - smoothedWarmth_);

    // 3. Breathiness: unvoiced high-frequency energy
    const float rawBreath = (!isVoiced && rms > 0.002f) ? rawBright * rawAmp : 0.0f;
    smoothedBreath_ += alpha * (rawBreath - smoothedBreath_);

    // 4. Vibrato extent & rate from recent voiced cents deviation
    float vibExtentCents = 0.0f;
    float vibRateHz = 0.0f;
    if (isVoiced)
    {
        centsHistory_[static_cast<size_t>(centsWriteIdx_)] = centsDeviation;
        centsWriteIdx_ = (centsWriteIdx_ + 1) % kCentsHistorySize;
        if (centsCount_ < kCentsHistorySize)
            ++centsCount_;

        if (centsCount_ >= 8)
        {
            float mean = 0.0f;
            for (int i = 0; i < centsCount_; ++i)
                mean += centsHistory_[static_cast<size_t>(i)];
            mean /= static_cast<float>(centsCount_);

            float minC = 100.0f;
            float maxC = -100.0f;
            int crossings = 0;
            float prevDiff = centsHistory_[0] - mean;
            for (int i = 0; i < centsCount_; ++i)
            {
                const float diff = centsHistory_[static_cast<size_t>(i)] - mean;
                minC = std::min(minC, diff);
                maxC = std::max(maxC, diff);
                if (i > 0 && ((diff >= 0.0f) != (prevDiff >= 0.0f)))
                    ++crossings;
                prevDiff = diff;
            }

            vibExtentCents = std::max(0.0f, (maxC - minC) * 0.5f);
            const float windowSec = (static_cast<float>(centsCount_) * static_cast<float>(numSamples))
                                  / static_cast<float>(sampleRate_);
            if (windowSec > 0.01f && crossings >= 2)
                vibRateHz = static_cast<float>(crossings) / (2.0f * windowSec);
        }
    }
    else
    {
        centsCount_ = 0;
        centsWriteIdx_ = 0;
    }

    const float rawVib = (vibRateHz >= 2.5f && vibRateHz <= 10.0f)
        ? std::clamp(vibExtentCents / 50.0f, 0.0f, 1.0f)
        : 0.0f;
    smoothedVibrato_ += alpha * (rawVib - smoothedVibrato_);

    outFrame.amplitude = smoothedAmp_;
    outFrame.velocity = smoothedAmp_;
    outFrame.brightness = smoothedBright_;
    outFrame.spectralTilt = smoothedWarmth_;
    outFrame.breathIntensity = smoothedBreath_;
    outFrame.vibratoExtent = vibExtentCents;
    outFrame.vibratoRate = vibRateHz;
}

} // namespace Melodify
