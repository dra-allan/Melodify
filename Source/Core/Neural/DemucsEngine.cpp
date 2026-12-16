#include "Neural/DemucsEngine.h"

#include "Neural/BasicPitchEngine.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <string>
#include <vector>

namespace Melodify
{
namespace
{

constexpr double kSepSampleRate = 44100.0;
constexpr int64_t kSegmentSamples = 343980; // 7.8 s at 44.1 kHz — htdemucs' native segment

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

std::string defaultPitchModel()
{
    if (const char* env = std::getenv("MELODIFY_PITCH_MODEL"))
        if (env[0] != '\0')
            return env;
    return "Models/basic_pitch/nmp.onnx";
}

double segmentWeight(int64_t i, int64_t segN, int64_t fade, bool first, bool last)
{
    double w = 1.0;
    if (!first && i < fade)
        w = static_cast<double>(i) / static_cast<double>(fade);
    else if (!last && i >= segN - fade)
        w = static_cast<double>(segN - 1 - i) / static_cast<double>(fade);
    return std::clamp(w, 0.0, 1.0);
}

} // namespace

DemucsEngine::DemucsEngine()
    : env_(std::make_unique<Ort::Env>(ORT_LOGGING_LEVEL_WARNING, "melodify-demucs"))
    , pitch_(std::make_unique<BasicPitchEngine>())
{
}

DemucsEngine::~DemucsEngine() = default;

bool DemucsEngine::load(const std::string& modelPath, std::string& error)
{
    try
    {
        std::string lastErr;
        for (auto level : {GraphOptimizationLevel::ORT_ENABLE_ALL,
                           GraphOptimizationLevel::ORT_ENABLE_BASIC,
                           GraphOptimizationLevel::ORT_DISABLE_ALL})
        {
            try
            {
                Ort::SessionOptions opts;
                opts.SetIntraOpNumThreads(2);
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
            error = "demucs model must expose exactly one 'mix' input";
            return false;
        }
        inputName_ = session_->GetInputNameAllocated(0, alloc).get();
        outputNames_.clear();
        for (size_t i = 0; i < session_->GetOutputCount(); ++i)
            outputNames_.push_back(session_->GetOutputNameAllocated(i, alloc).get());

        if (pitchPath_.empty())
            pitchPath_ = defaultPitchModel();

        pitch_->configure(pitchCfg_);
        std::string perr;
        if (!pitch_->load(pitchPath_, perr))
        {
            error = "failed to load Basic Pitch model '" + pitchPath_ + "': " + perr;
            return false;
        }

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

bool DemucsEngine::isLoaded() const noexcept
{
    return loaded_;
}

void DemucsEngine::configure(const NeuralConfig& cfg)
{
    pitchCfg_ = cfg;
    if (pitch_)
        pitch_->configure(cfg);
}

void DemucsEngine::setAuxModel(const std::string& path)
{
    pitchPath_ = path;
}

std::vector<NeuralNote> DemucsEngine::transcribe(const float* mono,
                                                 size_t numSamples,
                                                 double sampleRate,
                                                 std::string& error)
{
    std::vector<NeuralNote> merged;
    if (!loaded_ || !session_ || !pitch_)
    {
        error = "demucs is not loaded";
        return merged;
    }
    if (numSamples == 0 || mono == nullptr)
        return merged;

    const std::vector<float> audio = resampleLinear(mono, numSamples, sampleRate, kSepSampleRate);
    if (audio.empty())
    {
        error = "empty audio after resampling";
        return merged;
    }

    const int64_t N = static_cast<int64_t>(audio.size());
    const int64_t segN = kSegmentSamples;
    const int64_t fade = segN / 4;
    const int64_t hop = segN - fade;

    std::vector<std::vector<float>> stems; // [s][c*N + i]
    std::vector<float> weight(static_cast<size_t>(N), 0.0f);
    int64_t S = 0;

    std::vector<const char*> outNames;
    outNames.reserve(outputNames_.size());
    for (const auto& s : outputNames_)
        outNames.push_back(s.c_str());
    const char* inNames[] = {inputName_.c_str()};
    Ort::MemoryInfo mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    std::vector<float> stereo(static_cast<size_t>(segN) * 2, 0.0f);
    const std::vector<int64_t> inShape = {1, 2, segN};

    try
    {
        for (int64_t base = 0; base < N; base += hop)
        {
            std::fill(stereo.begin(), stereo.end(), 0.0f);
            const int64_t avail = std::min<int64_t>(segN, N - base);
            for (int64_t i = 0; i < avail; ++i)
                stereo[static_cast<size_t>(i)] = stereo[static_cast<size_t>(segN + i)] = audio[base + i];

            Ort::Value input = Ort::Value::CreateTensor<float>(
                mem, stereo.data(), stereo.size(), inShape.data(), inShape.size());
            std::vector<Ort::Value> outs = session_->Run(
                Ort::RunOptions{nullptr}, inNames, &input, 1, outNames.data(), outNames.size());
            if (outs.empty())
            {
                error = "demucs produced no output";
                return {};
            }

            const auto dims = outs[0].GetTensorTypeAndShapeInfo().GetShape();
            if (dims.size() != 4)
            {
                error = "unexpected demucs output rank (expected [1,S,C,N])";
                return {};
            }
            const int64_t sCount = dims[1];
            const int64_t channels = dims[2];
            const int64_t outN = dims[3];

            if (stems.empty())
            {
                S = sCount;
                stemCount_ = static_cast<int>(sCount);
                stems.assign(static_cast<size_t>(S), std::vector<float>(static_cast<size_t>(2 * N), 0.0f));
            }
            if (static_cast<int64_t>(stems.size()) != sCount)
            {
                error = "demucs stem count changed between segments";
                return {};
            }

            const float* data = outs[0].GetTensorData<float>();
            const bool first = (base == 0);
            const bool last = (base + segN >= N);

            for (int64_t i = 0; i < outN; ++i)
            {
                const int64_t gi = base + i;
                if (gi < 0 || gi >= N)
                    continue;
                const double w = segmentWeight(i, segN, fade, first, last);
                if (w <= 0.0)
                    continue;
                weight[static_cast<size_t>(gi)] += static_cast<float>(w);
                for (int64_t s = 0; s < sCount; ++s)
                {
                    for (int64_t c = 0; c < channels && c < 2; ++c)
                    {
                        const size_t src = static_cast<size_t>((s * channels + c) * outN + i);
                        stems[static_cast<size_t>(s)][static_cast<size_t>(c * N + gi)] +=
                            data[src] * static_cast<float>(w);
                    }
                }
            }
        }
    }
    catch (const Ort::Exception& e)
    {
        error = e.what();
        return {};
    }

    if (S == 0)
    {
        error = "demucs returned no stems";
        return {};
    }

    lastStemAudio_.clear();
    lastStemNames_.clear();

    // Normalise the overlapped stems.
    for (int64_t s = 0; s < S; ++s)
        for (int64_t c = 0; c < 2; ++c)
            for (int64_t i = 0; i < N; ++i)
            {
                const float w = weight[static_cast<size_t>(i)];
                if (w > 1e-6f)
                    stems[static_cast<size_t>(s)][static_cast<size_t>(c * N + i)] /= w;
            }

    // htdemucs canonical stem order is [drums, bass, other, vocals]; skip drums.
    std::vector<int64_t> melodic;
    if (S == 4)
    {
        for (int64_t s = 1; s < S; ++s)
            melodic.push_back(s);
    }
    else
    {
        for (int64_t s = 0; s < S; ++s)
            melodic.push_back(s);
    }

    static const char* canonicalNames[] = { "Drums", "Bass", "Other", "Vocals" };
    lastStemAudio_.reserve(static_cast<size_t>(S));
    for (int64_t s = 0; s < S; ++s)
    {
        std::vector<float> separated(static_cast<size_t>(N), 0.0f);
        for (int64_t i = 0; i < N; ++i)
            separated[static_cast<size_t>(i)] = 0.5f * (stems[static_cast<size_t>(s)][static_cast<size_t>(i)]
                + stems[static_cast<size_t>(s)][static_cast<size_t>(N + i)]);
        lastStemAudio_.push_back(std::move(separated));
        lastStemNames_.emplace_back(S == 4 ? canonicalNames[s] : ("Stem " + std::to_string(s + 1)));
    }

    std::vector<float> stemMono(static_cast<size_t>(N), 0.0f);
    for (int64_t s : melodic)
    {
        stemMono = lastStemAudio_[static_cast<size_t>(s)];

        std::string perr;
        const auto notes = pitch_->transcribe(stemMono.data(), stemMono.size(), kSepSampleRate, perr);
        if (!perr.empty() && merged.empty())
            error = perr;
        merged.insert(merged.end(), notes.begin(), notes.end());
    }

    // Merge duplicate detections across stems (same pitch, near-simultaneous onset).
    std::sort(merged.begin(), merged.end(), [](const NeuralNote& a, const NeuralNote& b)
    {
        if (a.startSample != b.startSample)
            return a.startSample < b.startSample;
        return a.note < b.note;
    });

    const int64_t mergeWindow = static_cast<int64_t>(0.03 * kSepSampleRate);
    std::vector<NeuralNote> out;
    out.reserve(merged.size());
    for (const auto& n : merged)
    {
        if (!out.empty())
        {
            NeuralNote& prev = out.back();
            if (prev.note == n.note && std::llabs(n.startSample - prev.startSample) <= mergeWindow)
            {
                prev.startSample = std::min(prev.startSample, n.startSample);
                prev.endSample = std::max(prev.endSample, n.endSample);
                prev.velocity = std::max(prev.velocity, n.velocity);
                continue;
            }
        }
        out.push_back(n);
    }

    return out;
}

} // namespace Melodify
