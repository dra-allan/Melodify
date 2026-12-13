#include "Pitch/PolyphonicDetector.h"

#include <algorithm>
#include <cmath>

namespace Melodify
{

namespace
{
constexpr float kTwoPi = 6.28318530717958647692f;
}

void PolyphonicDetector::prepare(double sampleRate) noexcept
{
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    window_.resize(kFftSize);
    for (int i = 0; i < kFftSize; ++i)
    {
        window_[static_cast<size_t>(i)] =
            0.5f * (1.0f - std::cos(kTwoPi * static_cast<float>(i) / static_cast<float>(kFftSize - 1)));
    }
    fftBuf_.assign(kFftSize, std::complex<float>(0.0f, 0.0f));
    magnitudes_.assign(kFftSize / 2 + 1, 0.0f);
    salience_.fill(0.0f);
    smoothedSalience_.fill(0.0f);
    noteOnFrames_.fill(0);
    noteOffFrames_.fill(0);
    activeNotes_.fill(false);
    prepared_ = true;
}

void PolyphonicDetector::reset() noexcept
{
    std::fill(fftBuf_.begin(), fftBuf_.end(), std::complex<float>(0.0f, 0.0f));
    std::fill(magnitudes_.begin(), magnitudes_.end(), 0.0f);
    salience_.fill(0.0f);
    smoothedSalience_.fill(0.0f);
    noteOnFrames_.fill(0);
    noteOffFrames_.fill(0);
    activeNotes_.fill(false);
}

void PolyphonicDetector::fft(std::vector<std::complex<float>>& buf) noexcept
{
    const int n = static_cast<int>(buf.size());
    for (int i = 1, j = 0; i < n; ++i)
    {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(buf[static_cast<size_t>(i)], buf[static_cast<size_t>(j)]);
    }

    for (int len = 2; len <= n; len <<= 1)
    {
        const float ang = -kTwoPi / static_cast<float>(len);
        const std::complex<float> wlen(std::cos(ang), std::sin(ang));
        for (int i = 0; i < n; i += len)
        {
            std::complex<float> w(1.0f, 0.0f);
            const int half = len >> 1;
            for (int j = 0; j < half; ++j)
            {
                const auto u = buf[static_cast<size_t>(i + j)];
                const auto v = buf[static_cast<size_t>(i + j + half)] * w;
                buf[static_cast<size_t>(i + j)] = u + v;
                buf[static_cast<size_t>(i + j + half)] = u - v;
                w *= wlen;
            }
        }
    }
}

void PolyphonicDetector::process(const float* samples,
                                 int numSamples,
                                 float rmsThreshold,
                                 std::array<int, 4>& outNotes,
                                 int& outCount,
                                 std::array<float, 12>& outChroma) noexcept
{
    int dummyVel = 96;
    process(samples, numSamples, rmsThreshold, 50.0f, outNotes, outCount, outChroma, dummyVel);
}

void PolyphonicDetector::process(const float* samples,
                                 int numSamples,
                                 float rmsThreshold,
                                 float ghostCleanupPercent,
                                 std::array<int, 4>& outNotes,
                                 int& outCount,
                                 std::array<float, 12>& outChroma,
                                 int& outVelocity) noexcept
{
    std::fill(outNotes.begin(), outNotes.end(), -1);
    processImpl(samples, numSamples, rmsThreshold, ghostCleanupPercent,
                outNotes.data(), std::min(voiceCount_, 4), outCount, outChroma, outVelocity);
}

void PolyphonicDetector::process(const float* samples,
                                 int numSamples,
                                 float rmsThreshold,
                                 float ghostCleanupPercent,
                                 std::array<int, kMaxVoices>& outNotes,
                                 int& outCount,
                                 std::array<float, 12>& outChroma,
                                 int& outVelocity) noexcept
{
    std::fill(outNotes.begin(), outNotes.end(), -1);
    processImpl(samples, numSamples, rmsThreshold, ghostCleanupPercent,
                outNotes.data(), std::min(voiceCount_, kMaxVoices), outCount, outChroma, outVelocity);
}

void PolyphonicDetector::processImpl(const float* samples,
                                     int numSamples,
                                     float rmsThreshold,
                                     float ghostCleanupPercent,
                                     int* outNotes,
                                     int maxVoices,
                                     int& outCount,
                                     std::array<float, 12>& outChroma,
                                     int& outVelocity) noexcept
{
    outCount = 0;
    outChroma.fill(0.0f);
    outVelocity = 0;

    if (!prepared_ || samples == nullptr || numSamples <= 0)
        return;

    const float cleanupNorm = std::clamp(ghostCleanupPercent / 100.0f, 0.0f, 1.0f);
    const int confirmFrames = cleanupNorm < 0.25f ? 1 : (cleanupNorm > 0.75f ? 3 : 2);
    const int releaseHoldFrames = releaseHoldFrames_;

    const int copyLen = std::min(numSamples, kFftSize);
    const int offset = numSamples - copyLen;
    double sumSq = 0.0;
    for (int i = 0; i < copyLen; ++i)
    {
        const float s = samples[offset + i];
        sumSq += static_cast<double>(s) * static_cast<double>(s);
    }
    const float rms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(copyLen)));

    // Logarithmic dB-to-velocity mapping (-48 dB -> 45, -6 dB -> 127)
    const float db = 20.0f * std::log10(std::max(rms, 1.0e-6f));
    const float velNorm = std::clamp((db + 50.0f) / 44.0f, 0.0f, 1.0f);
    outVelocity = std::clamp(static_cast<int>(std::round(42.0f + velNorm * 85.0f)), 1, 127);

    if (rms < rmsThreshold)
    {
        for (int note = minNote_; note <= maxNote_; ++note)
        {
            const size_t idx = static_cast<size_t>(note);
            smoothedSalience_[idx] *= 0.65f;
            noteOnFrames_[idx] = 0;
            if (activeNotes_[idx])
            {
                if (++noteOffFrames_[idx] >= releaseHoldFrames)
                    activeNotes_[idx] = false;
                else if (outCount < maxVoices)
                    outNotes[static_cast<size_t>(outCount++)] = note;
            }
        }
        return;
    }

    std::fill(fftBuf_.begin(), fftBuf_.end(), std::complex<float>(0.0f, 0.0f));
    for (int i = 0; i < copyLen; ++i)
    {
        const float s = samples[offset + i];
        fftBuf_[static_cast<size_t>(i)] = std::complex<float>(s * window_[static_cast<size_t>(i)], 0.0f);
    }

    fft(fftBuf_);

    const int halfBins = kFftSize / 2;
    const float binHz = static_cast<float>(sampleRate_) / static_cast<float>(kFftSize);
    const float minNoteHz = 440.0f * std::pow(2.0f, static_cast<float>(minNote_ - 69) / 12.0f);
    const int maxStartBin = std::max(4, static_cast<int>(minNoteHz * 0.8f / binHz));
    float maxBinMag = 0.0f;
    for (int b = 0; b <= halfBins; ++b)
    {
        const float m = std::abs(fftBuf_[static_cast<size_t>(b)]);
        magnitudes_[static_cast<size_t>(b)] = m;
        if (b >= maxStartBin)
            maxBinMag = std::max(maxBinMag, m);
    }

    auto binMagAtHz = [&](float hz) -> float
    {
        const float exactBin = hz / binHz;
        const int b0 = static_cast<int>(std::floor(exactBin));
        if (b0 < 1 || b0 + 1 >= halfBins)
            return 0.0f;
        const float frac = exactBin - static_cast<float>(b0);
        return magnitudes_[static_cast<size_t>(b0)] * (1.0f - frac)
             + magnitudes_[static_cast<size_t>(b0 + 1)] * frac;
    };

    salience_.fill(0.0f);
    float maxSmoothedSal = 0.0f;

    // Evaluate MIDI notes kMinNote..kMaxNote with gentle high-frequency tilt compensation
    // so upper chord voices and counter-melodies aren't masked by bass notes.
    for (int note = minNote_; note <= maxNote_; ++note)
    {
        const float f0 = 440.0f * std::pow(2.0f, static_cast<float>(note - 69) / 12.0f);
        const float h1 = binMagAtHz(f0);
        const float h2 = binMagAtHz(f0 * 2.0f);
        const float h3 = binMagAtHz(f0 * 3.0f);

        const float tilt = 1.0f + 0.018f * static_cast<float>(std::max(0, note - 48));
        const float rawSal = (maxBinMag > 0.0f && h1 >= maxBinMag * fundamentalGate_)
            ? ((0.62f * h1 + 0.24f * h2 + 0.14f * h3) * tilt)
            : 0.0f;

        const size_t idx = static_cast<size_t>(note);
        salience_[idx] = rawSal;
        const float alpha = rawSal > smoothedSalience_[idx] ? 0.58f : 0.30f;
        smoothedSalience_[idx] = alpha * rawSal + (1.0f - alpha) * smoothedSalience_[idx];
        maxSmoothedSal = std::max(maxSmoothedSal, smoothedSalience_[idx]);

        outChroma[static_cast<size_t>(note % 12)] += rawSal;
    }

    if (maxSmoothedSal < 0.8f)
    {
        for (int note = minNote_; note <= maxNote_; ++note)
        {
            const size_t idx = static_cast<size_t>(note);
            if (activeNotes_[idx])
            {
                if (++noteOffFrames_[idx] >= releaseHoldFrames)
                    activeNotes_[idx] = false;
                else if (outCount < maxVoices)
                    outNotes[static_cast<size_t>(outCount++)] = note;
            }
        }
        return;
    }

    const float peakRatio = 0.26f + cleanupNorm * 0.22f; // 0.26 (0%) .. 0.37 (50%) .. 0.48 (100%)

    struct Peak { int note; float sal; };
    std::array<Peak, 48> peaks {};
    int peakCount = 0;

    const int firstPeakNote = std::max(1, minNote_);
    const int lastPeakNote = std::min(126, maxNote_);
    for (int note = firstPeakNote; note <= lastPeakNote; ++note)
    {
        const size_t idx = static_cast<size_t>(note);
        const float s = smoothedSalience_[idx];
        const bool isPeak = s >= maxSmoothedSal * peakRatio
                         && s >= smoothedSalience_[idx - 1]
                         && s >= smoothedSalience_[idx + 1];

        if (isPeak)
        {
            noteOffFrames_[idx] = 0;
            const bool strongOnset = (s >= maxSmoothedSal * (peakRatio * 1.12f)) && (cleanupNorm <= 0.70f);
            if (++noteOnFrames_[idx] >= confirmFrames || strongOnset)
                activeNotes_[idx] = true;
        }
        else
        {
            noteOnFrames_[idx] = 0;
            if (activeNotes_[idx])
            {
                if (s < maxSmoothedSal * (peakRatio * 0.45f))
                {
                    if (++noteOffFrames_[idx] >= releaseHoldFrames)
                        activeNotes_[idx] = false;
                }
                else
                {
                    noteOffFrames_[idx] = 0;
                }
            }
        }

        if (activeNotes_[idx])
            peaks[static_cast<size_t>(peakCount++)] = { note, s };
    }

    std::sort(peaks.begin(), peaks.begin() + peakCount,
              [](const Peak& a, const Peak& b) { return a.sal > b.sal; });

    const float topSalience = peakCount > 0 ? peaks[0].sal : 0.0f;
    for (int i = 0; i < peakCount && outCount < maxVoices; ++i)
    {
        if (peaks[static_cast<size_t>(i)].sal < topSalience * minRelativeSalience_)
            break;

        const int cand = peaks[static_cast<size_t>(i)].note;
        bool skip = false;
        for (int j = 0; j < outCount; ++j)
        {
            const int existing = outNotes[static_cast<size_t>(j)];
            const int interval = cand - existing;
            if (std::abs(interval) <= 1)
            {
                skip = true;
                break;
            }

            if (interval <= 0)
                continue;
        }
        if (!skip)
            outNotes[static_cast<size_t>(outCount++)] = cand;
    }

    std::sort(outNotes, outNotes + outCount);
}

} // namespace Melodify
