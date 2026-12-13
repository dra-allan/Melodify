#include "Neural/KeyModelEngine.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

namespace Melodify
{
namespace
{

constexpr double kKeySampleRate = 16000.0;
constexpr int kPitchBins = 88;
constexpr int kMidiBase = 21;
constexpr double kFps = 100.0;
constexpr int64_t kFramePeriod = 160; // 10 ms at 16 kHz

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

KeyModelEngine::KeyModelEngine(const char* engineName)
    : name_(engineName)
    , env_(std::make_unique<Ort::Env>(ORT_LOGGING_LEVEL_WARNING, "melodify-keymodel"))
{
}

KeyModelEngine::~KeyModelEngine() = default;

bool KeyModelEngine::load(const std::string& modelPath, std::string& error)
{
    try
    {
        // Some exports trip an ORT shape-inference bug in the MatMul/Gemm fusion
        // pass. Fall back to lower optimisation levels until the session loads.
        std::string lastErr;
        for (auto level : {GraphOptimizationLevel::ORT_ENABLE_ALL,
                           GraphOptimizationLevel::ORT_ENABLE_BASIC,
                           GraphOptimizationLevel::ORT_DISABLE_ALL})
        {
            try
            {
                Ort::SessionOptions opts;
                opts.SetIntraOpNumThreads(1);
                opts.SetGraphOptimizationLevel(level);
                session_ = std::make_unique<Ort::Session>(*env_, modelPath.c_str(), opts);
                lastErr.clear();
                break;
            }
            catch (const Ort::Exception& e)
            {
                lastErr = e.what();
                session_.reset();
            }
        }
        if (!session_)
        {
            error = lastErr;
            return false;
        }

        Ort::AllocatorWithDefaultOptions alloc;
        if (session_->GetInputCount() != 1)
        {
            error = "key model must expose exactly one audio input";
            return false;
        }
        inputName_ = session_->GetInputNameAllocated(0, alloc).get();
        const auto shape = session_->GetInputTypeInfo(0).GetTensorTypeAndShapeInfo().GetShape();
        if (shape.size() >= 2 && shape[1] > 0)
            windowSamples_ = shape[1];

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

bool KeyModelEngine::isLoaded() const noexcept
{
    return loaded_;
}

void KeyModelEngine::configure(const NeuralConfig& cfg)
{
    onsetThreshold_ = cfg.onsetThreshold;
    frameThreshold_ = cfg.frameThreshold;
    minNoteLengthSec_ = cfg.minNoteLengthSec;
    latencySec_ = cfg.latencyMs / 1000.0f;
    minOnsetStrength_ = cfg.minOnsetStrength;
}

std::vector<NeuralNote> KeyModelEngine::transcribe(const float* mono,
                                                   size_t numSamples,
                                                   double sampleRate,
                                                   std::string& error)
{
    std::vector<NeuralNote> notes;
    if (!loaded_ || !session_)
    {
        error = "key model is not loaded";
        return notes;
    }
    if (numSamples == 0 || mono == nullptr)
        return notes;

    const std::vector<float> audio = resampleLinear(mono, numSamples, sampleRate, kKeySampleRate);
    if (audio.empty())
    {
        error = "empty audio after resampling";
        return notes;
    }

    const int64_t stride = windowSamples_ > 0 ? windowSamples_ / 2 : 80000; // 50% overlap, 5 s
    const int64_t totalFrames = static_cast<int64_t>(audio.size() / kFramePeriod) + 1200;

    std::vector<float> frameP(static_cast<size_t>(totalFrames) * kPitchBins, 0.0f);
    std::vector<float> onsetP(static_cast<size_t>(totalFrames) * kPitchBins, 0.0f);
    std::vector<float> offsetP(static_cast<size_t>(totalFrames) * kPitchBins, 0.0f);
    std::vector<float> velP(static_cast<size_t>(totalFrames) * kPitchBins, 0.0f);

    std::vector<const char*> outNames;
    outNames.reserve(outputNames_.size());
    for (const auto& s : outputNames_)
        outNames.push_back(s.c_str());
    const char* inNames[] = {inputName_.c_str()};
    Ort::MemoryInfo mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    std::vector<float> chunk(static_cast<size_t>(windowSamples_), 0.0f);
    const std::vector<int64_t> tensorShape = {1, windowSamples_};

    try
    {
        for (int64_t base = 0; base < static_cast<int64_t>(audio.size()); base += stride)
        {
            const int64_t avail = std::min<int64_t>(windowSamples_, static_cast<int64_t>(audio.size()) - base);
            std::fill(chunk.begin(), chunk.end(), 0.0f);
            std::copy(audio.begin() + base, audio.begin() + base + avail, chunk.begin());

            Ort::Value input = Ort::Value::CreateTensor<float>(
                mem, chunk.data(), chunk.size(), tensorShape.data(), tensorShape.size());
            std::vector<Ort::Value> outs = session_->Run(
                Ort::RunOptions{nullptr}, inNames, &input, 1, outNames.data(), outNames.size());

            const Ort::Value* frameV = nullptr;
            const Ort::Value* onsetV = nullptr;
            const Ort::Value* offsetV = nullptr;
            const Ort::Value* velV = nullptr;
            for (size_t i = 0; i < outs.size() && i < outputNames_.size(); ++i)
            {
                const std::string low = lower(outputNames_[i]);
                if (low.find("reg_onset") != std::string::npos) onsetV = &outs[i];
                else if (low.find("reg_offset") != std::string::npos) offsetV = &outs[i];
                else if (low.find("frame") != std::string::npos) frameV = &outs[i];
                else if (low.find("velocity") != std::string::npos) velV = &outs[i];
            }
            if (!frameV || !onsetV || !offsetV || !velV)
            {
                error = "key model outputs missing frame/onset/offset/velocity";
                return {};
            }

            const auto dims = frameV->GetTensorTypeAndShapeInfo().GetShape();
            if (dims.size() != 3)
            {
                error = "unexpected key-model output rank (expected [1,T,88])";
                return {};
            }
            const int64_t T = dims[1];
            const int64_t B = std::min<int64_t>(dims[2], kPitchBins);
            const int64_t g0 = std::llround(static_cast<double>(base) / static_cast<double>(kFramePeriod));

            const float* fr = frameV->GetTensorData<float>();
            const float* on = onsetV->GetTensorData<float>();
            const float* of = offsetV->GetTensorData<float>();
            const float* ve = velV->GetTensorData<float>();

            for (int64_t t = 0; t < T; ++t)
            {
                const int64_t g = g0 + t;
                if (g < 0 || g >= totalFrames)
                    continue;
                for (int64_t b = 0; b < B; ++b)
                {
                    const size_t src = static_cast<size_t>(t * dims[2] + b);
                    const size_t dst = static_cast<size_t>(g * kPitchBins + b);
                    frameP[dst] = std::max(frameP[dst], fr[src]);
                    onsetP[dst] = std::max(onsetP[dst], on[src]);
                    offsetP[dst] = std::max(offsetP[dst], of[src]);
                    velP[dst] = std::max(velP[dst], ve[src]);
                }
            }
        }
    }
    catch (const Ort::Exception& e)
    {
        error = e.what();
        return {};
    }

    std::vector<int64_t> noteStart(static_cast<size_t>(kPitchBins), -1);
    std::vector<float> noteVel(static_cast<size_t>(kPitchBins), 0.0f);
    std::vector<float> noteOn(static_cast<size_t>(kPitchBins), 0.0f);

    auto emit = [&](int64_t bin, int64_t s, int64_t e, float vel, float on)
    {
        if (s < 0 || e <= s)
            return;
        if (minOnsetStrength_ > 0.0f && on < minOnsetStrength_)
            return;
        if (static_cast<double>(e - s) / kFps < minNoteLengthSec_)
            return;
        const double startSec = std::max(0.0, static_cast<double>(s) / kFps - latencySec_);
        const double endSec = std::max(0.0, static_cast<double>(e) / kFps - latencySec_);
        if (endSec <= startSec)
            return;
        NeuralNote nn;
        nn.startSample = static_cast<int64_t>(std::llround(startSec * sampleRate));
        nn.endSample = static_cast<int64_t>(std::llround(endSec * sampleRate));
        nn.note = kMidiBase + static_cast<int>(bin);
        nn.velocity = std::clamp(static_cast<int>(std::lround(vel * 127.0f)), 1, 127);
        notes.push_back(nn);
    };

    for (int64_t g = 0; g < totalFrames; ++g)
    {
        for (int64_t b = 0; b < kPitchBins; ++b)
        {
            const size_t idx = static_cast<size_t>(g * kPitchBins + b);
            const size_t bi = static_cast<size_t>(b);
            const float f = frameP[idx];
            const float o = onsetP[idx];
            const float off = offsetP[idx];
            const float v = velP[idx];

            if (noteStart[bi] >= 0)
            {
                noteVel[bi] = std::max(noteVel[bi], v);
                if (g - noteStart[bi] <= 1)
                    noteOn[bi] = std::max(noteOn[bi], o);

                if (off > onsetThreshold_ || f < frameThreshold_)
                {
                    emit(b, noteStart[bi], g, noteVel[bi], noteOn[bi]);
                    noteStart[bi] = -1;
                }
                else if (o > onsetThreshold_ && g > noteStart[bi])
                {
                    emit(b, noteStart[bi], g, noteVel[bi], noteOn[bi]);
                    noteStart[bi] = -1;
                }
            }

            if (noteStart[bi] < 0 && f > frameThreshold_)
            {
                noteStart[bi] = g;
                noteVel[bi] = v;
                noteOn[bi] = o;
            }
        }
    }

    for (int64_t b = 0; b < kPitchBins; ++b)
    {
        const size_t bi = static_cast<size_t>(b);
        if (noteStart[bi] >= 0)
            emit(b, noteStart[bi], totalFrames, noteVel[bi], noteOn[bi]);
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
