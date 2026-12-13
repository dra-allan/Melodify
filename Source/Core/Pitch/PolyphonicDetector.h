#pragma once

#include <array>
#include <complex>
#include <vector>

namespace Melodify
{

/**
 * @brief Allocation-free spectral multi-pitch & chroma detector for polyphonic
 *        instruments (piano, guitar chords, audio loops).
 */
class PolyphonicDetector
{
public:
    static constexpr int kFftSize = 4096;
    static constexpr int kMaxVoices = 8;
    static constexpr int kMinNote = 36; // C2
    static constexpr int kMaxNote = 84; // C6

    PolyphonicDetector() = default;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    /// Voice cap for process(...) overloads (1..kMaxVoices). Default 4.
    void setVoiceCount(int count) noexcept
    {
        voiceCount_ = count < 1 ? 1 : (count > kMaxVoices ? kMaxVoices : count);
    }
    void setReleaseHoldFrames(int frames) noexcept
    {
        releaseHoldFrames_ = frames < 1 ? 1 : (frames > 30 ? 30 : frames);
    }

    void setFundamentalGate(float gate) noexcept
    {
        fundamentalGate_ = gate < 0.0f ? 0.0f : (gate > 1.0f ? 1.0f : gate);
    }

    void setNoteRange(int minNote, int maxNote) noexcept
    {
        minNote_ = minNote < 0 ? 0 : (minNote > 127 ? 127 : minNote);
        maxNote_ = maxNote < minNote_ ? minNote_ : (maxNote > 127 ? 127 : maxNote);
    }

    /// Drop candidates weaker than this fraction of the strongest peak (0..1).
    void setMinRelativeSalience(float value) noexcept
    {
        minRelativeSalience_ = value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
    }

    /// Analyze @p numSamples (uses up to kFftSize most recent samples).
    /// Outputs up to 4 simultaneous MIDI notes and a 12-bin chroma vector.
    void process(const float* samples,
                 int numSamples,
                 float rmsThreshold,
                 std::array<int, 4>& outNotes,
                 int& outCount,
                 std::array<float, 12>& outChroma) noexcept;

    /// Extended process with ghost-note cleanup (0..100%) and dB-mapped MIDI velocity (1..127).
    void process(const float* samples,
                 int numSamples,
                 float rmsThreshold,
                 float ghostCleanupPercent,
                 std::array<int, 4>& outNotes,
                 int& outCount,
                 std::array<float, 12>& outChroma,
                 int& outVelocity) noexcept;

    /// Wide-output variant, up to kMaxVoices simultaneous notes.
    void process(const float* samples,
                 int numSamples,
                 float rmsThreshold,
                 float ghostCleanupPercent,
                 std::array<int, kMaxVoices>& outNotes,
                 int& outCount,
                 std::array<float, 12>& outChroma,
                 int& outVelocity) noexcept;

private:
    void processImpl(const float* samples,
                     int numSamples,
                     float rmsThreshold,
                     float ghostCleanupPercent,
                     int* outNotes,
                     int maxVoices,
                     int& outCount,
                     std::array<float, 12>& outChroma,
                     int& outVelocity) noexcept;

    void fft(std::vector<std::complex<float>>& buf) noexcept;

    double sampleRate_ = 44100.0;
    std::vector<float> window_;
    std::vector<std::complex<float>> fftBuf_;
    std::vector<float> magnitudes_;
    std::array<float, 128> salience_ {};
    std::array<float, 128> smoothedSalience_ {};
    std::array<int, 128> noteOnFrames_ {};
    std::array<int, 128> noteOffFrames_ {};
    std::array<bool, 128> activeNotes_ {};
    bool prepared_ = false;
    int voiceCount_ = 4;
    int minNote_ = kMinNote;
    int maxNote_ = kMaxNote;
    float fundamentalGate_ = 0.16f;
    int releaseHoldFrames_ = 5;
    float minRelativeSalience_ = 0.4f;
};

} // namespace Melodify
