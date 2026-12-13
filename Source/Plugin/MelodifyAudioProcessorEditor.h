#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>
#include "MelodifyAudioProcessor.h"
#include "MelodifyLookAndFeel.h"
#include "PlayView.h"

namespace Melodify
{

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
    class ShellRoot;

    void timerCallback() override;
    void applySkin(SkinId skin);
    void applyUiScale(float scale);

    MelodifyAudioProcessor& processor;
    MelodifyLookAndFeel lookAndFeel;
    std::unique_ptr<ShellRoot> shellRoot;

    LiveTelemetry live;
    uint64_t lastTakeBlockCounter = 0;
    int stalledTakeTicks = 0;
    float uiScale = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MelodifyAudioProcessorEditor)
};

} // namespace Melodify
