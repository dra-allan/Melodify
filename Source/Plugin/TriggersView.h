#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include "MelodifyAudioProcessor.h"
#include "MelodifyLookAndFeel.h"

namespace Melodify
{

/**
 * @brief Phase F Triggers & Percussion tab:
 *        8 trainable beatbox/percussion slots (up to 12 takes each),
 *        per-slot MIDI note & velocity sensitivity, and live pad flash.
 */
class TriggersView final : public juce::Component
{
public:
    TriggersView(MelodifyAudioProcessor& processor, const MelodifyLookAndFeel& lookAndFeel);
    ~TriggersView() override = default;

    void refreshLive();
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;

private:
    void selectSlot(int idx);
    void syncSlotControls();

    MelodifyAudioProcessor& processor;
    const MelodifyLookAndFeel& lookAndFeel;

    int selectedSlot = 0;
    std::array<float, TransientDetector::kNumSlots> padFlash {};
    std::array<juce::Rectangle<int>, TransientDetector::kNumSlots> padBounds {};

    juce::Rectangle<int> leftPanelBounds;
    juce::Rectangle<int> rightPanelBounds;

    juce::TextButton trainButton { "Record Takes" };
    juce::TextButton clearButton { "Clear Takes" };
    juce::TextButton previewPadButton { "Test Hit" };
    juce::TextButton velSensButton { "Velocity Sensitive" };
    juce::ComboBox midiNoteBox;
    juce::Slider sensSlider;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TriggersView)
};

} // namespace Melodify
