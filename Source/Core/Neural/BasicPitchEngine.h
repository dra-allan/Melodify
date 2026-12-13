#pragma once

#include "Neural/NeuralEngine.h"

#include <onnxruntime_cxx_api.h>

#include <memory>
#include <string>
#include <vector>

namespace Melodify
{

class BasicPitchEngine final : public NeuralEngine
{
public:
    BasicPitchEngine();
    ~BasicPitchEngine() override;

    bool load(const std::string& modelPath, std::string& error) override;
    bool isLoaded() const noexcept override;
    const char* getName() const noexcept override { return "basic-pitch"; }

    void configure(const NeuralConfig& cfg) override;

    double recommendedWindowSeconds() const override { return 2.6; }

    std::vector<NeuralNote> transcribe(const float* mono,
                                       size_t numSamples,
                                       double sampleRate,
                                       std::string& error) override;

    void setOnsetThreshold(float t) noexcept { onsetThreshold_ = t; }
    void setFrameThreshold(float t) noexcept { frameThreshold_ = t; }
    void setMinNoteLengthSec(float s) noexcept { minNoteLengthSec_ = s; }
    void setLatencyMs(float ms) noexcept { latencySec_ = ms / 1000.0f; }
    void setMinOnsetStrength(float s) noexcept { minOnsetStrength_ = s; }

private:
    std::unique_ptr<Ort::Env> env_;
    std::unique_ptr<Ort::Session> session_;
    std::string inputName_;
    std::vector<std::string> outputNames_;
    std::vector<int64_t> inputShape_;
    bool loaded_ = false;

    float onsetThreshold_ = 0.5f;
    float frameThreshold_ = 0.3f;
    float minNoteLengthSec_ = 0.10f;
    float latencySec_ = 0.076f;
    float minOnsetStrength_ = 0.4f;
};

} // namespace Melodify
