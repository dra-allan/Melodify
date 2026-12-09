#include "MelodifyParameters.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace Melodify
{

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // minFrequency: 40-200 Hz
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParameterIDs::minFrequency,
        "Min Frequency",
        juce::NormalisableRange<float>(40.0f, 200.0f, 1.0f),
        65.0f));

    // maxFrequency: 800-2000 Hz
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParameterIDs::maxFrequency,
        "Max Frequency",
        juce::NormalisableRange<float>(800.0f, 2000.0f, 1.0f),
        1100.0f));

    // confidenceThreshold: 0-1 (default 0.80). The full range matches the
    // confidence meter 1:1, so the marker sits exactly where the bar must reach.
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParameterIDs::confidenceThreshold,
        "Confidence Threshold",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.80f));

    // sensitivity: YIN CMNDF dip threshold 0.10-0.20 (default 0.15, the value
    // that used to be hard-coded). The periodicity gate is 1 - sensitivity, so
    // 0.15 means a dip must reach 85% periodicity before it is considered.
    // The range is capped at 0.20 because the separate 0.80 confidence gate
    // rejects anything above cmndf 0.20, so a wider range would be inert.
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParameterIDs::sensitivity,
        "Sensitivity",
        juce::NormalisableRange<float>(0.10f, 0.20f, 0.001f),
        0.15f));

    // noteOnThresholdMs: 5-100ms (default 25ms)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParameterIDs::noteOnThresholdMs,
        "Note-On Threshold",
        juce::NormalisableRange<float>(5.0f, 100.0f, 1.0f),
        25.0f));

    // noteOffThresholdMs: 20-500ms (default 80ms)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParameterIDs::noteOffThresholdMs,
        "Note-Off Threshold",
        juce::NormalisableRange<float>(20.0f, 500.0f, 1.0f),
        80.0f));

    // minNoteDurationMs: 10-200ms (default 30ms)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParameterIDs::minNoteDurationMs,
        "Min Note Duration",
        juce::NormalisableRange<float>(10.0f, 200.0f, 1.0f),
        30.0f));

    // velocitySensitivity: 0.1-2.0 (default 1.0)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParameterIDs::velocitySensitivity,
        "Velocity Sensitivity",
        juce::NormalisableRange<float>(0.1f, 2.0f, 0.01f),
        1.0f));

    // midiChannel: 1-16 (default 1)
    params.push_back(std::make_unique<juce::AudioParameterInt>(
        ParameterIDs::midiChannel,
        "MIDI Channel",
        1, 16, 1));

    // transpose: -24 to +24 semitones (default 0)
    params.push_back(std::make_unique<juce::AudioParameterInt>(
        ParameterIDs::transpose,
        "Transpose",
        -24, 24, 0));

    // inputGainDb: pre-detector gain. Raising it raises signal energy, which
    // raises the confidence value, without changing the source recording.
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParameterIDs::inputGainDb,
        "Input Gain",
        juce::NormalisableRange<float>(-24.0f, 24.0f, 0.5f),
        0.0f));

    return { params.begin(), params.end() };
}

} // namespace Melodify