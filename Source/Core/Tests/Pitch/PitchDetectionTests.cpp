#include "MelodifyCore.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>

using namespace Melodify;

static float midiToFreq(int midiNote)
{
    return 440.0f * std::pow(2.0f, (midiNote - 69) / 12.0f);
}

TEST_CASE("PitchFrame default construction")
{
    PitchFrame frame;
    REQUIRE(frame.frequencyHz == 0.0);
    REQUIRE(frame.midiNote == -1);
    REQUIRE(frame.confidence == 0.0f);
    REQUIRE_FALSE(frame.hasPitch());
    REQUIRE_FALSE(frame.isVoiced);
}

TEST_CASE("PitchFrame reset")
{
    PitchFrame frame;
    frame.frequencyHz = 440.0;
    frame.midiNote = 69;
    frame.confidence = 0.9f;
    frame.isVoiced = true;
    frame.reset();

    REQUIRE(frame.frequencyHz == 0.0);
    REQUIRE(frame.midiNote == -1);
    REQUIRE(frame.confidence == 0.0f);
    REQUIRE_FALSE(frame.isVoiced);
}

TEST_CASE("YinDetector prepare")
{
    EngineConfiguration config;
    config.sampleRate = 44100.0;
    config.minFrequencyHz = 65.0f;
    config.maxFrequencyHz = 1100.0f;
    config.confidenceThreshold = 0.1f;  // Very low threshold for testing

    YinDetector detector;
    REQUIRE_FALSE(detector.isPrepared());

    bool ok = detector.prepare(config);
    REQUIRE(ok);
    REQUIRE(detector.isPrepared());
    REQUIRE(std::string(detector.getName()) == "yin");

    // Reset should not un-prepare
    detector.reset();
    REQUIRE(detector.isPrepared());
}

TEST_CASE("YinDetector silence handling")
{
    EngineConfiguration config;
    config.sampleRate = 44100.0;
    config.minFrequencyHz = 65.0f;
    config.maxFrequencyHz = 1100.0f;
    config.confidenceThreshold = 0.1f;  // Very low threshold for testing

    YinDetector detector;
    REQUIRE(detector.prepare(config));

    std::vector<float> silentBuffer(256, 0.0f);
    AudioFrameMetadata meta;
    meta.timestampSeconds = 0.0;
    meta.samplePosition = 0;
    meta.numSamples = 256;
    meta.sampleRate = 44100.0;
    meta.isSilent = true;
    meta.isClipping = false;

    PitchFrame frame;
    bool result = detector.process(silentBuffer.data(), 256, meta, frame);

    REQUIRE_FALSE(result);
    REQUIRE_FALSE(frame.hasPitch());
    REQUIRE_FALSE(frame.isVoiced);
    REQUIRE(frame.frequencyHz == 0.0);
}

TEST_CASE("YinDetector pure tone detection", "[pitch][integration]")
{
    EngineConfiguration config;
    config.sampleRate = 44100.0;
    config.minFrequencyHz = 65.0f;
    config.maxFrequencyHz = 1100.0f;
    config.confidenceThreshold = 0.1f;  // Very low threshold for testing

    YinDetector detector;
    REQUIRE(detector.prepare(config));

    // Generate a 440 Hz sine wave (A4)
    const float freqHz = 440.0f;
    const int sampleRate = 44100;
    const int numSamples = 2048;

    std::vector<float> buffer(numSamples);
    for (int i = 0; i < numSamples; ++i)
    {
        double t = static_cast<double>(i) / sampleRate;
        buffer[i] = 0.5f * std::sin(2.0 * M_PI * freqHz * t);
    }

    AudioFrameMetadata meta;
    meta.timestampSeconds = 0.0;
    meta.samplePosition = 0;
    meta.numSamples = static_cast<int>(buffer.size());
    meta.sampleRate = 44100.0;
    meta.isSilent = false;
    meta.isClipping = false;

    PitchFrame frame;
    bool result = detector.process(buffer.data(), static_cast<int>(buffer.size()), meta, frame);

    REQUIRE(result);
    REQUIRE(frame.hasPitch());
    REQUIRE(frame.isVoiced);
    REQUIRE(frame.frequencyHz > 400.0);  // Allow some tolerance
    REQUIRE(frame.frequencyHz < 480.0);
    REQUIRE(frame.midiNote == 69);  // A4
    REQUIRE(frame.confidence > 0.5f);
}

