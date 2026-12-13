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
    static constexpr auto scaleLock           = "scaleLock";
    static constexpr auto scaleRoot           = "scaleRoot";
    static constexpr auto scaleType           = "scaleType";
    static constexpr auto chordEnable         = "chordEnable";
    static constexpr auto chordMode           = "chordMode";
    static constexpr auto scaleStickiness     = "scaleStickiness";
    static constexpr auto referenceTuningHz   = "referenceTuningHz";
    static constexpr auto expressionEnable    = "expressionEnable";
    static constexpr auto pitchBendEnable     = "pitchBendEnable";
    static constexpr auto pitchBendRange      = "pitchBendRange";
    static constexpr auto cc1Enable           = "cc1Enable";
    static constexpr auto cc1Number           = "cc1Number";
    static constexpr auto cc2Enable           = "cc2Enable";
    static constexpr auto cc2Number           = "cc2Number";
    static constexpr auto cc3Enable           = "cc3Enable";
    static constexpr auto cc3Number           = "cc3Number";
    static constexpr auto cc4Enable           = "cc4Enable";
    static constexpr auto cc4Number           = "cc4Number";
    static constexpr auto sourceMode          = "sourceMode";
    static constexpr auto engineMode          = "engineMode";
    static constexpr auto offlineModel        = "offlineModel";
    static constexpr auto ghostCleanup        = "ghostCleanup";
    static constexpr auto intelliBend         = "intelliBend";
    static constexpr auto midiOutEnable       = "midiOutEnable";
    static constexpr auto velocityEnable      = "velocityEnable";
    static constexpr auto fixedVelocity       = "fixedVelocity";
    static constexpr auto chordVoiceLead      = "chordVoiceLead";
    static constexpr auto previewAudio        = "previewAudio";
};

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

} // namespace Melodify
