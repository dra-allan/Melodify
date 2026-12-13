#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <memory>
#include "MelodifyAudioProcessor.h"
#include "MelodifyLookAndFeel.h"
#include "PlayView.h"

namespace Melodify
{

/**
 * @brief MIDI Mapping Matrix tab (Stitch MidiMappingMatrix).
 *
 * Left column: MIDI channel, Pitch Bend enable/range, Expression CC master switch,
 * and live MIDI activity monitor.
 * Right column: 2x2 CC1-CC4 live expression dials (Volume, Vowel, Brightness, Mod)
 * with per-slot enable toggles and CC number assignment.
 */
class MidiMatrixView final : public juce::Component
{
public:
    MidiMatrixView(MelodifyAudioProcessor& processor, const MelodifyLookAndFeel& lookAndFeel);
    ~MidiMatrixView() override;

    void setTelemetry(const LiveTelemetry& telemetry);
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    float parameterValue(const char* id, float fallback) const;

    MelodifyAudioProcessor& processor;
    const MelodifyLookAndFeel& lookAndFeel;
    LiveTelemetry live;

    // Left column controls
    juce::Slider channelSlider;
    juce::TextButton pitchBendToggle { "Pitch Bend" };
    juce::Slider pitchBendRangeSlider;
    juce::TextButton expressionToggle { "Expression CC Out" };

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> channelAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> pitchBendAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> pitchBendRangeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> expressionAttachment;

    // Right column: 4 CC slots
    struct CcSlotControls
    {
        const char* title = "";
        const char* enableParam = "";
        const char* numParam = "";
        juce::TextButton enableBtn { "Active" };
        juce::Slider ccNumSlider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> enableAttachment;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> ccNumAttachment;
        juce::Rectangle<int> cardBounds;
    };
    std::array<CcSlotControls, 4> slots {};

    // Cached layout geometry
    juce::Rectangle<int> leftPanelBounds;
    juce::Rectangle<int> rightPanelBounds;
    juce::Rectangle<int> leftContentBounds;
    juce::Rectangle<int> rightContentBounds;
    juce::Rectangle<int> pbWellBounds;
    juce::Rectangle<int> activityBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MidiMatrixView)
};

} // namespace Melodify
