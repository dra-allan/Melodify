#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Melodify
{

struct NeuralNote
{
    int64_t startSample = 0;
    int64_t endSample = 0;
    int note = -1;
    int velocity = 96;
};

struct NeuralConfig
{
    float onsetThreshold = 0.5f;
    float frameThreshold = 0.3f;
    float minNoteLengthSec = 0.10f;
    float latencyMs = 76.0f;
    float minOnsetStrength = 0.4f;
};

class NeuralEngine
{
public:
    virtual ~NeuralEngine() = default;

    virtual bool load(const std::string& modelPath, std::string& error) = 0;
    virtual bool isLoaded() const noexcept = 0;
    virtual const char* getName() const noexcept = 0;

    virtual void configure(const NeuralConfig&) {}

    /// Audio history (seconds) the model expects for a stable result. Used by
    /// the live streamer to size its look-back window.
    virtual double recommendedWindowSeconds() const { return 3.0; }

    // Some engines compose others (e.g. separator + pitch model). Non-composing
    // engines ignore this.
    virtual void setAuxModel(const std::string&) {}

    virtual std::vector<NeuralNote> transcribe(const float* mono,
                                               size_t numSamples,
                                               double sampleRate,
                                               std::string& error) = 0;
};

std::unique_ptr<NeuralEngine> createNeuralEngine(const std::string& name);

bool neuralEngineAvailable();

} // namespace Melodify
