#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace Melodify
{

struct DrumHit
{
    double onsetSec = 0.0;
    int note = 36;       // GM drum note (36=kick, 38=snare, 42=hat, 49=crash)
    int velocity = 100;  // 1..127
};

struct DrumFrame
{
    double timeSec = 0.0;
    float flux = 0.0f;           // total spectral flux
    float low = 0.0f;            // kick band (43-150 Hz)
    float mid = 0.0f;            // snare body (150-1700 Hz)
    float high = 0.0f;           // hat band (4300-12000 Hz)
    float snareCrack = 0.0f;     // snare crack (860-3445 Hz)
    bool isOnset = false;
};

struct DrumOptions
{
    float sensitivity = 0.6f;        // 0..1, controls threshold ratio
    float kickShare = 0.35f;         // low/total for kick
    float snareShare = 0.35f;        // mid/total for snare
    float hatShare = 0.30f;          // high/total for hat
    int fftSize = 2048;              // power of two
    int hopSize = 256;               // frames
    int medianFrames = 15;           // adaptive threshold window (odd preferred)
    float minFluxFloorMult = 0.15f;  // floor = peakFlux * this * sensitivity
    float minIoIMs = 30.0f;          // minimum inter-onset interval
    float kickRefractoryMs = 60.0f;
    float snareRefractoryMs = 60.0f;
    float hatRefractoryMs = 40.0f;
    bool debug = false;              // print per-frame features at onsets
};

class DrumTranscriber
{
public:
    // Analyze full audio buffer, return per-frame features (for --drum-features dump)
    static std::vector<DrumFrame> analyze(const float* audio, int numSamples, double sampleRate,
                                          const DrumOptions& opts = DrumOptions{});

    // Classify from pre-computed frames (allows tuning without re-analyzing)
    static std::vector<DrumHit> classify(const std::vector<DrumFrame>& frames,
                                         const DrumOptions& opts = DrumOptions{});

    // Convenience: analyze + classify in one call
    static std::vector<DrumHit> transcribe(const float* audio, int numSamples, double sampleRate,
                                           const DrumOptions& opts = DrumOptions{});
};

} // namespace Melodify