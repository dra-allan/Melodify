#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>
#include "MelodifyAudioProcessor.h"
#include "MelodifyLookAndFeel.h"
#include "PlayView.h"

namespace Melodify
{

/**
 * @brief Settings & 3-Step Voice Calibration Wizard view (Stitch CalibrationWizard).
 *
 * Left column exposes hardware skin selection and all engine timing/range/MIDI
 * parameters from APVTS. Right column implements the 3-step Calibration Wizard:
 * Gain Stage -> Pitch Range -> Noise Floor.
 */
class SettingsView final : public juce::Component
{
public:
    SettingsView(MelodifyAudioProcessor& processor,
                 const MelodifyLookAndFeel& lookAndFeel,
                 std::function<void(SkinId)> onSkinChanged);
    ~SettingsView() override;

    void setTelemetry(const LiveTelemetry& telemetry);
    void syncSkinSelection(SkinId skin);

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    enum class WizardStep { GainStage = 1, PitchRange = 2, NoiseFloor = 3 };

    void setStep(WizardStep step);
    void updateWizardFromTelemetry();
    void autoTrimGain();
    void applyCapturedPitchRange();
    void startNoiseFloorMeasurement();
    void applyNoiseFloorGate();

    float parameterValue(const char* id, float fallback) const;
    void setParameterValue(const char* id, float plainValue);

    MelodifyAudioProcessor& processor;
    const MelodifyLookAndFeel& lookAndFeel;
    std::function<void(SkinId)> onSkinChangedCallback;
    LiveTelemetry live;

    // --- Left column controls ---
    juce::ComboBox skinBox;
    juce::ComboBox liveEngineBox;
    juce::ComboBox offlineModelBox;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> liveEngineAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> offlineModelAttachment;

    juce::Slider minFreqSlider;
    juce::Slider maxFreqSlider;
    juce::Slider midiChannelSlider;
    juce::Slider noteOnSlider;
    juce::Slider noteOffSlider;
    juce::Slider minLenSlider;
    juce::Slider velocitySensSlider;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> minFreqAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> maxFreqAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> midiChannelAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> noteOnAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> noteOffAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> minLenAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> velocitySensAttachment;

    // --- Right column: Calibration Wizard ---
    WizardStep currentStep = WizardStep::GainStage;
    juce::TextButton step1Button { "1  Gain Stage" };
    juce::TextButton step2Button { "2  Pitch Range" };
    juce::TextButton step3Button { "3  Noise Floor" };

    // Step 1 controls
    juce::TextButton autoTrimButton { "Auto-Trim Gain" };

    // Step 2 controls
    bool rangeCaptureActive = true;
    float capturedMinHz = 0.0f;
    float capturedMaxHz = 0.0f;
    int capturedMinNote = -1;
    int capturedMaxNote = -1;
    juce::TextButton rangeCaptureToggle { "Capturing..." };
    juce::TextButton rangeResetButton { "Reset" };
    juce::TextButton rangeApplyButton { "Apply Range" };

    // Step 3 controls
    bool measuringNoise = false;
    int noiseTicksCollected = 0;
    static constexpr int kNoiseMeasureTicks = 90; // ~1.5s at 60 Hz
    float peakNoiseRms = 0.0f;
    float peakNoiseConfidence = 0.0f;
    bool noiseMeasured = false;
    juce::TextButton noiseMeasureButton { "Measure Room (1.5s)" };

    // Wizard footer
    juce::TextButton backButton { "Back" };
    juce::TextButton nextButton { "Next: Pitch Range" };
    juce::String wizardStatusText;

    // Cached layout areas for painting
    juce::Rectangle<int> leftPanelBounds;
    juce::Rectangle<int> rightPanelBounds;
    juce::Rectangle<int> leftContentBounds;
    juce::Rectangle<int> rightContentBounds;
    juce::Rectangle<int> wizardWellBounds;
    juce::Rectangle<int> midiStatusBounds;
    juce::Rectangle<int> neuralStatusBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SettingsView)
};

} // namespace Melodify
