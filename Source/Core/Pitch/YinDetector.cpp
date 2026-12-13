#include "Pitch/YinDetector.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace Melodify
{

bool YinDetector::prepare(const EngineConfiguration& config)
{
    sampleRate_ = config.sampleRate;
    minPeriodSamples_ = static_cast<int>(std::ceil(sampleRate_ / config.maxFrequencyHz));
    maxPeriodSamples_ = static_cast<int>(std::floor(sampleRate_ / config.minFrequencyHz));

    // Clamp to reasonable bounds
    minPeriodSamples_ = std::max(2, minPeriodSamples_);
    maxPeriodSamples_ = std::min(maxPeriodSamples_, static_cast<int>(sampleRate_ / 40.0));

    confidenceThreshold_ = config.confidenceThreshold;
    yinThreshold_ = config.yinThreshold;
    pitchSmoothingMs_ = config.pitchSmoothingMs;
    referenceA4Hz_ = std::clamp(config.referenceA4Hz, 430.0f, 450.0f);

    // Allocate for the worst case (lowest allowed pitch = 40 Hz) so that later
    // re-configuration from the audio thread (e.g. a minFrequency change) only
    // resizes within the existing capacity and never allocates.
    const int worstMaxPeriod = std::max(2, static_cast<int>(std::floor(sampleRate_ / 40.0)));
    const int required = worstMaxPeriod + 2;

    if (static_cast<int>(cmndf_.capacity()) < required)
        cmndf_.reserve(static_cast<size_t>(required));

    cmndf_.resize(static_cast<size_t>(required), 1.0f);
    std::fill(cmndf_.begin(), cmndf_.end(), 1.0f);

    lastFrequencyHz_ = 0.0;
    smoothedFrequencyHz_ = 0.0;
    frameCount_ = 0;
    prepared_ = true;

    return true;
}

bool YinDetector::process(const float* input, int numSamples,
                          const AudioFrameMetadata& metadata,
                          PitchFrame& outFrame)
{
    if (!prepared_ || numSamples < maxPeriodSamples_ + 2)
    {
        outFrame.reset();
        return false;
    }

    // Compute RMS first (quick silence check)
    float rms = calculateRMS(input, numSamples);
    outFrame.rms = rms;
    outFrame.timestampSeconds = metadata.timestampSeconds;
    outFrame.samplePosition = metadata.samplePosition;
    outFrame.midiChannel = 1;

    // Silence gate (-66 dB)
    if (rms < 0.0005f)
    {
        outFrame.reset();
        outFrame.rms = rms;
        outFrame.timestampSeconds = metadata.timestampSeconds;
        outFrame.samplePosition = metadata.samplePosition;
        return false;
    }

    const int maxLag = std::min(maxPeriodSamples_, numSamples / 2);
    const int minLag = std::max(2, minPeriodSamples_);
    if (maxLag <= minLag)
    {
        outFrame.reset();
        outFrame.rms = rms;
        outFrame.timestampSeconds = metadata.timestampSeconds;
        outFrame.samplePosition = metadata.samplePosition;
        return false;
    }

    const int window = numSamples - maxLag;

    // YIN: difference function + cumulative mean normalisation
    float runningSum = 0.0f;
    cmndf_[0] = 1.0f;
    for (int tau = 1; tau <= maxLag; ++tau)
    {
        float diff = 0.0f;
        for (int i = 0; i < window; ++i)
        {
            const float delta = input[i] - input[i + tau];
            diff += delta * delta;
        }
        runningSum += diff;
        cmndf_[tau] = runningSum > 0.0f ? diff * tau / runningSum : 1.0f;
    }

    // First dip under the threshold, followed down to its minimum
    int bestTau = -1;
    for (int tau = minPeriodSamples_; tau < maxLag; ++tau)
    {
        if (cmndf_[tau] < yinThreshold_)
        {
            while (tau + 1 < maxLag && cmndf_[tau + 1] < cmndf_[tau])
                ++tau;
            bestTau = tau;
            break;
        }
    }

    if (bestTau < 0)
    {
        outFrame.reset();
        outFrame.rms = rms;
        outFrame.timestampSeconds = metadata.timestampSeconds;
        outFrame.samplePosition = metadata.samplePosition;
        return false;
    }

    // Bassy/low-voice sub-octave check: only prefer 2*bestTau if bestTau was a shallow
    // harmonic dip (>0.10) and 2*bestTau is strictly much deeper (< 0.45 * cmndf_[bestTau]).
    const int doubleTau = bestTau * 2;
    if (doubleTau + 1 < maxLag && doubleTau <= maxPeriodSamples_
        && cmndf_[bestTau] > 0.10f
        && cmndf_[doubleTau] < cmndf_[bestTau] * 0.45f)
    {
        int subTau = doubleTau;
        while (subTau + 1 < maxLag && cmndf_[subTau + 1] < cmndf_[subTau])
            ++subTau;
        bestTau = subTau;
    }

    // Parabolic interpolation
    const float a = cmndf_[bestTau - 1], b = cmndf_[bestTau], c = cmndf_[bestTau + 1];
    const float denom = a - 2.0f * b + c;
    const float shift = std::abs(denom) > 1e-9f ? 0.5f * (a - c) / denom : 0.0f;

    const float freqHz = static_cast<float>(sampleRate_) / (bestTau + shift);

    // Confidence: combine CMNDF depth with logarithmic dB signal energy so soft
    // vowels (aa ee ii oo uu at -52..-46 dB) track reliably while noise floor (<-64 dB) stays gated.
    const float yinConfidence = std::clamp(1.0f - b, 0.0f, 1.0f);
    const float db = 20.0f * std::log10(std::max(rms, 1.0e-6f));
    const float energyConfidence = std::clamp((db + 64.0f) / 18.0f, 0.0f, 1.0f);
    const float confidence = std::clamp(yinConfidence * energyConfidence, 0.0f, 1.0f);

    // Fill output frame
    outFrame.frequencyHz = freqHz;
    outFrame.confidence = confidence;
    outFrame.isVoiced = confidence >= confidenceThreshold_;
    outFrame.midiNote = static_cast<int>(std::round(frequencyToMidiNote(freqHz)));
    outFrame.spectralCentroid = calculateSpectralCentroid(input, numSamples);

    // Calculate cents deviation from nearest semitone
    float exactMidi = frequencyToMidiNote(freqHz);
    float nearestMidi = std::round(exactMidi);
    outFrame.centsDeviation = (exactMidi - nearestMidi) * 100.0f;

    outFrame.stability = 1.0f - std::min(1.0f, std::abs(freqHz - lastFrequencyHz_) / 50.0f);
    outFrame.isStable = outFrame.stability > 0.9f && frameCount_ > 5;

    // Velocity estimation from RMS
    outFrame.velocity = std::min(1.0f, rms * 5.0f); // Rough mapping

    lastFrequencyHz_ = freqHz;
    ++frameCount_;

    return outFrame.isVoiced;
}

void YinDetector::reset()
{
    std::fill(cmndf_.begin(), cmndf_.end(), 1.0f);
    lastFrequencyHz_ = 0.0f;
    smoothedFrequencyHz_ = 0.0f;
    frameCount_ = 0;
}

float YinDetector::calculateSpectralCentroid(const float* input, int numSamples)
{
    // Simplified zero-crossing based brightness
    int zeroCrossings = 0;
    for (int i = 1; i < numSamples; ++i)
    {
        if ((input[i] >= 0.0f) != (input[i - 1] >= 0.0f))
            ++zeroCrossings;
    }

    float zcr = static_cast<float>(zeroCrossings) / numSamples;
    return std::min(1.0f, zcr * 10.0f);
}

float YinDetector::calculateRMS(const float* input, int numSamples)
{
    float sumSq = 0.0f;
    for (int i = 0; i < numSamples; ++i)
    {
        sumSq += input[i] * input[i];
    }
    return std::sqrt(sumSq / numSamples);
}

float YinDetector::frequencyToMidiNote(float freqHz) const noexcept
{
    if (freqHz <= 0.0f) return -1.0f;
    return 69.0f + 12.0f * std::log2(freqHz / referenceA4Hz_);
}

float YinDetector::midiNoteToFrequency(int midiNote) const noexcept
{
    return referenceA4Hz_ * std::pow(2.0f, (midiNote - 69) / 12.0f);
}

} // namespace Melodify