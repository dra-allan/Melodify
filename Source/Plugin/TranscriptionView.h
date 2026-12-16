#pragma once

#include "MelodifyAudioProcessor.h"
#include "MelodifyLookAndFeel.h"

namespace Melodify
{
class TranscriptionView final : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    TranscriptionView(MelodifyAudioProcessor&, const MelodifyLookAndFeel&);
    ~TranscriptionView() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    bool isInterestedInFileDrag(const juce::StringArray&) override;
    void filesDropped(const juce::StringArray&, int, int) override;
private:
    void timerCallback() override;
    void loadAudio();
    void refreshNotes();
    void selectNote();
    void commitNote();
    void pushUndo();
    void undo();
    void quantize();
    void applyDynamicsMode();
    juce::Rectangle<int> rollArea;
    double visibleSeconds() const;
    int hitNote(juce::Point<int>) const;
    MelodifyAudioProcessor& processor;
    const MelodifyLookAndFeel& lnf;
    juce::Label title, detail, status, noteLabel, keySuggestion;
    juce::Label pitchLabel, startLabel, lengthLabel, velocityLabel;
    juce::TextButton loadButton { "Load Audio" }, analyzeButton { "Transcribe" }, exportButton { "Export MIDI" }, dragMidiButton { "Drag MIDI to DAW" }, stemsButton { "Show Stems" }, undoButton { "Undo" }, quantizeButton { "Quantize" }, applyKeyButton { "Use detected key" };
    juce::ComboBox engineBox, noteBox, gridBox, strengthBox;
    juce::ToggleButton dynamicsButton { "Keep sung dynamics" }, scaleButton { "Correct to scale" };
    juce::Slider pitchSlider, startSlider, lengthSlider, velocitySlider;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::File processorAudio;
    std::vector<MelodifyAudioProcessor::EditableTakeNote> notes;
    std::vector<MelodifyAudioProcessor::EditableTakeNote> undoNotes;
    std::vector<int> capturedVelocities;
    int selectedNote = -1;
    int dragMode = 0; // 1 move, 2 resize
    int dragNote = -1;
    juce::Point<int> dragStart;
    MelodifyAudioProcessor::EditableTakeNote dragOriginal;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TranscriptionView)
};
}
