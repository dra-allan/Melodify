#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>
#include "MelodifyAudioProcessor.h"
#include "MelodifyLookAndFeel.h"

namespace Melodify
{

struct LiveTelemetry
{
    int note = -1;
    int lastNote = -1;
    int lastVelocity = 0;
    int noteOnCount = 0;
    int noteOffCount = 0;
    int channel = 1;
    int windowSize = 0;
    int hopSize = 0;
    double sampleRate = 0.0;
    float confidence = 0.0f;
    float rms = 0.0f;
    float frequency = 0.0f;
    float cents = 0.0f;
    float midiPulse = 0.0f;

    float expAmplitude = 0.0f;
    float expWarmth = 0.5f;
    float expBrightness = 0.0f;
    float expVibrato = 0.0f;

    std::array<int, 4> chordNotes { -1, -1, -1, -1 };
    int chordCount = 0;
};

/**
 * @brief Native Play screen deck: Input | Pitch & Key | Output & Expression.
 * Supports drag-and-drop of WAV/AIFF/MP3/FLAC files for instant Key detection & MIDI export.
 */
class PlayView final : public juce::Component,
                       public juce::FileDragAndDropTarget
{
public:
    PlayView(MelodifyAudioProcessor& processor, const MelodifyLookAndFeel& lookAndFeel);
    ~PlayView() override;

    void setTelemetry(const LiveTelemetry& telemetry);
    void paint(juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray&, int, int) override { fileDragOver = true; repaint(); }
    void fileDragExit(const juce::StringArray&) override { fileDragOver = false; repaint(); }
    void filesDropped(const juce::StringArray& files, int, int) override;

private:
    float parameterValue(const char* id, float fallback) const;
    juce::Rectangle<int> sensitivityKnobBounds() const;
    void openAudioFileChooser();

    MelodifyAudioProcessor& processor;
    const MelodifyLookAndFeel& lookAndFeel;
    LiveTelemetry live;
    bool fileDragOver = false;

    juce::ComboBox sourceBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> sourceAttachment;
    juce::ComboBox offlineEngineBox;
    juce::TextButton loadAudioButton { "Load Audio" };

    juce::Slider sensitivityKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sensitivityAttachment;

    juce::Slider gateSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> gateAttachment;

    juce::Slider transposeSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> transposeAttachment;

    juce::Slider gainSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> gainAttachment;

    juce::Slider ghostCleanupSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> ghostCleanupAttachment;

    // Compact Harmony & Auto-Key controls in the Play center hero
    juce::TextButton applyKeyButton { "Detecting Key..." };
    juce::TextButton resetKeyButton { "x" };
    juce::TextButton scaleLockButton { "Lock" };
    juce::ComboBox keyBox;
    juce::ComboBox scaleBox;
    juce::TextButton chordsButton { "Chords" };
    juce::ComboBox chordModeBox;
    juce::TextButton voiceLeadButton { "Invert" };

    juce::TextButton velSensButton { "Vel Sens" };
    juce::Slider fixedVelSlider;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> scaleLockAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> keyAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> scaleAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> chordsAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> chordModeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> voiceLeadAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> velSensAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> fixedVelAttachment;

    std::unique_ptr<juce::FileChooser> fileChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PlayView)
};

} // namespace Melodify