TEST_CASE("YinDetector A3 (220 Hz)", "[pitch][integration]")
{
    EngineConfiguration config;
    config.sampleRate = 44100.0;
    config.minFrequencyHz = 65.0f;
    config.maxFrequencyHz = 1100.0f;
    config.confidenceThreshold = 0.1f;  // Very low threshold for testing

    YinDetector detector;
    REQUIRE(detector.prepare(config));

    const float freqHz = 220.0f;  // A3
    const int sampleRate = 44100;
    const int numSamples = 2048;

    std::vector<float> buffer(numSamples);
    for (int i = 0; i < numSamples; ++i)
    {
        double t = static_cast<double>(i) / sampleRate;
        buffer[i] = 0.5f * std::sin(2.0 * M_PI * freqHz * t);
    }

    AudioFrameMetadata meta;
    meta.timestampSeconds = 0.0;
    meta.samplePosition = 0;
    meta.numSamples = static_cast<int>(buffer.size());
    meta.sampleRate = 44100.0;
    meta.isSilent = false;
    meta.isClipping = false;

    PitchFrame frame;
    bool result = detector.process(buffer.data(), static_cast<int>(buffer.size()), meta, frame);

    REQUIRE(result);
    REQUIRE(frame.hasPitch());
    REQUIRE(frame.isVoiced);
    REQUIRE(frame.frequencyHz > 200.0);
    REQUIRE(frame.frequencyHz < 240.0);
    REQUIRE(frame.midiNote == 57);  // A3
}

TEST_CASE("YinDetector C4 (261.63 Hz)", "[pitch][integration]")
{
    EngineConfiguration config;
    config.sampleRate = 44100.0;
    config.minFrequencyHz = 65.0f;
    config.maxFrequencyHz = 1100.0f;
    config.confidenceThreshold = 0.1f;  // Very low threshold for testing

    YinDetector detector;
    REQUIRE(detector.prepare(config));

    const float freqHz = 261.63f;  // C4
    const int sampleRate = 44100;
    const int numSamples = 2048;

    std::vector<float> buffer(numSamples);
    for (int i = 0; i < numSamples; ++i)
    {
        double t = static_cast<double>(i) / sampleRate;
        buffer[i] = 0.5f * std::sin(2.0 * M_PI * freqHz * t);
    }

    AudioFrameMetadata meta;
    meta.timestampSeconds = 0.0;
    meta.samplePosition = 0;
    meta.numSamples = static_cast<int>(buffer.size());
    meta.sampleRate = 44100.0;
    meta.isSilent = false;
    meta.isClipping = false;

    PitchFrame frame;
    bool result = detector.process(buffer.data(), static_cast<int>(buffer.size()), meta, frame);

    REQUIRE(result);
    REQUIRE(frame.hasPitch());
    REQUIRE(frame.isVoiced);
    REQUIRE(frame.frequencyHz > 240.0);
    REQUIRE(frame.frequencyHz < 280.0);
    REQUIRE(frame.midiNote == 60);  // C4
}

TEST_CASE("YinDetector C5 (523.25 Hz)", "[pitch][integration]")
{
    EngineConfiguration config;
    config.sampleRate = 44100.0;
    config.minFrequencyHz = 65.0f;
    config.maxFrequencyHz = 1100.0f;
    config.confidenceThreshold = 0.1f;  // Very low threshold for testing

    YinDetector detector;
    REQUIRE(detector.prepare(config));

    const float freqHz = 523.25f;  // C5
    const int sampleRate = 44100;
    const int numSamples = 2048;

    std::vector<float> buffer(numSamples);
    for (int i = 0; i < numSamples; ++i)
    {
        double t = static_cast<double>(i) / sampleRate;
        buffer[i] = 0.5f * std::sin(2.0 * M_PI * freqHz * t);
    }

    AudioFrameMetadata meta;
    meta.timestampSeconds = 0.0;
    meta.samplePosition = 0;
    meta.numSamples = static_cast<int>(buffer.size());
    meta.sampleRate = 44100.0;
    meta.isSilent = false;
    meta.isClipping = false;

    PitchFrame frame;
    bool result = detector.process(buffer.data(), static_cast<int>(buffer.size()), meta, frame);

    REQUIRE(result);
    REQUIRE(frame.hasPitch());
    REQUIRE(frame.isVoiced);
    REQUIRE(frame.frequencyHz > 500.0);
    REQUIRE(frame.frequencyHz < 550.0);
    REQUIRE(frame.midiNote == 72);  // C5
}

TEST_CASE("YinDetector low vocal note (E2 ~82 Hz)", "[pitch][integration]")
{
    EngineConfiguration config;
    config.sampleRate = 44100.0;
    config.minFrequencyHz = 65.0f;
    config.maxFrequencyHz = 1100.0f;
    config.confidenceThreshold = 0.1f;  // Very low threshold for testing

    YinDetector detector;
    REQUIRE(detector.prepare(config));

    const float freqHz = 82.41f;  // E2
    const int sampleRate = 44100;
    const int numSamples = 4096;  // Need more samples for low frequencies

    std::vector<float> buffer(numSamples);
    for (int i = 0; i < numSamples; ++i)
    {
        double t = static_cast<double>(i) / sampleRate;
        buffer[i] = 0.5f * std::sin(2.0 * M_PI * freqHz * t);
    }

    AudioFrameMetadata meta;
    meta.timestampSeconds = 0.0;
    meta.samplePosition = 0;
    meta.numSamples = static_cast<int>(buffer.size());
    meta.sampleRate = 44100.0;
    meta.isSilent = false;
    meta.isClipping = false;

    PitchFrame frame;
    bool result = detector.process(buffer.data(), static_cast<int>(buffer.size()), meta, frame);

    REQUIRE(result);
    REQUIRE(frame.hasPitch());
    REQUIRE(frame.isVoiced);
    REQUIRE(frame.frequencyHz > 70.0);
    REQUIRE(frame.frequencyHz < 95.0);
    REQUIRE(frame.midiNote == 40);  // E2
}

