// Feeds a WAV through NeuralStreamer exactly like the plugin does and prints
// the resulting note events. Proves the live transcription path end to end.
#include "Neural/NeuralStreamer.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace
{
struct Wav
{
    std::vector<float> mono;
    double sampleRate = 44100.0;
};

bool readWav(const char* path, Wav& out)
{
    FILE* f = std::fopen(path, "rb");
    if (f == nullptr)
        return false;

    char riff[12] {};
    if (std::fread(riff, 1, 12, f) != 12 || std::memcmp(riff, "RIFF", 4) != 0
        || std::memcmp(riff + 8, "WAVE", 4) != 0)
    {
        std::fclose(f);
        return false;
    }

    int channels = 1;
    int bits = 16;
    int format = 1;
    std::vector<unsigned char> data;

    for (;;)
    {
        char header[8] {};
        if (std::fread(header, 1, 8, f) != 8)
            break;
        const unsigned int size = static_cast<unsigned int>(header[4])
                                | (static_cast<unsigned int>(header[5]) << 8)
                                | (static_cast<unsigned int>(header[6]) << 16)
                                | (static_cast<unsigned int>(header[7]) << 24);

        if (std::memcmp(header, "fmt ", 4) == 0)
        {
            std::vector<unsigned char> fmt(size);
            if (std::fread(fmt.data(), 1, size, f) != size)
                break;
            if (size >= 16)
            {
                format = fmt[0] | (fmt[1] << 8);
                channels = fmt[2] | (fmt[3] << 8);
                out.sampleRate = static_cast<double>(fmt[4] | (fmt[5] << 8)
                                                   | (fmt[6] << 16)
                                                   | (static_cast<unsigned int>(fmt[7]) << 24));
                bits = fmt[14] | (fmt[15] << 8);
            }
        }
        else if (std::memcmp(header, "data", 4) == 0)
        {
            data.resize(size);
            if (std::fread(data.data(), 1, size, f) != size)
                break;
            break;
        }
        else
        {
            std::fseek(f, static_cast<long>(size), SEEK_CUR);
        }
    }

    std::fclose(f);
    if (data.empty() || channels <= 0)
        return false;

    const int bytesPerSample = bits / 8;
    const size_t frames = data.size() / static_cast<size_t>(bytesPerSample * channels);
    out.mono.assign(frames, 0.0f);

    for (size_t i = 0; i < frames; ++i)
    {
        float sum = 0.0f;
        for (int c = 0; c < channels; ++c)
        {
            const size_t offset = (i * static_cast<size_t>(channels) + static_cast<size_t>(c))
                                * static_cast<size_t>(bytesPerSample);
            if (format == 3 && bits == 32)
            {
                float v = 0.0f;
                std::memcpy(&v, data.data() + offset, 4);
                sum += v;
            }
            else if (bits == 16)
            {
                short v = 0;
                std::memcpy(&v, data.data() + offset, 2);
                sum += static_cast<float>(v) / 32768.0f;
            }
            else if (bits == 24)
            {
                const int v = (data[offset] << 8) | (data[offset + 1] << 16) | (data[offset + 2] << 24);
                sum += static_cast<float>(v >> 8) / 8388608.0f;
            }
        }
        out.mono[i] = sum / static_cast<float>(channels);
    }

    return true;
}
} // namespace

int main(int argc, char** argv)
{
    if (argc < 3)
    {
        std::fprintf(stderr, "usage: %s <model.onnx> <file.wav> [seconds]\n", argv[0]);
        return 2;
    }

    Wav wav;
    if (!readWav(argv[2], wav))
    {
        std::fprintf(stderr, "cannot read %s\n", argv[2]);
        return 1;
    }

    size_t limit = wav.mono.size();
    if (argc > 3)
    {
        const double sec = std::atof(argv[3]);
        if (sec > 0.0)
            limit = std::min(limit, static_cast<size_t>(sec * wav.sampleRate));
    }

    Melodify::NeuralStreamer streamer;
    Melodify::NeuralConfig cfg;
    cfg.onsetThreshold = 0.5f;
    cfg.frameThreshold = 0.35f;
    cfg.minNoteLengthSec = 0.05f;
    streamer.configure(cfg);

    if (!streamer.start("basic-pitch", argv[1], "", wav.sampleRate))
        return 1;

    for (int i = 0; i < 100 && !streamer.isReady() && !streamer.hasFailed(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(50));

    if (!streamer.isReady())
    {
        std::fprintf(stderr, "engine not ready: %s\n", streamer.statusMessage().c_str());
        return 1;
    }

    std::printf("window=%.2f s\n", streamer.windowSeconds());

    std::vector<Melodify::NeuralEvent> events;
    size_t pos = 0;
    const int block = 512;
    int on = 0;
    int off = 0;

    while (pos < limit)
    {
        const int n = static_cast<int>(std::min<size_t>(static_cast<size_t>(block), limit - pos));
        streamer.pushAudio(wav.mono.data() + pos, n);
        pos += static_cast<size_t>(n);

        events.clear();
        streamer.drainEvents(events);
        for (const auto& e : events)
        {
            std::printf("%s %.3f %.3f note=%d vel=%d\n",
                        e.noteOn ? "ON " : "OFF",
                        static_cast<double>(e.sample) / wav.sampleRate,
                        static_cast<double>(e.sample) / wav.sampleRate,
                        e.note, e.velocity);
            (e.noteOn ? on : off)++;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    // Flush: the worker only sees audio as it settles, so let it catch up.
    for (int i = 0; i < 400; ++i)
    {
        events.clear();
        streamer.drainEvents(events);
        for (const auto& e : events)
        {
            std::printf("%s %.3f %.3f note=%d vel=%d\n",
                        e.noteOn ? "ON " : "OFF",
                        static_cast<double>(e.sample) / wav.sampleRate,
                        static_cast<double>(e.sample) / wav.sampleRate,
                        e.note, e.velocity);
            (e.noteOn ? on : off)++;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
        if (i > 40 && events.empty())
            break;
    }

    std::printf("note ons=%d offs=%d\n", on, off);
    streamer.stop();
    return 0;
}
