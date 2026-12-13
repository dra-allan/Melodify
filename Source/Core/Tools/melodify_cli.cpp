// Usage: melodify_cli file.wav  -> prints the notes Melodify hears
#include "Notes/NoteStateMachine.h"
#include "Percussion/TransientDetector.h"
#include "Pitch/PolyphonicDetector.h"
#include "Pitch/YinDetector.h"
#include "Neural/NeuralEngine.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace Melodify;

static uint32_t le(const unsigned char* p, int n)
{
    uint32_t v = 0;
    for (int i = 0; i < n; ++i) v |= static_cast<uint32_t>(p[i]) << (8 * i);
    return v;
}

// PCM 16/24/32-bit or 32-bit float, downmixed to mono
static bool loadWav(const char* path, std::vector<float>& out, double& rate)
{
    std::ifstream f(path, std::ios::binary);
    std::vector<unsigned char> d((std::istreambuf_iterator<char>(f)), {});
    if (d.size() < 12 || std::memcmp(d.data(), "RIFF", 4) || std::memcmp(d.data() + 8, "WAVE", 4))
        return false;

    int format = 0, channels = 0, bits = 0;
    for (size_t pos = 12; pos + 8 <= d.size();)
    {
        const unsigned char* c = d.data() + pos;
        const size_t size = std::min<size_t>(le(c + 4, 4), d.size() - pos - 8);
        if (!std::memcmp(c, "fmt ", 4) && size >= 16)
        {
            format = le(c + 8, 2);
            channels = le(c + 10, 2);
            rate = le(c + 12, 4);
            bits = le(c + 22, 2);
            if (format == 0xFFFE && size >= 26) format = le(c + 32, 2);
        }
        else if (!std::memcmp(c, "data", 4))
        {
            const bool pcm = format == 1 && (bits == 16 || bits == 24 || bits == 32);
            const bool flt = format == 3 && bits == 32;
            if (channels < 1 || !(pcm || flt)) return false;
            const int bytes = bits / 8;
            const size_t frames = size / (bytes * channels);
            for (size_t i = 0; i < frames; ++i)
            {
                float sum = 0.0f;
                for (int ch = 0; ch < channels; ++ch)
                {
                    const uint32_t raw = le(c + 8 + (i * channels + ch) * bytes, bytes) << (32 - bits);
                    float x;
                    if (flt) std::memcpy(&x, &raw, 4);
                    else     x = static_cast<float>(static_cast<int32_t>(raw)) / 2147483648.0f;
                    sum += x;
                }
                out.push_back(sum / channels);
            }
            return !out.empty();
        }
        pos += 8 + size + (size & 1);
    }
    return false;
}