TEST_CASE("YinDetector high vocal note (C6 ~1046 Hz)", "[pitch][integration]")
{
    EngineConfiguration config;
    config.sampleRate = 44100.0;
    config.minFrequencyHz = 65.0f;
    config.maxFrequencyHz = 1100.0f;
    config.confidenceThreshold = 0.1f;  // Very low threshold for testing

    YinDetector detector;
    REQUIRE(detector.prepare(config));

    const float freqHz = 1046.5f;  // C6
    const int sampleRate = 44100;
    const int numSamples = 1024;

    std::vector<float> buffer(numSamples);
    for (int i = 0; i < numSamples; ++i)
    {
        double t = static_cast<double>(i) / sampleRate;
        buffer[i] = 0.5f * std::sin(2.0 * M_PI * freqHz * t);
    }

    AudioFrameMetadata meta;
    meta.timestampSeconds = 0.0;
    meta.samplePosition = 0;
    meta.numSamples = static_cast<int>(buffer.size());
    meta.sampleRate = 44100.0;
    meta.isSilent = false;
    meta.isClipping = false;

    PitchFrame frame;
    bool result = detector.process(buffer.data(), static_cast<int>(buffer.size()), meta, frame);

    REQUIRE(result);
    REQUIRE(frame.hasPitch());
    REQUIRE(frame.isVoiced);
    REQUIRE(frame.frequencyHz > 1000.0);
    REQUIRE(frame.frequencyHz < 1100.0);
    REQUIRE(frame.midiNote == 84);  // C6
}

TEST_CASE("YinDetector no false A2 after E4 ends (regression test for A2 glitch)", "[pitch][regression]")
{
    EngineConfiguration config;
    config.sampleRate = 48000.0;  // scale.wav is 48kHz
    config.minFrequencyHz = 65.0f;
    config.maxFrequencyHz = 1100.0f;
    config.confidenceThreshold = 0.15f;  // Default threshold

    YinDetector detector;
    REQUIRE(detector.prepare(config));

    const int sampleRate = 48000;
    const int window = 2048;
    const int hop = 256;

    // Build a signal: E4 sine for ~0.5s, then silence (noise floor)
    std::vector<float> signal;
    const float e4Freq = 329.63f;  // E4
    const int e4Frames = static_cast<int>(0.5 * sampleRate);
    const int noiseFrames = static_cast<int>(0.3 * sampleRate);
    const int totalFrames = e4Frames + noiseFrames;
    signal.resize(totalFrames);

    // E4 portion
    for (int i = 0; i < e4Frames; ++i)
    {
        double t = static_cast<double>(i) / sampleRate;
        signal[i] = 0.3f * std::sin(2.0 * M_PI * 329.63f * t);
    }

    // Noise floor portion (low-level noise)
    for (int i = e4Frames; i < totalFrames; ++i)
    {
        // Very low-level noise to simulate room ambience
        signal[i] = (static_cast<float>(rand()) / RAND_MAX - 0.5f) * 0.001f;
    }

    bool foundFalseA2 = false;
    PitchFrame frame;
    AudioFrameMetadata meta;
    meta.sampleRate = 48000.0;
    meta.isSilent = false;
    meta.isClipping = false;

    // Process in windows around the transition (E4 end + noise)
    int transitionStart = e4Frames - window;  // Start a bit before E4 ends
    int transitionEnd = e4Frames + window * 2;  // End well into noise floor

    for (int pos = transitionStart; pos + 2048 <= totalFrames; pos += 256)
    {
        AudioFrameMetadata meta;
        meta.timestampSeconds = static_cast<double>(pos) / sampleRate;
        meta.samplePosition = pos;
        meta.numSamples = 2048;
        meta.sampleRate = 48000.0;
        meta.isSilent = false;
        meta.isClipping = false;

        PitchFrame frame;
        bool result = detector.process(signal.data() + pos, 2048, meta, frame);

        // Check for false A2 (midi 45) in the noise floor after E4 ends
        if (pos > e4Frames && frame.isVoiced && frame.midiNote == 45)
        {
            foundFalseA2 = true;
            break;
        }
    }

    // Should NOT detect false A2 in noise floor after E4 ends
    REQUIRE_FALSE(foundFalseA2);
}
