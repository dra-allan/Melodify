#pragma once

#include "Neural/NeuralEngine.h"

#include <onnxruntime_cxx_api.h>

#include <memory>
#include <string>
#include <vector>

namespace Melodify
{

class BasicPitchEngine;

// Separates a mix into stems with htdemucs, then runs Basic Pitch on the melodic
// stems (everything except drums) and merges the notes. This is the precision
// path: drum transients no longer leak into the pitched-note decoder.
class DemucsEngine final : public NeuralEngine
{
public:
    DemucsEngine();
    ~DemucsEngine() override;

    bool load(const std::string& modelPath, std::string& error) override;
    bool isLoaded() const noexcept override;
    const char* getName() const noexcept override { return "demucs"; }

    void configure(const NeuralConfig& cfg) override;
    void setAuxModel(const std::string& path) override;

    double recommendedWindowSeconds() const override { return 9.0; }

    std::vector<NeuralNote> transcribe(const float* mono,
                                       size_t numSamples,
                                       double sampleRate,
                                       std::string& error) override;

    int detectedStemCount() const noexcept { return stemCount_; }
    const std::vector<std::vector<float>>& getLastStemAudio() const noexcept { return lastStemAudio_; }
    const std::vector<std::string>& getLastStemNames() const noexcept { return lastStemNames_; }

private:
    std::unique_ptr<Ort::Env> env_;
    std::unique_ptr<Ort::Session> session_;
    std::string inputName_;
    std::vector<std::string> outputNames_;

    std::unique_ptr<BasicPitchEngine> pitch_;
    std::string pitchPath_;
    NeuralConfig pitchCfg_;

    bool loaded_ = false;
    int stemCount_ = 0;
    std::vector<std::vector<float>> lastStemAudio_;
    std::vector<std::string> lastStemNames_;
};

} // namespace Melodify
