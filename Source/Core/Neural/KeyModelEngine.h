#pragma once

#include "Neural/NeuralEngine.h"

#include <onnxruntime_cxx_api.h>

#include <memory>
#include <string>
#include <vector>

namespace Melodify
{

// Shared engine for the ByteDance high-resolution piano model and the GAPS guitar
// CRNN. Both expose the same contract: 16 kHz mono [1,160000] (10 s) in, and four
// heads (onset / offset / frame / velocity) of [1,1001,88] at 100 fps out.
class KeyModelEngine final : public NeuralEngine
{
public:
    explicit KeyModelEngine(const char* engineName);
    ~KeyModelEngine() override;

    bool load(const std::string& modelPath, std::string& error) override;
    bool isLoaded() const noexcept override;
    const char* getName() const noexcept override { return name_; }

    void configure(const NeuralConfig& cfg) override;

    double recommendedWindowSeconds() const override
    {
        return static_cast<double>(windowSamples_) / 16000.0 + 0.5;
    }

    std::vector<NeuralNote> transcribe(const float* mono,
                                       size_t numSamples,
                                       double sampleRate,
                                       std::string& error) override;

private:
    const char* name_;
    std::unique_ptr<Ort::Env> env_;
    std::unique_ptr<Ort::Session> session_;
    std::string inputName_;
    std::vector<std::string> outputNames_;
    int64_t windowSamples_ = 160000;
    bool loaded_ = false;

    float onsetThreshold_ = 0.5f;
    float frameThreshold_ = 0.3f;
    float minNoteLengthSec_ = 0.10f;
    float latencySec_ = 0.076f;
    float minOnsetStrength_ = 0.0f;
};

} // namespace Melodify
