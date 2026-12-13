#include "Neural/BasicPitchEngine.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>

#ifdef MELODIFY_COREML
#include <coreml_provider_factory.h>
#endif

namespace Melodify
{
namespace
{

constexpr double kModelSampleRate = 22050.0;
constexpr int kHopSize = 256;
constexpr int kWindowSamples = 43844;
constexpr int kOverlapSamples = 7680;
constexpr int kHopSamples = kWindowSamples - kOverlapSamples;
constexpr int kPrependSamples = 3840;
constexpr int kMidiBase = 21;
constexpr int kPitchBins = 88;

std::vector<float> resampleLinear(const float* in, size_t n, double inRate, double outRate)
{
    if (n == 0 || inRate <= 0.0 || outRate <= 0.0)
        return {};

    if (std::abs(inRate - outRate) < 1e-6)
        return std::vector<float>(in, in + n);

    const double ratio = inRate / outRate;
    const size_t outN = static_cast<size_t>(std::llround(static_cast<double>(n) / ratio));
    std::vector<float> out(outN);

    for (size_t i = 0; i < outN; ++i)
    {
        const double src = static_cast<double>(i) * ratio;
        const size_t i0 = static_cast<size_t>(src);
        const size_t i1 = std::min(i0 + 1, n - 1);
        const float t = static_cast<float>(src - static_cast<double>(i0));
        out[i] = in[i0] * (1.0f - t) + in[i1] * t;
    }

    return out;
}

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

} // namespace

BasicPitchEngine::BasicPitchEngine()
    : env_(std::make_unique<Ort::Env>(ORT_LOGGING_LEVEL_WARNING, "melodify-basicpitch"))
{
}

BasicPitchEngine::~BasicPitchEngine() = default;

bool BasicPitchEngine::load(const std::string& modelPath, std::string& error)
{
    try
    {
        Ort::SessionOptions opts;
        opts.SetIntraOpNumThreads(1);
        opts.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);

#ifdef MELODIFY_COREML
        OrtSessionOptionsAppendExecutionProvider_CoreML(
            opts, COREML_FLAG_USE_CPU_AND_GPU | COREML_FLAG_ONLY_ENABLE_DEVICE_WITH_ANE);
#endif

        session_ = std::make_unique<Ort::Session>(*env_, modelPath.c_str(), opts);

        Ort::AllocatorWithDefaultOptions alloc;

        if (session_->GetInputCount() != 1)
        {
            error = "basic-pitch model must expose exactly one audio input";
            return false;
        }

        inputName_ = session_->GetInputNameAllocated(0, alloc).get();
        inputShape_ = session_->GetInputTypeInfo(0).GetTensorTypeAndShapeInfo().GetShape();

        outputNames_.clear();
        for (size_t i = 0; i < session_->GetOutputCount(); ++i)
            outputNames_.push_back(session_->GetOutputNameAllocated(i, alloc).get());

        loaded_ = true;
        return true;
    }
    catch (const Ort::Exception& e)
    {
        error = e.what();
        return false;
    }
    catch (const std::exception& e)
    {
        error = e.what();
        return false;
    }
}

bool BasicPitchEngine::isLoaded() const noexcept
{
    return loaded_;
}

void BasicPitchEngine::configure(const NeuralConfig& cfg)
{
    onsetThreshold_ = cfg.onsetThreshold;
    frameThreshold_ = cfg.frameThreshold;
    minNoteLengthSec_ = cfg.minNoteLengthSec;
    latencySec_ = cfg.latencyMs / 1000.0f;
    minOnsetStrength_ = cfg.minOnsetStrength;
}