static void print(const NoteEvent* e, int n, double rate)
{
    static const char* names[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    for (int i = 0; i < n; ++i)
        std::printf("%8.3fs  %-3s %s%d  vel %d\n", e[i].eventSample / rate,
                    e[i].isNoteOn() ? "ON" : "off", names[e[i].note % 12],
                    e[i].note / 12 - 1, e[i].velocity);
}

int main(int argc, char** argv)
{
    bool polyMode = false;
    bool noteTrack = false;
    bool chromaMode = false;
    bool drumMode = false;
    float drumSensitivity = 0.6f;
    float drumRefractoryMs = 85.0f;
    float kickLow = 0.45f;
    float kickZcr = 0.35f;
    float snareMid = 0.45f;
    float snareLow = 0.60f;
    float snareZcr = 0.30f;
    float hatZcr = 0.45f;
    float hatLow = 0.40f;
    bool drumDebug = false;
    float ghostCleanup = 50.0f;
    int voiceCount = 4;
    float minRelativeSalience = 0.4f;
    int minNote = 36;
    int maxNote = 84;
    float fundamentalGate = 0.16f;
    int releaseFrames = 5;
    std::string engineName;
    std::string modelPath;
    std::string pitchModelPath;
    float neuralOnset = 0.5f;
    float neuralFrame = 0.3f;
    float neuralMinLen = 0.10f;
    float neuralLatencyMs = 76.0f;
    float neuralOnsetStrength = 0.4f;
    bool neuralOnsetSet = false;
    bool voiceMode = false;
    float voiceMinFreq = 80.0f;
    float voiceMaxFreq = 1000.0f;
    float voiceConf = 0.60f;
    float voiceYin = 0.17f;
    float voiceNoteOnMs = 40.0f;
    float voiceNoteOffMs = 80.0f;
    float voiceMinDurMs = 40.0f;
    float voiceSmoothMs = 30.0f;
    const char* inputPath = nullptr;

    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--poly") == 0)
            polyMode = true;
        else if (std::strcmp(argv[i], "--poly-notes") == 0)
        {
            polyMode = true;
            noteTrack = true;
        }
        else if (std::strcmp(argv[i], "--chroma") == 0)
        {
            polyMode = true;
            chromaMode = true;
        }
        else if (std::strcmp(argv[i], "--drums") == 0)
            drumMode = true;
        else if (std::strcmp(argv[i], "--drum-sens") == 0 && i + 1 < argc)
            drumSensitivity = std::strtof(argv[++i], nullptr);
        else if (std::strcmp(argv[i], "--drum-refractory") == 0 && i + 1 < argc)
            drumRefractoryMs = std::strtof(argv[++i], nullptr);
        else if (std::strcmp(argv[i], "--kick-low") == 0 && i + 1 < argc)
            kickLow = std::strtof(argv[++i], nullptr);
        else if (std::strcmp(argv[i], "--kick-zcr") == 0 && i + 1 < argc)
            kickZcr = std::strtof(argv[++i], nullptr);
        else if (std::strcmp(argv[i], "--snare-mid") == 0 && i + 1 < argc)
            snareMid = std::strtof(argv[++i], nullptr);
        else if (std::strcmp(argv[i], "--snare-low") == 0 && i + 1 < argc)
            snareLow = std::strtof(argv[++i], nullptr);
        else if (std::strcmp(argv[i], "--snare-zcr") == 0 && i + 1 < argc)
            snareZcr = std::strtof(argv[++i], nullptr);
        else if (std::strcmp(argv[i], "--hat-zcr") == 0 && i + 1 < argc)
            hatZcr = std::strtof(argv[++i], nullptr);
        else if (std::strcmp(argv[i], "--hat-low") == 0 && i + 1 < argc)
            hatLow = std::strtof(argv[++i], nullptr);
        else if (std::strcmp(argv[i], "--drum-debug") == 0)
            drumDebug = true;
        else if (std::strcmp(argv[i], "--ghost") == 0 && i + 1 < argc)
            ghostCleanup = std::strtof(argv[++i], nullptr);
        else if (std::strcmp(argv[i], "--voices") == 0 && i + 1 < argc)
            voiceCount = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--min-sal") == 0 && i + 1 < argc)
            minRelativeSalience = std::strtof(argv[++i], nullptr);
        else if (std::strcmp(argv[i], "--min-note") == 0 && i + 1 < argc)
            minNote = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--max-note") == 0 && i + 1 < argc)
            maxNote = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--gate") == 0 && i + 1 < argc)
            fundamentalGate = std::strtof(argv[++i], nullptr);
        else if (std::strcmp(argv[i], "--release") == 0 && i + 1 < argc)
            releaseFrames = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--engine") == 0 && i + 1 < argc)
            engineName = argv[++i];
        else if (std::strcmp(argv[i], "--model") == 0 && i + 1 < argc)
            modelPath = argv[++i];
        else if (std::strcmp(argv[i], "--pitch-model") == 0 && i + 1 < argc)
            pitchModelPath = argv[++i];
        else if (std::strcmp(argv[i], "--onset") == 0 && i + 1 < argc)
        {
            neuralOnset = static_cast<float>(std::atof(argv[++i]));
            neuralOnsetSet = true;
        }
        else if (std::strcmp(argv[i], "--frame") == 0 && i + 1 < argc)
            neuralFrame = static_cast<float>(std::atof(argv[++i]));
        else if (std::strcmp(argv[i], "--min-len") == 0 && i + 1 < argc)
            neuralMinLen = static_cast<float>(std::atof(argv[++i]));
        else if (std::strcmp(argv[i], "--latency-ms") == 0 && i + 1 < argc)
            neuralLatencyMs = static_cast<float>(std::atof(argv[++i]));
        else if (std::strcmp(argv[i], "--onset-strength") == 0 && i + 1 < argc)
            neuralOnsetStrength = static_cast<float>(std::atof(argv[++i]));
        else if (std::strcmp(argv[i], "--voice") == 0)
            voiceMode = true;
        else if (std::strcmp(argv[i], "--voice-min-freq") == 0 && i + 1 < argc)
            voiceMinFreq = std::strtof(argv[++i], nullptr);
        else if (std::strcmp(argv[i], "--voice-max-freq") == 0 && i + 1 < argc)
            voiceMaxFreq = std::strtof(argv[++i], nullptr);
        else if (std::strcmp(argv[i], "--voice-conf") == 0 && i + 1 < argc)
            voiceConf = std::strtof(argv[++i], nullptr);
        else if (std::strcmp(argv[i], "--voice-yin") == 0 && i + 1 < argc)
            voiceYin = std::strtof(argv[++i], nullptr);
        else if (std::strcmp(argv[i], "--voice-note-on") == 0 && i + 1 < argc)
            voiceNoteOnMs = std::strtof(argv[++i], nullptr);
        else if (std::strcmp(argv[i], "--voice-note-off") == 0 && i + 1 < argc)
            voiceNoteOffMs = std::strtof(argv[++i], nullptr);
        else if (std::strcmp(argv[i], "--voice-min-dur") == 0 && i + 1 < argc)
            voiceMinDurMs = std::strtof(argv[++i], nullptr);
        else if (std::strcmp(argv[i], "--voice-smooth") == 0 && i + 1 < argc)
            voiceSmoothMs = std::strtof(argv[++i], nullptr);
        else
            inputPath = argv[i];
    }

    if (!neuralOnsetSet && engineName == "guitar")
        neuralOnset = 0.65f;

    std::vector<float> audio;
    EngineConfiguration config;
    if (inputPath == nullptr || !loadWav(inputPath, audio, config.sampleRate))
    {
        std::fprintf(stderr, "usage: melodify_cli [--poly [--ghost 0..100] [--voices 1..8] [--min-note N] [--max-note N] [--gate F] [--release N]] | [--drums [--drum-sens F] [--drum-refractory MS] [--kick-low F] [--kick-zcr F] [--snare-mid F] [--snare-low F] [--snare-zcr F] [--hat-zcr F] [--hat-low F] [--drum-debug]] file.wav (PCM or float WAV)\n");
        return 1;
    }

    if (!engineName.empty())
    {
        if (modelPath.empty())
        {
            std::fprintf(stderr, "melodify: --engine needs --model <path/to/model.onnx>\n");
            return 2;
        }

        auto engine = createNeuralEngine(engineName);
        if (!engine)
            return 2;

        NeuralConfig cfg;
        cfg.onsetThreshold = neuralOnset;
        cfg.frameThreshold = neuralFrame;
        cfg.minNoteLengthSec = neuralMinLen;
        cfg.latencyMs = neuralLatencyMs;
        cfg.minOnsetStrength = neuralOnsetStrength;
        engine->configure(cfg);

        if (!pitchModelPath.empty())
            engine->setAuxModel(pitchModelPath);

        std::string error;
        if (!engine->load(modelPath, error))
        {
            std::fprintf(stderr, "melodify: failed to load model '%s': %s\n",
                         modelPath.c_str(), error.c_str());
            return 2;
        }

        const auto notes = engine->transcribe(audio.data(), audio.size(), config.sampleRate, error);
        if (!error.empty())
            std::fprintf(stderr, "melodify: %s\n", error.c_str());

        std::printf("# start_sec,end_sec,note,velocity\n");
        for (const auto& n : notes)
            std::printf("%.4f,%.4f,%d,%d\n",
                        static_cast<double>(n.startSample) / config.sampleRate,
                        static_cast<double>(n.endSample) / config.sampleRate,
                        n.note, n.velocity);
        return 0;
    }

    if (drumMode)
    {
        TransientDetector detector;
        detector.prepare(config.sampleRate);
        detector.setRefractoryMs(drumRefractoryMs);

        struct DrumHit
        {
            int64_t sample = 0;
            int note = 0;
            int velocity = 100;
        };
        std::vector<DrumHit> hits;
        hits.reserve(4096);

        constexpr int hop = 1024;
        for (int64_t pos = 0; pos + hop <= static_cast<int64_t>(audio.size()); pos += hop)
        {
            TriggerHit hit;
            TriggerFeature feature;
            if (!detector.process(audio.data() + pos, hop, drumSensitivity, hit, feature))
                continue;

            const int64_t onset = pos + hop / 2;
            const int velocity = hit.velocity > 0 ? hit.velocity : 100;
            if (drumDebug)
                std::fprintf(stderr, "%.3f low %.2f mid %.2f zcr %.2f vel %d\n",
                             static_cast<double>(pos + hop / 2) / config.sampleRate,
                             feature.lowRatio, feature.midRatio, feature.zcr, velocity);
            auto emit = [&](int note)
            {
                hits.push_back({onset, note, velocity});
            };

            if (feature.lowRatio >= kickLow && feature.zcr <= kickZcr)
                emit(36);
            if (feature.midRatio >= snareMid && feature.lowRatio <= snareLow && feature.zcr >= snareZcr)
                emit(38);
            if (feature.zcr >= hatZcr && feature.lowRatio <= hatLow)
                emit(42);
        }

        std::sort(hits.begin(), hits.end(),
                  [](const DrumHit& a, const DrumHit& b) { return a.sample < b.sample; });

        std::printf("# start_sec,end_sec,note,velocity\n");
        for (const auto& hit : hits)
        {
            const double start = static_cast<double>(hit.sample) / config.sampleRate;
            std::printf("%.4f,%.4f,%d,%d\n", start, start + 0.060, hit.note, hit.velocity);
        }
        return 0;
    }

    if (polyMode)
    {
        PolyphonicDetector detector;
        detector.prepare(config.sampleRate);
        detector.setVoiceCount(voiceCount);
        detector.setNoteRange(minNote, maxNote);
        detector.setFundamentalGate(fundamentalGate);
        detector.setReleaseHoldFrames(releaseFrames);
        detector.setMinRelativeSalience(minRelativeSalience);

        struct Chord
        {
            int64_t start = 0;
            int64_t end = 0;
            std::array<int, PolyphonicDetector::kMaxVoices> notes {};
            int count = 0;
            int velocity = 96;
        };

        struct Segment
        {
            int64_t start = 0;
            int64_t end = 0;
            int note = -1;
            int velocity = 96;
        };

        std::vector<Chord> chords;
        std::vector<Segment> segments;
        chords.reserve(4096);
        segments.reserve(8192);

        std::array<int64_t, 128> noteStart;
        std::array<int, 128> noteVelocity {};
        noteStart.fill(-1);

        constexpr int hop = 1024;
        std::array<int, PolyphonicDetector::kMaxVoices> prevNotes;
        prevNotes.fill(-1);
        int prevCount = 0;
        int openIdx = -1;

        if (chromaMode)
            std::printf("# time,c0,c1,c2,c3,c4,c5,c6,c7,c8,c9,c10,c11\n");

        for (int64_t pos = 0; pos + PolyphonicDetector::kFftSize <= static_cast<int64_t>(audio.size()); pos += hop)
        {
            std::array<int, PolyphonicDetector::kMaxVoices> notes;
            notes.fill(-1);
            int count = 0;
            std::array<float, 12> chroma {};
            int velocity = 96;

            detector.process(audio.data() + pos, PolyphonicDetector::kFftSize, 0.004f,
                             ghostCleanup, notes, count, chroma, velocity);

            if (chromaMode)
            {
                std::printf("%.4f", static_cast<double>(pos) / config.sampleRate);
                for (float value : chroma)
                    std::printf(",%.6f", value);
                std::printf("\n");
                continue;
            }

            if (noteTrack)
            {
                std::array<bool, 128> present {};
                for (int c = 0; c < count; ++c)
                    present[static_cast<size_t>(notes[static_cast<size_t>(c)])] = true;

                for (int n = 0; n < 128; ++n)
                {
                    const size_t idx = static_cast<size_t>(n);
                    if (present[idx] && noteStart[idx] < 0)
                    {
                        noteStart[idx] = pos;
                        noteVelocity[idx] = velocity;
                    }
                    else if (!present[idx] && noteStart[idx] >= 0)
                    {
                        segments.push_back({noteStart[idx], pos, n, noteVelocity[idx]});
                        noteStart[idx] = -1;
                    }
                }
                continue;
            }

            bool same = (count == prevCount);
            if (same)
            {
                for (int c = 0; c < count; ++c)
                {
                    if (notes[static_cast<size_t>(c)] != prevNotes[static_cast<size_t>(c)])
                    {
                        same = false;
                        break;
                    }
                }
            }
            if (same)
                continue;

            if (openIdx >= 0)
            {
                chords[static_cast<size_t>(openIdx)].end = pos;
                openIdx = -1;
            }
            if (count > 0)
            {
                Chord chord;
                chord.start = pos;
                chord.end = pos;
                chord.notes = notes;
                chord.count = count;
                chord.velocity = velocity;
                chords.push_back(chord);
                openIdx = static_cast<int>(chords.size()) - 1;
            }

            prevNotes = notes;
            prevCount = count;
        }

        if (chromaMode)
            return 0;

        std::printf("# start_sec,end_sec,note,velocity\n");

        if (noteTrack)
        {
            for (int n = 0; n < 128; ++n)
            {
                if (noteStart[static_cast<size_t>(n)] >= 0)
                    segments.push_back({noteStart[static_cast<size_t>(n)],
                                        static_cast<int64_t>(audio.size()), n,
                                        noteVelocity[static_cast<size_t>(n)]});
            }

            std::sort(segments.begin(), segments.end(),
                      [](const Segment& a, const Segment& b) { return a.start < b.start; });

            for (const auto& segment : segments)
                std::printf("%.4f,%.4f,%d,%d\n",
                            static_cast<double>(segment.start) / config.sampleRate,
                            static_cast<double>(segment.end) / config.sampleRate,
                            segment.note, segment.velocity);
            return 0;
        }

        if (openIdx >= 0)
            chords[static_cast<size_t>(openIdx)].end = static_cast<int64_t>(audio.size());

        // Same file-level ghost cleanup the plugin applies after transcription.
        const double minCleanSec = 0.015 + 0.095 * static_cast<double>(ghostCleanup) / 100.0;
        const int64_t minCleanSamples = static_cast<int64_t>(minCleanSec * config.sampleRate);
        const int minVelocity = static_cast<int>(std::lround(static_cast<double>(ghostCleanup) * 0.35));

        for (const auto& chord : chords)
        {
            if (ghostCleanup > 5.0f && (chord.end - chord.start < minCleanSamples || chord.velocity < minVelocity))
                continue;
            for (int c = 0; c < chord.count; ++c)
                std::printf("%.4f,%.4f,%d,%d\n",
                            static_cast<double>(chord.start) / config.sampleRate,
                            static_cast<double>(chord.end) / config.sampleRate,
                            chord.notes[static_cast<size_t>(c)], chord.velocity);
        }
        return 0;
    }

    if (voiceMode)
    {
        EngineConfiguration vc = config;
        vc.minFrequencyHz = voiceMinFreq;
        vc.maxFrequencyHz = voiceMaxFreq;
        vc.confidenceThreshold = voiceConf;
        vc.yinThreshold = voiceYin;
        vc.noteOnThresholdMs = voiceNoteOnMs;
        vc.noteOffThresholdMs = voiceNoteOffMs;
        vc.minNoteDurationMs = voiceMinDurMs;
        vc.pitchSmoothingMs = voiceSmoothMs;
        vc.validate();

        const int window = vc.sampleRate > 50000.0 ? 4096 : 2048;
        const int hop = 256;

        YinDetector detector;
        detector.prepare(vc);
        NoteStateMachine state(vc);
        NoteEvent events[8];

        struct Voice
        {
            int64_t start = 0;
            int64_t end = 0;
            int note = 0;
            int velocity = 100;
            bool open = true;
        };
        std::vector<Voice> voices;
        voices.reserve(2048);

        auto consume = [&](const NoteEvent* e, int n)
        {
            for (int i = 0; i < n; ++i)
            {
                if (e[i].isNoteOn())
                {
                    Voice v;
                    v.start = e[i].startSample;
                    v.end = e[i].startSample;
                    v.note = e[i].note;
                    v.velocity = e[i].velocity;
                    v.open = true;
                    voices.push_back(v);
                }
                else
                {
                    for (int k = static_cast<int>(voices.size()) - 1; k >= 0; --k)
                    {
                        if (voices[static_cast<size_t>(k)].open
                            && voices[static_cast<size_t>(k)].note == e[i].note)
                        {
                            voices[static_cast<size_t>(k)].end = e[i].endSample;
                            voices[static_cast<size_t>(k)].open = false;
                            break;
                        }
                    }
                }
            }
        };

        const int64_t total = static_cast<int64_t>(audio.size());
        for (int64_t pos = 0; pos + window <= total; pos += hop)
        {
            AudioFrameMetadata meta;
            meta.samplePosition = pos;
            meta.timestampSeconds = static_cast<double>(pos) / vc.sampleRate;
            meta.numSamples = window;
            meta.sampleRate = vc.sampleRate;

            PitchFrame frame;
            detector.process(audio.data() + pos, window, meta, frame);
            frame.samplePosition = pos;

            const int n = state.update(frame, events, 8);
            consume(events, n);
        }

        // Feed silence past the end so the final note gets released.
        for (int k = 1; k <= 128; ++k)
        {
            PitchFrame silent;
            silent.samplePosition = total + static_cast<int64_t>(k) * hop;
            silent.isVoiced = false;
            silent.confidence = 0.0f;

            const int n = state.update(silent, events, 8);
            consume(events, n);
            if (state.getCurrentNote() < 0)
                break;
        }

        for (auto& v : voices)
            if (v.open)
            {
                v.end = total;
                v.open = false;
            }

        std::sort(voices.begin(), voices.end(),
                  [](const Voice& a, const Voice& b) { return a.start < b.start; });

        std::printf("# start_sec,end_sec,note,velocity\n");
        for (const auto& v : voices)
            std::printf("%.4f,%.4f,%d,%d\n",
                        static_cast<double>(v.start) / vc.sampleRate,
                        static_cast<double>(v.end) / vc.sampleRate,
                        v.note, v.velocity);
        return 0;
    }

    const int window = config.sampleRate > 50000.0 ? 4096 : 2048;
    const int hop = config.preferredBlockSize;

    config.noteOnThresholdMs = 80.0f;
    YinDetector detector;
    detector.prepare(config);
    NoteStateMachine notes(config);
    NoteEvent events[4];

    for (size_t pos = 0; pos + window <= audio.size(); pos += hop)
    {
        AudioFrameMetadata meta;
        meta.samplePosition = static_cast<int64_t>(pos);
        meta.timestampSeconds = pos / config.sampleRate;
        meta.numSamples = window;
        meta.sampleRate = config.sampleRate;

        PitchFrame frame;
        detector.process(audio.data() + pos, window, meta, frame);
        print(events, notes.update(frame, events, 4), config.sampleRate);
    }

    // Close any note still sounding at end of file
    PitchFrame silence;
    silence.samplePosition = static_cast<int64_t>(audio.size() + config.sampleRate);
    const int last = notes.update(silence, events, 4);
    for (int i = 0; i < last; ++i)
        events[i].eventSample = static_cast<int64_t>(audio.size());
    print(events, last, config.sampleRate);
}
