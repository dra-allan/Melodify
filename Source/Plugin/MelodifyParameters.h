#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace Melodify
{

struct ParameterIDs
{
    static constexpr auto minFrequency        = "minFrequency";
    static constexpr auto maxFrequency        = "maxFrequency";
    static constexpr auto confidenceThreshold = "confidenceThreshold";
    static constexpr auto sensitivity         = "sensitivity";
    static constexpr auto noteOnThresholdMs   = "noteOnThresholdMs";
    static constexpr auto noteOffThresholdMs  = "noteOffThresholdMs";
    static constexpr auto minNoteDurationMs   = "minNoteDurationMs";
    static constexpr auto velocitySensitivity = "velocitySensitivity";
    static constexpr auto midiChannel         = "midiChannel";
    static constexpr auto transpose           = "transpose";
    static constexpr auto inputGainDb         = "inputGainDb";
};

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

} // namespace Melodify
