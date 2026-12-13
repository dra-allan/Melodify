#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <memory>
#include "Harmony/ScaleEngine.h"
#include "MelodifyAudioProcessor.h"
#include "MelodifyLookAndFeel.h"
#include "PlayView.h"

namespace Melodify
{

/**
 * @brief Scale & Key Manager tab (Stitch ScaleTuningManager).
 *
 * Left column: interactive 12-note chromatic Scale Wheel + Sing-in-Notes + Reset.
 * Right column: Scale Lock, Key/Scale/Chord Voicing selectors, Stickiness & A4
 * Reference Tuning sliders, and clickable Suggested Scales table.
 */
class ScaleKeyView final : public juce::Component
{
public:
    ScaleKeyView(MelodifyAudioProcessor& processor, const MelodifyLookAndFeel& lookAndFeel);
    ~ScaleKeyView() override;

    void setTelemetry(const LiveTelemetry& telemetry);
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;

private:
    float parameterValue(const char* id, float fallback) const;
    void setIntParameter(const char* id, int plainValue);
    int hitTestWheelWedge(juce::Point<float> pos) const;
    int hitTestSuggestedRow(juce::Point<int> pos) const;

    MelodifyAudioProcessor& processor;
    const MelodifyLookAndFeel& lookAndFeel;
    LiveTelemetry live;

    // Left controls
    bool singInActive = false;
    juce::TextButton singInButton { "Sing in Notes" };
    juce::TextButton resetButton  { "Reset" };

    // Right controls
    juce::TextButton scaleLockButton { "Scale Lock" };
    juce::ComboBox keyBox;
    juce::ComboBox scaleBox;
    juce::TextButton chordsButton { "Chords" };
    juce::ComboBox chordModeBox;

    juce::Slider stickinessSlider;
    juce::Slider tuningSlider;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> scaleLockAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> keyAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> scaleAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> chordsAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> chordModeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> stickinessAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> tuningAttachment;

    std::array<ScaleMatch, 4> suggested {};

    // Cached layout geometry
    juce::Rectangle<int> leftPanelBounds;
    juce::Rectangle<int> rightPanelBounds;
    juce::Rectangle<int> leftContentBounds;
    juce::Rectangle<int> rightContentBounds;
    juce::Rectangle<float> wheelBounds;
    juce::Rectangle<int> slidersWellBounds;
    std::array<juce::Rectangle<int>, 4> suggestedRowBounds {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ScaleKeyView)
};

} // namespace Melodify