std::vector<NeuralNote> BasicPitchEngine::transcribe(const float* mono,
                                                     size_t numSamples,
                                                     double sampleRate,
                                                     std::string& error)
{
    std::vector<NeuralNote> notes;
    if (!loaded_ || !session_)
    {
        error = "basic-pitch model is not loaded";
        return notes;
    }
    if (numSamples == 0 || mono == nullptr)
        return notes;

    const std::vector<float> audio = resampleLinear(mono, numSamples, sampleRate, kModelSampleRate);
    if (audio.empty())
    {
        error = "empty audio after resampling";
        return notes;
    }

    std::vector<float> x;
    x.reserve(audio.size() + static_cast<size_t>(kPrependSamples));
    x.insert(x.end(), static_cast<size_t>(kPrependSamples), 0.0f);
    x.insert(x.end(), audio.begin(), audio.end());

    const int rank = static_cast<int>(inputShape_.size());
    const int64_t modelLen = (rank >= 2 && inputShape_[1] > 0) ? inputShape_[1]
                                                               : static_cast<int64_t>(kWindowSamples);
    const int64_t windowLen = modelLen;
    const int64_t hop = (windowLen == kWindowSamples) ? static_cast<int64_t>(kHopSamples) : windowLen;
    const int64_t prepend = (windowLen == kWindowSamples) ? static_cast<int64_t>(kPrependSamples) : 0;

    const int64_t totalFrames = static_cast<int64_t>(x.size() / kHopSize)
                                + static_cast<int64_t>(kWindowSamples / kHopSize) + 4;
    std::vector<float> noteProb(static_cast<size_t>(totalFrames) * kPitchBins, 0.0f);
    std::vector<float> onsetProb(static_cast<size_t>(totalFrames) * kPitchBins, 0.0f);

    std::vector<int64_t> tensorShape;
    if (rank == 3)
        tensorShape = {1, windowLen, 1};
    else
        tensorShape = {1, windowLen};

    std::vector<const char*> outNames;
    outNames.reserve(outputNames_.size());
    for (const auto& s : outputNames_)
        outNames.push_back(s.c_str());
    const char* inNames[] = {inputName_.c_str()};

    Ort::MemoryInfo mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    std::vector<float> chunk(static_cast<size_t>(windowLen), 0.0f);

    int64_t B = kPitchBins;

    try
    {
        for (int64_t w = 0; w * hop < static_cast<int64_t>(x.size()); ++w)
        {
            const int64_t base = w * hop;
            const int64_t avail = std::min<int64_t>(windowLen, static_cast<int64_t>(x.size()) - base);
            std::fill(chunk.begin(), chunk.end(), 0.0f);
            std::copy(x.begin() + base, x.begin() + base + avail, chunk.begin());

            Ort::Value input = Ort::Value::CreateTensor<float>(
                mem, chunk.data(), chunk.size(), tensorShape.data(), tensorShape.size());

            std::vector<Ort::Value> outputs = session_->Run(
                Ort::RunOptions{nullptr}, inNames, &input, 1, outNames.data(), outNames.size());

            const Ort::Value* frameVal = nullptr;
            const Ort::Value* onsetVal = nullptr;
            for (size_t i = 0; i < outputs.size() && i < outputNames_.size(); ++i)
            {
                const std::string& nm = outputNames_[i];
                const std::string low = lower(nm);
                const bool suffixNote = nm.size() >= 2 && nm.compare(nm.size() - 2, 2, ":1") == 0;
                const bool suffixOnset = nm.size() >= 2 && nm.compare(nm.size() - 2, 2, ":2") == 0;
                if (suffixOnset || low.find("onset") != std::string::npos)
                    onsetVal = &outputs[i];
                else if (suffixNote || low.find("note") != std::string::npos)
                    frameVal = &outputs[i];
            }

            if (!frameVal || !onsetVal)
            {
                error = "model outputs missing 'note'/'onset' tensors";
                return {};
            }

            const auto dims = frameVal->GetTensorTypeAndShapeInfo().GetShape();
            if (dims.size() != 3)
            {
                error = "unexpected output rank (expected [1,T,88])";
                return {};
            }

            const int64_t T = dims[1];
            B = std::min<int64_t>(dims[2], kPitchBins);
            const float* frame = frameVal->GetTensorData<float>();
            const float* onset = onsetVal->GetTensorData<float>();

            for (int64_t t = 0; t < T; ++t)
            {
                const int64_t g = std::llround(static_cast<double>(base + t * kHopSize - prepend)
                                               / static_cast<double>(kHopSize));
                if (g < 0 || g >= totalFrames)
                    continue;
                for (int64_t b = 0; b < B; ++b)
                {
                    const size_t src = static_cast<size_t>(t * dims[2] + b);
                    const size_t dst = static_cast<size_t>(g * kPitchBins + b);
                    noteProb[dst] = std::max(noteProb[dst], frame[src]);
                    onsetProb[dst] = std::max(onsetProb[dst], onset[src]);
                }
            }
        }
    }
    catch (const Ort::Exception& e)
    {
        error = e.what();
        return {};
    }

    const double fps = kModelSampleRate / static_cast<double>(kHopSize);
    std::vector<int64_t> noteStart(static_cast<size_t>(B), -1);
    std::vector<float> notePeak(static_cast<size_t>(B), 0.0f);
    std::vector<float> onsetPeak(static_cast<size_t>(B), 0.0f);

    auto emit = [&](int64_t bin, int64_t s, int64_t e, float peak, float on)
    {
        if (s < 0 || e <= s)
            return;
        if (minOnsetStrength_ > 0.0f && on < minOnsetStrength_)
            return;
        if (static_cast<double>(e - s) / fps < minNoteLengthSec_)
            return;
        const double startSec = std::max(0.0, static_cast<double>(s) / fps - latencySec_);
        const double endSec = std::max(0.0, static_cast<double>(e) / fps - latencySec_);
        if (endSec <= startSec)
            return;
        NeuralNote nn;
        nn.startSample = static_cast<int64_t>(std::llround(startSec * sampleRate));
        nn.endSample = static_cast<int64_t>(std::llround(endSec * sampleRate));
        nn.note = kMidiBase + static_cast<int>(bin);
        nn.velocity = std::clamp(static_cast<int>(std::lround(peak * 127.0f)), 1, 127);
        notes.push_back(nn);
    };

    for (int64_t g = 0; g < totalFrames; ++g)
    {
        for (int64_t b = 0; b < B; ++b)
        {
            const size_t idx = static_cast<size_t>(g * kPitchBins + b);
            const float p = noteProb[idx];
            const float o = onsetProb[idx];
            const size_t bi = static_cast<size_t>(b);

            if (o > onsetThreshold_ && noteStart[bi] >= 0 && g > noteStart[bi])
            {
                emit(b, noteStart[bi], g, notePeak[bi], onsetPeak[bi]);
                noteStart[bi] = -1;
                notePeak[bi] = 0.0f;
                onsetPeak[bi] = 0.0f;
            }

            if (p > frameThreshold_)
            {
                if (noteStart[bi] < 0)
                {
                    noteStart[bi] = g;
                    notePeak[bi] = p;
                    onsetPeak[bi] = o;
                }
                else
                {
                    notePeak[bi] = std::max(notePeak[bi], p);
                    if (g - noteStart[bi] <= 1)
                        onsetPeak[bi] = std::max(onsetPeak[bi], o);
                }
            }
            else if (noteStart[bi] >= 0)
            {
                emit(b, noteStart[bi], g, notePeak[bi], onsetPeak[bi]);
                noteStart[bi] = -1;
                notePeak[bi] = 0.0f;
                onsetPeak[bi] = 0.0f;
            }
        }
    }

    for (int64_t b = 0; b < B; ++b)
    {
        const size_t bi = static_cast<size_t>(b);
        if (noteStart[bi] >= 0)
            emit(b, noteStart[bi], totalFrames, notePeak[bi], onsetPeak[bi]);
    }

    std::sort(notes.begin(), notes.end(), [](const NeuralNote& a, const NeuralNote& b)
    {
        if (a.startSample != b.startSample)
            return a.startSample < b.startSample;
        return a.note < b.note;
    });

    return notes;
}

} // namespace Melodify
