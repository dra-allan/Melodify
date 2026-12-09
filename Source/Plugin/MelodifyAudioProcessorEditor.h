#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>
#include "MelodifyAudioProcessor.h"
#include "MelodifyLookAndFeel.h"

namespace Melodify
{

class TakeRecordButton;
class TakeDragChip;

/**
 * @brief Melodify Play screen, rebuilt natively from the Stitch design system.
 *
 * The Play screen presents live pitch/input/MIDI telemetry alongside the
 * existing YIN sensitivity, confidence-gate and semitone-transpose controls.
 * All visible controls are connected to the processor's APVTS parameters.
 */
class MelodifyAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                           private juce::Timer
{
public:
    explicit MelodifyAudioProcessorEditor(MelodifyAudioProcessor&);
    ~MelodifyAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    /// Read the processor's atomics and repaint. Also used by the offscreen
    /// snapshot tool so a screenshot needs no message loop.
    void refreshState();

private:
    void timerCallback() override;

    MelodifyAudioProcessor& processor;
    MelodifyLookAndFeel lookAndFeel;

    // --- live snapshot (message thread only) ---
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

    float parameterValue(const char* id, float fallback) const;

    juce::Rectangle<int> sensitivityKnobBounds() const;

    uint64_t lastTakeBlockCounter = 0;
    int stalledTakeTicks = 0;

    // YIN CMNDF threshold control, connected through a SliderAttachment.
    juce::Slider sensitivityKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sensitivityAttachment;

    // Confidence threshold slider, rendered as a marker on the confidence meter.
    juce::Slider gateSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> gateAttachment;

    // MIDI transpose in semitones (-24 to +24).
    juce::Slider transposeSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> transposeAttachment;

    // Pre-detector input gain in dB. Independent of the confidence gate.
    juce::Slider gainSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> gainAttachment;

    // Record-take controls: a compact REC/STOP button and an external-drag
    // source, both in the header beside the listening pill.
    std::unique_ptr<TakeRecordButton> takeRecordButton;
    std::unique_ptr<TakeDragChip> takeDragChip;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MelodifyAudioProcessorEditor)
};

} // namespace Melodify
