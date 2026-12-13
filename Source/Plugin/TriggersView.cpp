#include "TriggersView.h"
#include "MelodifyTheme.h"

namespace Melodify
{

namespace
{
constexpr const char* kSlotNames[TransientDetector::kNumSlots] = {
    "Kick", "Snare", "Closed Hat", "Open Hat", "Clap", "Rim", "Tom", "Crash"
};
} // namespace

TriggersView::TriggersView(MelodifyAudioProcessor& p, const MelodifyLookAndFeel& lnf)
    : processor(p), lookAndFeel(lnf)
{
    trainButton.setClickingTogglesState(true);
    trainButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    trainButton.setTooltip("Record up to 12 vocal percussion / beatbox takes for the selected pad.");
    trainButton.onClick = [this]
    {
        if (trainButton.getToggleState())
        {
            processor.startTriggerTraining(selectedSlot);
            trainButton.setButtonText("Listening (Stop)");
        }
        else
        {
            processor.stopTriggerTraining();
            trainButton.setButtonText("Record Takes");
        }
        repaint();
    };
    addAndMakeVisible(trainButton);

    clearButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    clearButton.setTooltip("Clear all recorded takes for the selected trigger slot.");
    clearButton.onClick = [this]
    {
        processor.stopTriggerTraining();
        trainButton.setToggleState(false, juce::dontSendNotification);
        trainButton.setButtonText("Record Takes");
        processor.clearTriggerSlot(selectedSlot);
        repaint();
    };
    addAndMakeVisible(clearButton);

    previewPadButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    previewPadButton.setTooltip("Emit a test MIDI hit for this pad on Channel 10.");
    previewPadButton.onClick = [this]
    {
        processor.previewTriggerPad(selectedSlot);
        padFlash[static_cast<size_t>(selectedSlot)] = 1.0f;
        repaint();
    };
    addAndMakeVisible(previewPadButton);

    velSensButton.setClickingTogglesState(true);
    velSensButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    velSensButton.setTooltip("Toggle dynamic velocity vs fixed 110 velocity for this trigger.");
    velSensButton.onClick = [this]
    {
        processor.setTriggerVelSensitive(selectedSlot, velSensButton.getToggleState());
    };
    addAndMakeVisible(velSensButton);

    for (int n = 24; n <= 72; ++n)
        midiNoteBox.addItem(Ui::noteName(n) + " (" + juce::String(n) + ")", n);
    midiNoteBox.setTooltip("Output MIDI note number (Channel 10) for this trigger.");
    midiNoteBox.onChange = [this]
    {
        const int n = midiNoteBox.getSelectedId();
        if (n >= 24)
            processor.setTriggerMidiNote(selectedSlot, n);
    };
    addAndMakeVisible(midiNoteBox);

    sensSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    sensSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    sensSlider.setRange(0.0, 100.0, 1.0);
    sensSlider.setValue(static_cast<double>(processor.getTriggerSensitivity() * 100.0f),
                        juce::dontSendNotification);
    sensSlider.setTooltip("Transient Sensitivity: Higher picks up softer beatbox sounds.");
    sensSlider.onValueChange = [this]
    {
        processor.setTriggerSensitivity(static_cast<float>(sensSlider.getValue()) / 100.0f);
    };
    addAndMakeVisible(sensSlider);

    syncSlotControls();
}

void TriggersView::selectSlot(int idx)
{
    selectedSlot = juce::jlimit(0, TransientDetector::kNumSlots - 1, idx);
    if (processor.getTrainingSlot() >= 0 && processor.getTrainingSlot() != selectedSlot)
    {
        processor.stopTriggerTraining();
        trainButton.setToggleState(false, juce::dontSendNotification);
        trainButton.setButtonText("Record Takes");
    }
    syncSlotControls();
    repaint();
}

void TriggersView::syncSlotControls()
{
    const int note = processor.getTriggerMidiNote(selectedSlot);
    if (note >= 24 && note <= 72)
        midiNoteBox.setSelectedId(note, juce::dontSendNotification);
    velSensButton.setToggleState(processor.isTriggerVelSensitive(selectedSlot), juce::dontSendNotification);
}

void TriggersView::refreshLive()
{
    const int hitSlot = processor.consumeLastTriggeredSlot();
    if (hitSlot >= 0 && hitSlot < TransientDetector::kNumSlots)
        padFlash[static_cast<size_t>(hitSlot)] = 1.0f;

    bool anyFlash = false;
    for (float& f : padFlash)
    {
        if (f > 0.0f)
        {
            f = juce::jmax(0.0f, f - 0.10f);
            anyFlash = true;
        }
    }
    if (hitSlot >= 0 || anyFlash || processor.getTrainingSlot() >= 0)
        repaint();
}

void TriggersView::mouseDown(const juce::MouseEvent& e)
{
    for (int i = 0; i < TransientDetector::kNumSlots; ++i)
    {
        if (padBounds[static_cast<size_t>(i)].contains(e.getPosition()))
        {
            selectSlot(i);
            processor.previewTriggerPad(i);
            padFlash[static_cast<size_t>(i)] = 1.0f;
            return;
        }
    }
}

void TriggersView::resized()
{
    auto deck = getLocalBounds().reduced(14);
    const int gap = 12;
    const int leftW = juce::roundToInt(deck.getWidth() * 0.54f);
    leftPanelBounds = deck.removeFromLeft(leftW);
    deck.removeFromLeft(gap);
    rightPanelBounds = deck;

    auto grid = leftPanelBounds.reduced(16, 15).withTrimmedTop(30);
    const int cols = 4;
    const int rows = 2;
    const int padGap = 8;
    const int padW = (grid.getWidth() - padGap * (cols - 1)) / cols;
    const int padH = (grid.getHeight() - padGap * (rows - 1)) / rows;

    for (int i = 0; i < TransientDetector::kNumSlots; ++i)
    {
        const int col = i % cols;
        const int row = i / cols;
        padBounds[static_cast<size_t>(i)] = juce::Rectangle<int>(
            grid.getX() + col * (padW + padGap),
            grid.getY() + row * (padH + padGap),
            padW, padH);
    }

    auto right = rightPanelBounds.reduced(16, 15).withTrimmedTop(32);
    auto row1 = right.removeFromTop(28);
    trainButton.setBounds(row1.removeFromLeft(150));
    row1.removeFromLeft(8);
    clearButton.setBounds(row1.removeFromLeft(96));
    row1.removeFromLeft(8);
    previewPadButton.setBounds(row1);

    right.removeFromTop(18);
    midiNoteBox.setBounds(right.removeFromTop(28));

    right.removeFromTop(12);
    velSensButton.setBounds(right.removeFromTop(28));

    right.removeFromTop(28);
    sensSlider.setBounds(right.removeFromTop(22));
}

void TriggersView::paint(juce::Graphics& g)
{
    const auto& pal = lookAndFeel.getPalette();

    Ui::drawPanel(g, leftPanelBounds, pal.panel, pal.hairline);
    Ui::drawPanelHeader(g, leftPanelBounds.reduced(16, 15), "Percussion Pads", pal.green, "CH 10", false, pal);

    for (int i = 0; i < TransientDetector::kNumSlots; ++i)
    {
        const auto& r = padBounds[static_cast<size_t>(i)];
        const bool sel = (i == selectedSlot);
        const int takes = processor.getTriggerTakeCount(i);
        const float flash = padFlash[static_cast<size_t>(i)];

        const auto fill = flash > 0.1f
            ? pal.panelHigh.interpolatedWith(pal.accent, flash * 0.65f)
            : (sel ? pal.panelHigh : pal.panelLow);
        const auto border = sel ? pal.accentBright : (takes > 0 ? pal.green : pal.hairline);
        Ui::drawPanel(g, r, fill, border, 8.0f);

        auto inner = r.reduced(8, 8);
        Ui::drawLed(g, static_cast<float>(inner.getRight() - 4),
                    static_cast<float>(inner.getY() + 6), takes > 0 || flash > 0.1f, pal, 3.5f);

        Ui::drawText(g, kSlotNames[i], inner.removeFromTop(18),
                     juce::Justification::centredLeft, Ui::sansFont(12.0f, juce::Font::bold), pal.text);
        Ui::drawText(g, Ui::noteName(processor.getTriggerMidiNote(i)), inner.removeFromTop(16),
                     juce::Justification::centredLeft, Ui::monoFont(10.5f), pal.accentBright);
        Ui::drawText(g, juce::String(takes) + "/12 takes", inner.removeFromBottom(14),
                     juce::Justification::centredLeft, Ui::monoFont(9.0f), pal.textDim);
    }

    Ui::drawPanel(g, rightPanelBounds, pal.panel, pal.hairline);
    const juce::String trainerTitle = juce::String("Train: ") + kSlotNames[selectedSlot];
    Ui::drawPanelHeader(g, rightPanelBounds.reduced(16, 15), trainerTitle, pal.accent,
                        processor.getTrainingSlot() == selectedSlot ? "TRAINING" : "READY",
                        processor.getTrainingSlot() == selectedSlot, pal);

    auto right = rightPanelBounds.reduced(16, 15).withTrimmedTop(32);
    right.removeFromTop(34);
    Ui::drawText(g, "OUTPUT MIDI NOTE (CH 10)", {right.getX(), right.getY(), right.getWidth(), 12},
                 juce::Justification::centredLeft, Ui::tracked(Ui::monoFont(8.5f), 0.12f), pal.outline);

    const int sensY = sensSlider.getY() - 14;
    Ui::drawText(g, "TRANSIENT SENSITIVITY", {right.getX(), sensY, right.getWidth(), 12},
                 juce::Justification::centredLeft, Ui::tracked(Ui::monoFont(8.5f), 0.12f), pal.outline);
    Ui::drawText(g, juce::String(juce::roundToInt(sensSlider.getValue())) + "%",
                 {right.getX(), sensY, right.getWidth(), 12},
                 juce::Justification::centredRight, Ui::monoFont(10.0f), pal.text);

    // 12-take progress dots
    const auto dotsBox = juce::Rectangle<int>(right.getX(), sensSlider.getBottom() + 20, right.getWidth(), 44);
    Ui::drawPanel(g, dotsBox, pal.well, pal.hairline, 8.0f);
    const int takes = processor.getTriggerTakeCount(selectedSlot);
    const float dotSpacing = static_cast<float>(dotsBox.getWidth() - 24) / 12.0f;
    for (int t = 0; t < TriggerSlot::kMaxTakes; ++t)
    {
        const float cx = static_cast<float>(dotsBox.getX() + 12) + (static_cast<float>(t) + 0.5f) * dotSpacing;
        const float cy = static_cast<float>(dotsBox.getCentreY());
        Ui::drawLed(g, cx, cy, t < takes, pal, 4.5f, pal.oledAccent);
    }
}

} // namespace Melodify
