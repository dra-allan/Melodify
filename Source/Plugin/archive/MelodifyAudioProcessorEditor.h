#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>
#include "MelodifyAudioProcessor.h"
#include "MelodifyLookAndFeel.h"

namespace Melodify
{

/**
 * @brief Melodify Play screen, rebuilt natively from the Stitch design system.
 *
 * Slice 1: the Play shell. It only exposes live data the engine already
 * produces (current note, Hz, cents, confidence, input level, MIDI activity)
 * and read-only values of existing parameters. Controls are added one slice at
 * a time, each wired end to end, so nothing dead is ever shown.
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

    // Slice 2: the Sensitivity knob (YIN periodicity gate). Real control, wired
    // to the "sensitivity" parameter through a SliderAttachment.
    juce::Slider sensitivityKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sensitivityAttachment;

    // Slice 3: the Gate slider — the confidence meter bar itself.
    juce::Slider gateSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> gateAttachment;

    // Slice 4: MIDI transpose (octaves).
    juce::Slider transposeSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> transposeAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MelodifyAudioProcessorEditor)
};

} // namespace Melodify
