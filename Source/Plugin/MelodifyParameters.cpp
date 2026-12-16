#include "MelodifyParameters.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace Melodify
{

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // minFrequency: 40-200 Hz (default 50 Hz for bassy/low voices)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParameterIDs::minFrequency,
        "Min Frequency",
        juce::NormalisableRange<float>(40.0f, 200.0f, 1.0f),
        50.0f));

    // maxFrequency: 800-2000 Hz
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParameterIDs::maxFrequency,
        "Max Frequency",
        juce::NormalisableRange<float>(800.0f, 2000.0f, 1.0f),
        1100.0f));

    // confidenceThreshold: 0-1 (default 0.45 so quiet vowels aa/ee/ii/oo/uu trigger cleanly)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParameterIDs::confidenceThreshold,
        "Confidence Threshold",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.45f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParameterIDs::sensitivity,
        "Sensitivity",
        juce::NormalisableRange<float>(0.10f, 0.28f, 0.001f),
        0.17f));

    // noteOnThresholdMs: 5-100ms (default 25ms)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParameterIDs::noteOnThresholdMs,
        "Note-On Threshold",
        juce::NormalisableRange<float>(5.0f, 100.0f, 1.0f),
        25.0f));

    // noteOffThresholdMs: 20-500ms (default 120ms to hold soft vowel transitions smoothly)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParameterIDs::noteOffThresholdMs,
        "Note-Off Threshold",
        juce::NormalisableRange<float>(20.0f, 500.0f, 1.0f),
        120.0f));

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

    // Harmony / Scale & Key parameters
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        ParameterIDs::scaleLock,
        "Scale Lock",
        false));

    params.push_back(std::make_unique<juce::AudioParameterInt>(
        ParameterIDs::scaleRoot,
        "Scale Root",
        0, 11, 9)); // A

    params.push_back(std::make_unique<juce::AudioParameterInt>(
        ParameterIDs::scaleType,
        "Scale Type",
        0, 9, 2)); // Minor

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        ParameterIDs::chordEnable,
        "Chord Enable",
        false));

    params.push_back(std::make_unique<juce::AudioParameterInt>(
        ParameterIDs::chordMode,
        "Chord Mode",
        0, 7, 1)); // Triads .. Adv Spread

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParameterIDs::scaleStickiness,
        "Scale Stickiness",
        juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f),
        70.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParameterIDs::referenceTuningHz,
        "Reference Tuning",
        juce::NormalisableRange<float>(430.0f, 450.0f, 0.5f),
        440.0f));

    // Expression & MIDI Mapping Matrix parameters
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        ParameterIDs::expressionEnable, "Expression CC Out", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        ParameterIDs::pitchBendEnable, "Pitch Bend Out", false));
    params.push_back(std::make_unique<juce::AudioParameterInt>(
        ParameterIDs::pitchBendRange, "Pitch Bend Range", 2, 48, 12));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        ParameterIDs::cc1Enable, "CC1 Volume Enable", true));
    params.push_back(std::make_unique<juce::AudioParameterInt>(
        ParameterIDs::cc1Number, "CC1 Volume Number", 1, 127, 1));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        ParameterIDs::cc2Enable, "CC2 Vowel Enable", true));
    params.push_back(std::make_unique<juce::AudioParameterInt>(
        ParameterIDs::cc2Number, "CC2 Vowel Number", 1, 127, 2));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        ParameterIDs::cc3Enable, "CC3 Brightness Enable", true));
    params.push_back(std::make_unique<juce::AudioParameterInt>(
        ParameterIDs::cc3Number, "CC3 Brightness Number", 1, 127, 3));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        ParameterIDs::cc4Enable, "CC4 Mod Enable", true));
    params.push_back(std::make_unique<juce::AudioParameterInt>(
        ParameterIDs::cc4Number, "CC4 Mod Number", 1, 127, 4));

    // Source mode: 0 = Voice, 1 = Instrument (Mono), 2 = Poly / Chords
    params.push_back(std::make_unique<juce::AudioParameterInt>(
        ParameterIDs::sourceMode, "Source Mode", 0, 2, 0));

    // Live transcription engine: default to DSP so opening a session never
    // starts a heavyweight ONNX worker; Basic Pitch remains an opt-in mode.
    params.push_back(std::make_unique<juce::AudioParameterInt>(
        ParameterIDs::engineMode, "Live Engine", 0, 1, 0));

    // Offline model used for dropped audio files: 0 = Auto, 1 = Basic Pitch,
    // 2 = Piano, 3 = Guitar, 4 = Demucs stem separation + Basic Pitch
    params.push_back(std::make_unique<juce::AudioParameterInt>(
        ParameterIDs::offlineModel, "Offline Model", 0, 5, 5));

    // Ghost Cleanup: 0% (raw detail, keep ghost notes) to 100% (ultra clean MIDI)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        ParameterIDs::ghostCleanup,
        "Ghost Cleanup",
        juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f),
        50.0f));

    // IntelliBend: anchor pitch bend to center when settled within +/-35 cents
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        ParameterIDs::intelliBend,
        "IntelliBend",
        true));

    // MIDI Out Mute/Enable toggle
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        ParameterIDs::midiOutEnable,
        "MIDI Out Enable",
        true));

    // Velocity Sensitivity Switch (ON = dynamic vocal velocity, OFF = fixedVelocity)
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        ParameterIDs::velocityEnable,
        "Velocity Sensitivity Enable",
        true));

    params.push_back(std::make_unique<juce::AudioParameterInt>(
        ParameterIDs::fixedVelocity,
        "Fixed Velocity",
        1, 127, 100));

    // Smart same-octave-zone chord inversion (Voice Leading)
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        ParameterIDs::chordVoiceLead,
        "Chord Voice Lead",
        true));

    // Built-in 4-voice Preview Synth toggle
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        ParameterIDs::previewAudio,
        "Preview Audio",
        false));

    return { params.begin(), params.end() };
}

} // namespace Melodify
