// Usage: melodify_cli file.wav  -> prints the notes Melodify hears
#include "Notes/NoteStateMachine.h"
#include "Pitch/YinDetector.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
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
    std::vector<float> audio;
    EngineConfiguration config;
    if (argc != 2 || !loadWav(argv[1], audio, config.sampleRate))
    {
        std::fprintf(stderr, "usage: melodify_cli file.wav (PCM or float WAV)\n");
        return 1;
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
