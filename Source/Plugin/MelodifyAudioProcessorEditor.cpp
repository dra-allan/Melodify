#include "MelodifyAudioProcessorEditor.h"

#include <algorithm>
#include <cmath>

namespace Melodify
{

namespace
{
// ---------------------------------------------------------------- palette --
const juce::Colour kBg             (0xFF0E0F12);
const juce::Colour kChassisTop     (0xFF2A2C32);
const juce::Colour kChassisBottom  (0xFF1D1F24);
const juce::Colour kHeader         (0xFF24262B);
const juce::Colour kTabStrip       (0xFF1A1C21);
const juce::Colour kFooter         (0xFF1E2025);
const juce::Colour kPanel          (0xFF1D1E23);
const juce::Colour kWell           (0xFF111216);
const juce::Colour kControl        (0xFF2E3138);
const juce::Colour kHairline       (0xFF34373F);
const juce::Colour kHairlineSoft   (0xFF2A2D34);
const juce::Colour kText           (0xFFEAECEF);
const juce::Colour kTextDim        (0xFFB9BFC9);
const juce::Colour kOutline        (0xFF8A8F99);
const juce::Colour kLav            (0xFFA78BFA);
const juce::Colour kLavBright      (0xFFCEBDFF);
const juce::Colour kLavDeep        (0xFF674BB5);
const juce::Colour kGreen          (0xFF22C55E);
const juce::Colour kOff            (0xFF4A4E57);

// ------------------------------------------------------------------ fonts --
juce::Font displayFont(float height)
{
    return juce::Font(juce::FontOptions("Avenir Next", height, juce::Font::bold));
}

juce::Font sansFont(float height, int style = juce::Font::plain)
{
    return juce::Font(juce::FontOptions("Helvetica Neue", height, style));
}

juce::Font monoFont(float height, int style = juce::Font::plain)
{
    return juce::Font(juce::FontOptions("Menlo", height, style));
}

juce::String infin() { return juce::String::fromUTF8("\xe2\x88\x9e"); }
juce::String dash()  { return juce::String::fromUTF8("\xe2\x80\x94"); }

juce::String noteName(int midiNote)
{
    static const char* names[] = {"C", "C#", "D", "D#", "E", "F",
                                  "F#", "G", "G#", "A", "A#", "B"};
    if (midiNote < 0 || midiNote > 127)
        return dash();
    return juce::String(names[midiNote % 12]) + juce::String(midiNote / 12 - 1);
}

// ---------------------------------------------------------------- drawing --
void drawText(juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area,
              juce::Justification justification, const juce::Font& font, juce::Colour colour)
{
    g.setFont(font);
    g.setColour(colour);
    g.drawText(text, area, justification, false);
}

juce::Font tracked(const juce::Font& font, float kerning) { return font.withExtraKerningFactor(kerning); }

void hairline(juce::Graphics& g, int x1, int x2, int y, juce::Colour colour = kHairline)
{
    g.setColour(colour);
    g.drawLine(static_cast<float>(x1), static_cast<float>(y),
               static_cast<float>(x2), static_cast<float>(y), 1.0f);
}

void drawPanel(juce::Graphics& g, juce::Rectangle<int> r, juce::Colour fill, juce::Colour border)
{
    g.setColour(fill);
    g.fillRoundedRectangle(r.toFloat(), 10.0f);
    g.setColour(border);
    g.drawRoundedRectangle(r.toFloat(), 10.0f, 1.0f);
    g.setColour(juce::Colours::white.withAlpha(0.035f));
    g.drawLine(static_cast<float>(r.getX() + 12), static_cast<float>(r.getY()) + 0.5f,
               static_cast<float>(r.getRight() - 12), static_cast<float>(r.getY()) + 0.5f, 1.0f);
}

void drawPanelHeader(juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title,
                     juce::Colour dotColour, const juce::String& badge, bool badgeLed)
{
    const float cy = static_cast<float>(r.getY() + 7);
    g.setColour(dotColour);
    g.fillEllipse(static_cast<float>(r.getX()), cy - 3.0f, 6.0f, 6.0f);

    drawText(g, title, {r.getX() + 12, r.getY(), r.getWidth() - 12, 18},
             juce::Justification::centredLeft, sansFont(13.5f, juce::Font::bold), kText);

    auto badgeArea = juce::Rectangle<int>(r.getRight() - 90, r.getY(), 90, 18);
    if (badge.isNotEmpty())
        drawText(g, badge, badgeArea, juce::Justification::centredRight,
                 tracked(monoFont(8.5f), 0.12f), kOutline);

    if (badgeLed)
    {
        const float lx = static_cast<float>(r.getRight() - 66);
        const bool on = badgeLed;
        if (on)
        {
            g.setColour(kGreen.withAlpha(0.16f));
            g.fillEllipse(lx - 6.0f, cy - 6.0f, 12.0f, 12.0f);
        }
        g.setColour(on ? kGreen : kOff);
        g.fillEllipse(lx - 2.5f, cy - 2.5f, 5.0f, 5.0f);
    }
}

void drawRow(juce::Graphics& g, juce::Rectangle<int> r, const juce::String& caption,
             const juce::String& value)
{
    drawText(g, caption, r, juce::Justification::centredLeft,
             tracked(monoFont(8.5f), 0.12f), kOutline);
    drawText(g, value, r, juce::Justification::centredRight,
             monoFont(11.5f), kText);
}

void drawMeterBar(juce::Graphics& g, juce::Rectangle<int> r, float value)
{
    const auto rf = r.toFloat();
    g.setColour(juce::Colour(0xFF15171B));
    g.fillRoundedRectangle(rf, 4.0f);
    g.setColour(juce::Colour(0xFF2C2F36));
    g.drawRoundedRectangle(rf, 4.0f, 1.0f);

    value = juce::jlimit(0.0f, 1.0f, value);
    if (value > 0.002f)
    {
        auto fillR = rf.withWidth(juce::jmax(3.0f, rf.getWidth() * value));
        juce::ColourGradient grad(kLavDeep, fillR.getX(), fillR.getY(),
                                  kLavBright, fillR.getRight(), fillR.getY(), false);
        g.setGradientFill(grad);
        g.fillRoundedRectangle(fillR, 4.0f);
        g.setColour(juce::Colours::white.withAlpha(0.18f));
        g.drawLine(fillR.getX() + 3.0f, fillR.getY() + 1.0f,
                   fillR.getRight() - 3.0f, fillR.getY() + 1.0f, 1.0f);
    }
}

void drawLed(juce::Graphics& g, float cx, float cy, bool on, float radius = 4.0f)
{
    if (on)
    {
        g.setColour(kGreen.withAlpha(0.18f));
        g.fillEllipse(cx - radius * 1.8f, cy - radius * 1.8f, radius * 3.6f, radius * 3.6f);
    }
    g.setColour(on ? kGreen : kOff);
    g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
    g.setColour(on ? kGreen.brighter(0.45f) : juce::Colour(0xFF5C616B));
    g.drawEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f, 1.0f);
}

void drawBrandMark(juce::Graphics& g, juce::Rectangle<int> r)
{
    g.setColour(kLav);
    g.fillRoundedRectangle(r.toFloat(), 8.0f);

    const float cx = static_cast<float>(r.getCentreX());
    const float cy = static_cast<float>(r.getCentreY());
    const float heights[3] = {9.0f, 15.0f, 11.0f};
    const float w = 3.0f, gap = 3.5f;

    g.setColour(juce::Colour(0xFF240C58));
    for (int i = 0; i < 3; ++i)
    {
        const float x = cx + static_cast<float>(i - 1) * (w + gap) - w * 0.5f;
        g.fillRoundedRectangle(x, cy - heights[i] * 0.5f, w, heights[i], 1.5f);
    }
}

void drawScrew(juce::Graphics& g, float cx, float cy)
{
    g.setColour(juce::Colour(0xFF30333A));
    g.fillEllipse(cx - 3.5f, cy - 3.5f, 7.0f, 7.0f);
    g.setColour(juce::Colour(0xFF5A5F69));
    g.drawEllipse(cx - 3.5f, cy - 3.5f, 7.0f, 7.0f, 1.0f);
    g.setColour(juce::Colour(0xFF1B1D22));
    g.drawLine(cx - 2.0f, cy - 0.5f, cx + 2.0f, cy - 0.5f, 1.0f);
}

juce::String formatCents(float value)
{
    const auto prefix = value >= 0.0f ? juce::String("+") : juce::String();
    return prefix + juce::String(value, 1) + " ct";
}

// Shared deck geometry so paint() and resized() never drift apart.
struct DeckPanels
{
    juce::Rectangle<int> left, centre, right;
};

DeckPanels computeDeckPanels(juce::Rectangle<int> localBounds)
{
    auto area = localBounds.reduced(12).reduced(1);   // chassis + inner bevel
    area.removeFromTop(66);                           // header
    area.removeFromTop(36);                           // tab strip
    area.removeFromBottom(38);                        // footer
    auto deck = area.reduced(14);

    const int gap = 12;
    const int sideWidth = juce::jmax(200, juce::roundToInt(deck.getWidth() * 0.235f));

    DeckPanels panels;
    panels.left = deck.removeFromLeft(sideWidth);
    deck.removeFromLeft(gap);
    panels.right = deck.removeFromRight(sideWidth);
    deck.removeFromRight(gap);
    panels.centre = deck;
    return panels;
}

// Input/output control geometry is shared by paint() and resized(). Keeping
// these offsets in one place prevents child controls from drifting away from
// the rows drawn behind them.
constexpr int kInputRowHeight = 31;
constexpr int kInputGainLabelOffset = 34 + 16 + 34 + 22;
constexpr int kInputRowsTopOffset = kInputGainLabelOffset + 16 + 20 + 6 + 16;
constexpr int kOutputRowsBottomOffset = 249;
constexpr int kSensitivityKnobSize = 84;

struct InputPanelLayout
{
    juce::Rectangle<int> content;
    int gainY = 0;
    int rowsY = 0;
    int transposeY = 0;
    int statusY = 0;
};

InputPanelLayout computeInputPanelLayout(juce::Rectangle<int> localBounds)
{
    InputPanelLayout layout;
    layout.content = computeDeckPanels(localBounds).left.reduced(16, 15);
    layout.gainY = layout.content.getY() + kInputGainLabelOffset;
    layout.rowsY = layout.content.getY() + kInputRowsTopOffset;
    // 4 rows (RANGE, MIDI CH, WINDOW, HOP), then a hairline and 18 px gap,
    // then the TRANSPOSE label and its track.
    layout.transposeY = layout.rowsY + 4 * kInputRowHeight + 18;
    layout.statusY = layout.content.getBottom() - 22;
    return layout;
}
} // namespace

// --------------------------------------------------------------------------

class TakeRecordButton final : public juce::Button
{
public:
    explicit TakeRecordButton(MelodifyAudioProcessor& p)
        : Button("Record Take"), processor(p)
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        onClick = [this]
        {
            if (processor.isTakeRecording())
                processor.stopTakeRecording();
            else if (processor.isTakeArmed())
                processor.cancelTakeRecording();
            else
                processor.startTakeRecording();
        };
    }

    void paintButton(juce::Graphics& g, bool highlighted, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced(0.5f);
        const bool recording = processor.isTakeRecording();
        const bool armed = processor.isTakeArmed();
        const bool active = recording || armed;

        auto fill = active ? kLav.withAlpha(highlighted ? 0.26f : 0.18f)
                           : (highlighted ? kControl.brighter(0.08f) : kControl);
        if (down)
            fill = fill.darker(0.12f);

        g.setColour(fill);
        g.fillRoundedRectangle(r, 6.0f);
        g.setColour(active ? kLavBright : kHairline);
        g.drawRoundedRectangle(r, 6.0f, 1.0f);

        const float dotX = r.getX() + 13.0f;
        const float dotY = r.getCentreY();
        g.setColour(recording ? kLavBright : (armed ? kLav : kTextDim));
        g.fillEllipse(dotX - 3.0f, dotY - 3.0f, 6.0f, 6.0f);

        const auto label = recording ? "STOP" : (armed ? "ARMED" : "REC");
        drawText(g, label,
                 { static_cast<int>(r.getX() + 24.0f), static_cast<int>(r.getY()),
                   static_cast<int>(r.getWidth() - 28.0f), static_cast<int>(r.getHeight()) },
                 juce::Justification::centredLeft,
                 tracked(monoFont(9.0f, juce::Font::bold), 0.12f),
                 active ? kLavBright : kText);
    }

private:
    MelodifyAudioProcessor& processor;
};

class TakeDragChip final : public juce::Component
{
public:
    explicit TakeDragChip(MelodifyAudioProcessor& p) : processor(p)
    {
    }

    void paint(juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced(0.5f);
        const bool recording = processor.isTakeRecording();
        const bool armed = processor.isTakeArmed();
        const int notes = processor.getTakeNoteCount();
        const bool ready = processor.isTakeReady();

        g.setColour(ready ? kLavDeep.withAlpha(0.22f) : kWell);
        g.fillRoundedRectangle(r, 6.0f);
        g.setColour(ready ? kLav : kHairlineSoft);
        g.drawRoundedRectangle(r, 6.0f, 1.0f);

        // Three short lines read as a grab handle without another icon asset.
        const float hx = r.getX() + 12.0f;
        const float hy = r.getCentreY();
        g.setColour(ready ? kLavBright : kOff);
        for (int i = -1; i <= 1; ++i)
            g.fillRect(hx, hy + static_cast<float>(i) * 3.5f - 0.5f, 9.0f, 1.0f);

        juce::String text;
        if (recording)
            text = "CAPTURING " + juce::String(notes);
        else if (armed)
            text = "ARMED  \xc2\xb7  PLAY TO REC";
        else if (ready)
            text = "DRAG TAKE  \xc2\xb7  " + juce::String(notes)
                 + (notes == 1 ? " NOTE" : " NOTES");
        else
            text = "NO TAKE";

        drawText(g, text,
                 { static_cast<int>(r.getX() + 28.0f), static_cast<int>(r.getY()),
                   static_cast<int>(r.getWidth() - 32.0f), static_cast<int>(r.getHeight()) },
                 juce::Justification::centredLeft,
                 tracked(monoFont(8.5f), 0.08f),
                 ready ? kLavBright : kOutline);
    }

    void mouseDown(const juce::MouseEvent&) override
    {
        dragStarted = false;
    }

    void mouseDrag(const juce::MouseEvent&) override
    {
        if (dragStarted || !processor.isTakeReady())
            return;

        const auto file = processor.writeTakeMidiFile();
        if (!file.existsAsFile())
            return;

        juce::StringArray files;
        files.add(file.getFullPathName());
        dragStarted = juce::DragAndDropContainer::performExternalDragDropOfFiles(files, false, this);
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        dragStarted = false;
    }

private:
    MelodifyAudioProcessor& processor;
    bool dragStarted = false;
};

// --------------------------------------------------------------------------

MelodifyAudioProcessorEditor::MelodifyAudioProcessorEditor(MelodifyAudioProcessor& p)
    : AudioProcessorEditor(&p), processor(p)
{
    setLookAndFeel(&lookAndFeel);
    setSize(980, 620);
    setResizable(false, false);

    sensitivityKnob.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    sensitivityKnob.setRotaryParameters(juce::MathConstants<float>::pi * 1.15f,
                                        juce::MathConstants<float>::pi * 2.85f, true);
    sensitivityKnob.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    sensitivityKnob.setRange(0.10, 0.20, 0.001);
    sensitivityKnob.setDoubleClickReturnValue(true, 0.15);
    sensitivityKnob.setMouseDragSensitivity(180);
    sensitivityKnob.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    sensitivityKnob.setTooltip("YIN CMNDF threshold (0.10-0.20). Lower values are stricter. Double-click to reset to 0.15.");
    addAndMakeVisible(sensitivityKnob);
    sensitivityAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.getAPVTS(), ParameterIDs::sensitivity, sensitivityKnob);

    // Input gain: pre-detector level control. Raising it raises signal energy and
    // therefore confidence, without touching the source recording.
    gainSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    gainSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    gainSlider.setRange(-24.0, 24.0, 0.5);
    gainSlider.setDoubleClickReturnValue(true, 0.0);
    gainSlider.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    gainSlider.setTooltip("Pre-detector input gain. Raise it to lift confidence; double-click to reset to 0 dB.");
    gainSlider.setSliderSnapsToMousePosition(false);
    gainSlider.setColour(juce::Slider::trackColourId, juce::Colours::transparentBlack);
    gainSlider.setColour(juce::Slider::backgroundColourId, juce::Colours::transparentBlack);
    gainSlider.setColour(juce::Slider::thumbColourId, kText);
    addAndMakeVisible(gainSlider);
    gainAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.getAPVTS(), ParameterIDs::inputGainDb, gainSlider);

    // Gate slider: horizontal, on the confidence meter bar.
    gateSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    gateSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    gateSlider.setRange(0.0, 1.0, 0.01);
    gateSlider.setDoubleClickReturnValue(true, 0.80);
    gateSlider.setName("gate"); // identifier for custom LookAndFeel
    gateSlider.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    gateSlider.setTooltip("Confidence threshold (0-100%). A note is emitted when the bar reaches this marker and holds. Double-click to reset to 80%.");
    gateSlider.setSliderSnapsToMousePosition(false);
    gateSlider.setColour(juce::Slider::trackColourId, juce::Colours::transparentBlack);
    gateSlider.setColour(juce::Slider::backgroundColourId, juce::Colours::transparentBlack);
    gateSlider.setColour(juce::Slider::thumbColourId, kText);
    addAndMakeVisible(gateSlider);
    gateAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.getAPVTS(), ParameterIDs::confidenceThreshold, gateSlider);

    // Transpose slider: -2 to +2 octaves (24 semitones).
    transposeSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    transposeSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    transposeSlider.setRange(-24, 24, 1);
    transposeSlider.setDoubleClickReturnValue(true, 0);
    transposeSlider.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    transposeSlider.setTooltip("Transpose detected notes by semitones. Double-click to reset to 0.");
    transposeSlider.setSliderSnapsToMousePosition(false);
    transposeSlider.setColour(juce::Slider::trackColourId, juce::Colours::transparentBlack);
    transposeSlider.setColour(juce::Slider::backgroundColourId, juce::Colours::transparentBlack);
    transposeSlider.setColour(juce::Slider::thumbColourId, kText);
    addAndMakeVisible(transposeSlider);
    transposeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.getAPVTS(), ParameterIDs::transpose, transposeSlider);

    takeRecordButton = std::make_unique<TakeRecordButton>(processor);
    addAndMakeVisible(*takeRecordButton);

    takeDragChip = std::make_unique<TakeDragChip>(processor);
    addAndMakeVisible(*takeDragChip);

    resized();
    refreshState();
    startTimerHz(60);
}

MelodifyAudioProcessorEditor::~MelodifyAudioProcessorEditor()
{
    stopTimer();
    gainAttachment.reset();
    transposeAttachment.reset();
    gateAttachment.reset();
    sensitivityAttachment.reset();
    setLookAndFeel(nullptr);
}

float MelodifyAudioProcessorEditor::parameterValue(const char* id, float fallback) const
{
    if (auto* value = processor.getAPVTS().getRawParameterValue(id))
        return value->load();
    return fallback;
}

void MelodifyAudioProcessorEditor::refreshState()
{
    note = processor.getCurrentNote();
    lastNote = processor.getLastNote();
    confidence = juce::jlimit(0.0f, 1.0f, processor.getCurrentConfidence());
    rms = processor.getInputLevel();
    frequency = processor.getFrequencyHz();
    cents = processor.getCents();
    lastVelocity = processor.getLastVelocity();
    noteOnCount = processor.getNoteOnCount();
    noteOffCount = processor.getNoteOffCount();
    channel = juce::roundToInt(parameterValue(ParameterIDs::midiChannel, 1.0f));
    windowSize = processor.getWindowSize();
    hopSize = processor.getHopSize();
    sampleRate = processor.getSampleRateHz();

    if (processor.consumeMidiFlash() > 0)
        midiPulse = 1.0f;
    else
        midiPulse = juce::jmax(0.0f, midiPulse - 0.12f);
}

void MelodifyAudioProcessorEditor::timerCallback()
{
    refreshState();

    // Some hosts stop calling processBlock as soon as the transport stops.
    // Seal a take if the audio thread has gone quiet for about 250 ms.
    const auto blockCounter = processor.getAudioBlockCounter();
    if (processor.isTakeRecording())
    {
        if (blockCounter == lastTakeBlockCounter)
        {
            if (++stalledTakeTicks > 15)
            {
                processor.finalizeStalledTake();
                stalledTakeTicks = 0;
            }
        }
        else
        {
            stalledTakeTicks = 0;
        }
    }
    else
    {
        stalledTakeTicks = 0;
    }
    lastTakeBlockCounter = blockCounter;

    repaint();

    if (takeRecordButton != nullptr)
        takeRecordButton->repaint();
    if (takeDragChip != nullptr)
        takeDragChip->repaint();
}

juce::Rectangle<int> MelodifyAudioProcessorEditor::sensitivityKnobBounds() const
{
    const auto right = computeDeckPanels(getLocalBounds()).right.reduced(16, 15);

    // The output rows finish at lowerTop. Leave a clear divider, heading and
    // breathing room before the knob instead of letting the divider cut
    // through the MIN LEN row.
    const int lowerTop = right.getY() + kOutputRowsBottomOffset;
    const int knobY = lowerTop + 29;

    return juce::Rectangle<int>(right.getCentreX() - kSensitivityKnobSize / 2,
                                knobY, kSensitivityKnobSize, kSensitivityKnobSize);
}

void MelodifyAudioProcessorEditor::resized()
{
    sensitivityKnob.setBounds(sensitivityKnobBounds());

    // The gate keeps a tall hit target, while its LookAndFeel draws a compact
    // marker over the confidence bar itself.
    const auto centre = computeDeckPanels(getLocalBounds()).centre.reduced(18, 15);
    const auto meterArea = juce::Rectangle<int>(centre.getX(),
                                                centre.getBottom() - 46,
                                                centre.getWidth(), 46);
    gateSlider.setBounds(meterArea);

    const auto inputLayout = computeInputPanelLayout(getLocalBounds());
    gainSlider.setBounds(inputLayout.content.getX(), inputLayout.gainY + 16,
                         inputLayout.content.getWidth(), 20);
    transposeSlider.setBounds(inputLayout.content.getX(), inputLayout.transposeY + 18,
                              inputLayout.content.getWidth(), 24);

    const auto header = getLocalBounds().reduced(13).removeFromTop(66);
    const auto pill = juce::Rectangle<int>(header.getRight() - 18 - 140,
                                           header.getCentreY() - 14, 140, 28);
    const int chipW = 210;
    const int buttonW = 92;
    const int chipX = pill.getX() - 10 - chipW;
    const int buttonX = chipX - 8 - buttonW;

    if (takeRecordButton != nullptr)
        takeRecordButton->setBounds(buttonX, header.getCentreY() - 13, buttonW, 26);

    if (takeDragChip != nullptr)
        takeDragChip->setBounds(chipX, header.getCentreY() - 13, chipW, 26);
}

void MelodifyAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(kBg);

    const auto chassis = getLocalBounds().reduced(12);
    const auto inner = chassis.reduced(1);

    juce::Path chassisPath;
    chassisPath.addRoundedRectangle(chassis.toFloat(), 14.0f);

    juce::ColourGradient chassisGrad(kChassisTop, 0.0f, static_cast<float>(chassis.getY()),
                                     kChassisBottom, 0.0f, static_cast<float>(chassis.getBottom()),
                                     false);
    g.setGradientFill(chassisGrad);
    g.fillPath(chassisPath);

    {
        juce::Graphics::ScopedSaveState clip(g);
        g.reduceClipRegion(chassisPath);

        auto area = inner;

        // ------------------------------------------------------------ header --
        auto header = area.removeFromTop(66);
        g.setColour(kHeader);
        g.fillRect(header);
        hairline(g, header.getX(), header.getRight(), header.getBottom() - 1, kHairline);

        drawBrandMark(g, {header.getX() + 18, header.getY() + 18, 30, 30});

        drawText(g, "Melodify", {header.getX() + 60, header.getY() + 12, 320, 26},
                 juce::Justification::centredLeft, displayFont(22.0f), kText);
        drawText(g, "AUDYO MACHINE", {header.getX() + 61, header.getY() + 37, 320, 12},
                 juce::Justification::centredLeft,
                 tracked(monoFont(8.5f), 0.20f), kOutline);

        const bool listening = rms > 0.0025f || confidence > 0.05f;
        const auto pill = juce::Rectangle<int>(header.getRight() - 18 - 140,
                                               header.getCentreY() - 14, 140, 28);
        g.setColour(juce::Colour(0xFF2B2E35));
        g.fillRoundedRectangle(pill.toFloat(), 14.0f);
        g.setColour(kHairline);
        g.drawRoundedRectangle(pill.toFloat(), 14.0f, 1.0f);
        drawLed(g, static_cast<float>(pill.getX() + 15), static_cast<float>(pill.getCentreY()),
                listening, 4.0f);
        drawText(g, listening ? "listening" : "idle",
                 {pill.getX() + 26, pill.getY(), pill.getWidth() - 26, pill.getHeight()},
                 juce::Justification::centredLeft,
                 tracked(sansFont(10.5f, juce::Font::bold), 0.05f),
                 listening ? kText : kOutline);

        // ---------------------------------------------------------- tab strip --
        auto tabs = area.removeFromTop(36);
        g.setColour(kTabStrip);
        g.fillRect(tabs);
        hairline(g, tabs.getX(), tabs.getRight(), tabs.getBottom() - 1, kHairlineSoft);

        const auto playChip = juce::Rectangle<int>(tabs.getX() + 18,
                                                   tabs.getCentreY() - 11, 54, 22);
        g.setColour(kLav);
        g.fillRoundedRectangle(playChip.toFloat(), 6.0f);
        drawText(g, "PLAY", playChip, juce::Justification::centred,
                 tracked(sansFont(10.0f, juce::Font::bold), 0.10f),
                 juce::Colour(0xFF240C58));
        drawText(g, "VOICE  >  MIDI",
                 {tabs.getRight() - 170, tabs.getY(), 152, tabs.getHeight()},
                 juce::Justification::centredRight,
                 tracked(monoFont(8.5f), 0.14f), kOutline);

        // ------------------------------------------------------------- footer --
        auto footer = area.removeFromBottom(38);
        g.setColour(kFooter);
        g.fillRect(footer);
        hairline(g, footer.getX(), footer.getRight(), footer.getY(), kHairline);

        const auto wrapper = juce::PluginHostType::getPluginLoadedAs();
        const bool standalone = wrapper == juce::AudioProcessor::wrapperType_Standalone;
        const bool midiOn = midiPulse > 0.15f;

        drawLed(g, static_cast<float>(footer.getX() + 22),
                static_cast<float>(footer.getCentreY()), midiOn, 3.5f);
        drawText(g, "MIDI OUT", {footer.getX() + 34, footer.getY(), 70, footer.getHeight()},
                 juce::Justification::centredLeft,
                 tracked(sansFont(9.5f, juce::Font::bold), 0.08f), kText);
        drawText(g, standalone ? "VIRTUAL PORT" : "TO HOST",
                 {footer.getX() + 104, footer.getY(), 110, footer.getHeight()},
                 juce::Justification::centredLeft,
                 tracked(monoFont(8.5f), 0.10f), kOutline);
        drawText(g, "AUDYO MACHINE  /  V2.3",
                 {footer.getRight() - 240, footer.getY(), 222, footer.getHeight()},
                 juce::Justification::centredRight,
                 tracked(monoFont(8.5f), 0.12f), kOutline);

        // --------------------------------------------------------------- deck --
        const auto panels = computeDeckPanels(getLocalBounds());
        auto leftPanel = panels.left;
        auto centrePanel = panels.centre;
        auto rightPanel = panels.right;

        // ------------------------------------------------------- input panel --
        drawPanel(g, leftPanel, kPanel, kHairline);
        const auto inputLayout = computeInputPanelLayout(getLocalBounds());
        auto left = inputLayout.content;

        drawPanelHeader(g, left, "Input", kGreen, "MONO IN", false);
        int y = left.getY() + 34;

        drawText(g, "INPUT LEVEL", {left.getX(), y, left.getWidth(), 12},
                 juce::Justification::centredLeft,
                 tracked(monoFont(8.5f), 0.16f), kOutline);
        y += 16;

        const float db = 20.0f * std::log10(juce::jmax(rms, 1.0e-6f));
        const auto levelText = rms < 1.0e-5f ? "-" + infin() + " dB"
                                             : juce::String(db, 1) + " dB";
        drawText(g, levelText, {left.getX(), y, left.getWidth(), 30},
                 juce::Justification::centredLeft, monoFont(22.0f), kText);
        y += 34;

        drawMeterBar(g, {left.getX(), y, left.getWidth(), 7},
                     (juce::jlimit(-60.0f, 0.0f, db) + 60.0f) / 60.0f);
        y += 22;

        // Input gain control (the slider itself is a child, positioned in resized()).
        const float gainDb = parameterValue(ParameterIDs::inputGainDb, 0.0f);
        const juce::String gainText = (gainDb > 0.0f ? "+" : "") + juce::String(gainDb, 1) + " dB";
        drawText(g, "INPUT GAIN", {left.getX(), inputLayout.gainY, left.getWidth(), 12},
                 juce::Justification::centredLeft,
                 tracked(monoFont(8.5f), 0.14f), kOutline);
        drawText(g, gainText, {left.getX(), inputLayout.gainY, left.getWidth(), 12},
                 juce::Justification::centredRight, monoFont(10.0f), kText);

        hairline(g, left.getX(), left.getRight(), inputLayout.rowsY - 16, kHairlineSoft);

        const auto minHz = parameterValue(ParameterIDs::minFrequency, 65.0f);
        const auto maxHz = parameterValue(ParameterIDs::maxFrequency, 1100.0f);
        const auto rangeText = juce::String(juce::roundToInt(minHz)) + " - "
                             + juce::String(juce::roundToInt(maxHz)) + " Hz";

        const int rowHeight = kInputRowHeight;
        y = inputLayout.rowsY;
        drawRow(g, {left.getX(), y, left.getWidth(), rowHeight}, "RANGE", rangeText);
        y += rowHeight;
        drawRow(g, {left.getX(), y, left.getWidth(), rowHeight}, "MIDI CH",
                "CH " + juce::String(channel).paddedLeft('0', 2));
        y += rowHeight;
        drawRow(g, {left.getX(), y, left.getWidth(), rowHeight}, "WINDOW",
                windowSize > 0 ? juce::String(windowSize) : dash());
        y += rowHeight;
        drawRow(g, {left.getX(), y, left.getWidth(), rowHeight}, "HOP",
                hopSize > 0 ? juce::String(hopSize) : dash());
        y += rowHeight;

        // Visual separator between static params and transpose control
        hairline(g, left.getX(), left.getRight(), y, kHairlineSoft);
        y += 18;

        // Dedicated TRANSPOSE row: label/value above the interactive track.
        // The slider itself is positioned in resized() from this same row y.
        const int transpose = juce::roundToInt(parameterValue(ParameterIDs::transpose, 0.0f));
        const juce::String transposeText = transpose == 0 ? "0"
            : (transpose > 0 ? "+" + juce::String(transpose) : juce::String(transpose));
        drawText(g, "TRANSPOSE", {left.getX(), y, left.getWidth(), 14},
                 juce::Justification::centredLeft,
                 tracked(monoFont(8.5f), 0.12f), kOutline);
        drawText(g, transposeText + " st", {left.getX(), y, left.getWidth(), 14},
                 juce::Justification::centredRight, monoFont(10.5f), kText);

        const int statusY = inputLayout.statusY;
        drawLed(g, static_cast<float>(left.getX() + 4), static_cast<float>(statusY + 7),
                rms > 0.0025f, 3.5f);
        drawText(g, rms > 0.0025f ? "SIGNAL" : "SILENCE",
                 {left.getX() + 16, statusY, left.getWidth() - 16, 14},
                 juce::Justification::centredLeft,
                 tracked(monoFont(8.5f), 0.14f),
                 rms > 0.0025f ? kGreen : kOutline);

        // ------------------------------------------------------ output panel --
        drawPanel(g, rightPanel, kPanel, kHairline);
        auto right = rightPanel.reduced(16, 15);

        drawPanelHeader(g, right, "Output", kLav, "", false);
        // MIDI activity dot sits beside the header title.
        drawLed(g, static_cast<float>(right.getRight() - 44),
                static_cast<float>(right.getY() + 7), midiPulse > 0.15f, 3.0f);
        drawText(g, "MIDI", {right.getRight() - 34, right.getY(), 34, 18},
                 juce::Justification::centredRight,
                 tracked(monoFont(8.5f), 0.12f), kOutline);

        int ry = right.getY() + 34;
        drawText(g, "LAST NOTE", {right.getX(), ry, right.getWidth(), 12},
                 juce::Justification::centredLeft,
                 tracked(monoFont(8.5f), 0.16f), kOutline);
        ry += 16;

        drawText(g, noteName(lastNote), {right.getX(), ry, 90, 42},
                 juce::Justification::centredLeft, displayFont(34.0f),
                 lastNote >= 0 ? kText : kOutline);
        drawText(g, lastNote >= 0 ? "vel " + juce::String(lastVelocity) : "waiting",
                 {right.getX() + 92, ry + 12, right.getWidth() - 92, 22},
                 juce::Justification::centredLeft, monoFont(11.0f), kOutline);
        ry += 50;

        drawRow(g, {right.getX(), ry, right.getWidth(), 26}, "EVENTS",
                "ON " + juce::String(noteOnCount) + "   OFF " + juce::String(noteOffCount));
        ry += 30;

        hairline(g, right.getX(), right.getRight(), ry, kHairlineSoft);
        ry += 14;

        drawText(g, "NOTE OUT", {right.getX(), ry, right.getWidth(), 12},
                 juce::Justification::centredLeft,
                 tracked(monoFont(8.5f), 0.16f), kOutline);
        ry += 18;

        const int outRow = 29;
        drawRow(g, {right.getX(), ry, right.getWidth(), outRow}, "ON HOLD",
                juce::String(juce::roundToInt(parameterValue(ParameterIDs::noteOnThresholdMs, 25.0f)))
                    + " ms");
        ry += outRow;
        drawRow(g, {right.getX(), ry, right.getWidth(), outRow}, "OFF HOLD",
                juce::String(juce::roundToInt(parameterValue(ParameterIDs::noteOffThresholdMs, 80.0f)))
                    + " ms");
        ry += outRow;
        drawRow(g, {right.getX(), ry, right.getWidth(), outRow}, "MIN LEN",
                juce::String(juce::roundToInt(parameterValue(ParameterIDs::minNoteDurationMs, 30.0f)))
                    + " ms");
        // ---------------------------------------------- sensitivity (slice 2) --
        {
            const auto knob = sensitivityKnobBounds();
            hairline(g, right.getX(), right.getRight(), knob.getY() - 22, kHairlineSoft);

            drawText(g, "SENSITIVITY",
                     {right.getX(), knob.getY() - 17, right.getWidth(), 12},
                     juce::Justification::centredLeft,
                     tracked(monoFont(8.5f), 0.16f), kOutline);

            // The knob sets YIN's CMNDF threshold (0.10-0.20). Lower threshold
            // means a stricter periodicity requirement, so show the derived
            // minimum periodicity (1 - threshold) the detector will accept.
            const float threshold = parameterValue(ParameterIDs::sensitivity, 0.15f);
            const int periodicity = juce::roundToInt((1.0f - threshold) * 100.0f);
            drawText(g, juce::String(periodicity) + "%",
                     {right.getX(), knob.getBottom() + 1, right.getWidth(), 18},
                     juce::Justification::centred, monoFont(14.0f), kText);
            drawText(g, "MIN PERIODICITY",
                     {right.getX(), knob.getBottom() + 19, right.getWidth(), 12},
                     juce::Justification::centred,
                     tracked(monoFont(8.0f), 0.12f), kOutline);
        }

        // ------------------------------------------------------- hero panel --
        drawPanel(g, centrePanel, kWell, juce::Colour(0xFF3A3D45));
        auto centre = centrePanel.reduced(18, 15);

        drawPanelHeader(g, centre, "Pitch", kLav, "YIN", false);

        auto meterArea = centre.removeFromBottom(46);
        auto circleArea = centre.withTrimmedTop(30).reduced(4, 2);

        const int diameter = juce::jmin(300, juce::jmin(circleArea.getWidth(), circleArea.getHeight()));
        const float cx = static_cast<float>(circleArea.getCentreX());
        const float cy = static_cast<float>(circleArea.getCentreY());
        const float outerR = static_cast<float>(diameter) * 0.5f - 8.0f;
        const float ringR  = outerR - 10.0f;
        const float wellR  = outerR - 26.0f;

        // Tick ring
        g.setColour(juce::Colour(0xFF2B2E36));
        for (int i = 0; i < 48; ++i)
        {
            const float angle = -juce::MathConstants<float>::halfPi
                              + static_cast<float>(i) * juce::MathConstants<float>::twoPi / 48.0f;
            const bool major = (i % 12) == 0;
            const float inner = outerR - (major ? 8.0f : 3.5f);
            g.drawLine(cx + std::cos(angle) * inner, cy + std::sin(angle) * inner,
                       cx + std::cos(angle) * outerR, cy + std::sin(angle) * outerR,
                       major ? 1.6f : 1.0f);
        }

        // Confidence arc track
        {
            juce::Path track;
            track.addCentredArc(cx, cy, ringR, ringR, 0.0f,
                                -juce::MathConstants<float>::halfPi,
                                -juce::MathConstants<float>::halfPi
                                    + juce::MathConstants<float>::twoPi, true);
            g.setColour(juce::Colour(0xFF24262D));
            g.strokePath(track, juce::PathStrokeType(5.0f,
                          juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            const float sweep = juce::jlimit(0.0f, 1.0f, confidence)
                              * juce::MathConstants<float>::twoPi;
            if (sweep > 0.004f)
            {
                juce::Path value;
                value.addCentredArc(cx, cy, ringR, ringR, 0.0f,
                                    -juce::MathConstants<float>::halfPi,
                                    -juce::MathConstants<float>::halfPi + sweep, true);
                g.setColour(note >= 0 ? kLav : kLavDeep);
                g.strokePath(value, juce::PathStrokeType(5.0f,
                              juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
        }

        // Recessed well
        {
            juce::ColourGradient wellGrad(juce::Colour(0xFF1C1F26), cx, cy - wellR,
                                          juce::Colour(0xFF0C0E12), cx, cy + wellR, false);
            g.setGradientFill(wellGrad);
            g.fillEllipse(cx - wellR, cy - wellR, wellR * 2.0f, wellR * 2.0f);
            g.setColour(juce::Colour(0xFF2A2D34));
            g.drawEllipse(cx - wellR, cy - wellR, wellR * 2.0f, wellR * 2.0f, 1.5f);
        }

        const bool voiced = note >= 0;
        drawText(g, voiced ? "VOICED" : "SILENT",
                 {static_cast<int>(cx - 80.0f), static_cast<int>(cy - wellR + 20.0f), 160, 12},
                 juce::Justification::centred,
                 tracked(monoFont(8.5f), 0.20f), voiced ? kGreen : kOutline);

        drawText(g, noteName(note),
                 {static_cast<int>(cx - wellR), static_cast<int>(cy - 52.0f),
                  static_cast<int>(wellR * 2.0f), 72},
                 juce::Justification::centred, displayFont(70.0f),
                 voiced ? kLavBright : juce::Colour(0xFF5A5F69));

        drawText(g, note >= 0 && frequency > 0.0f ? juce::String(frequency, 1) + " Hz" : dash() + " Hz",
                 {static_cast<int>(cx - 90.0f), static_cast<int>(cy + 20.0f), 180, 16},
                 juce::Justification::centred, monoFont(12.5f), kTextDim);

        // Cents deviation bar
        {
            const auto bar = juce::Rectangle<int>(static_cast<int>(cx) - 45,
                                                  static_cast<int>(cy) + 42, 90, 4);
            g.setColour(juce::Colour(0xFF24272E));
            g.fillRoundedRectangle(bar.toFloat(), 2.0f);
            const auto mid = static_cast<float>(bar.getCentreX());
            g.setColour(juce::Colour(0xFF5A5F69));
            g.drawLine(mid, static_cast<float>(bar.getY()) - 1.0f,
                       mid, static_cast<float>(bar.getBottom()) + 1.0f, 1.0f);
            const float normalised = juce::jlimit(-1.0f, 1.0f, cents / 50.0f);
            const float mx = mid + normalised * 41.0f;
            g.setColour(voiced ? kLav : kOutline);
            g.drawLine(mx, static_cast<float>(bar.getY()) - 2.5f,
                       mx, static_cast<float>(bar.getBottom()) + 2.5f, 2.0f);
            drawText(g, formatCents(cents),
                     {static_cast<int>(cx - 60.0f), static_cast<int>(cy + 50.0f), 120, 12},
                     juce::Justification::centred, monoFont(8.5f),
                     voiced ? kTextDim : kOutline);
        }

        // Confidence meter
        drawText(g, "CONFIDENCE",
                 {meterArea.getX(), meterArea.getY(), 160, 14},
                 juce::Justification::centredLeft,
                 tracked(monoFont(8.5f), 0.16f), kOutline);
        // The threshold is represented by the interactive marker over the bar.
        drawText(g, juce::String(juce::roundToInt(confidence * 100.0f)) + "%",
                 {meterArea.getRight() - 64, meterArea.getY(), 64, 14},
                 juce::Justification::centredRight, monoFont(11.0f), kLavBright);
        drawMeterBar(g, {meterArea.getX(), meterArea.getY() + 22,
                         meterArea.getWidth(), 8}, confidence);

        // ------------------------------------------------------------- screws --
        const float inset = 12.0f;
        drawScrew(g, static_cast<float>(chassis.getX()) + inset,
                  static_cast<float>(chassis.getY()) + inset);
        drawScrew(g, static_cast<float>(chassis.getRight()) - inset,
                  static_cast<float>(chassis.getY()) + inset);
        drawScrew(g, static_cast<float>(chassis.getX()) + inset,
                  static_cast<float>(chassis.getBottom()) - inset);
        drawScrew(g, static_cast<float>(chassis.getRight()) - inset,
                  static_cast<float>(chassis.getBottom()) - inset);
    }

    g.setColour(juce::Colour(0xFF3B3E46));
    g.strokePath(chassisPath, juce::PathStrokeType(1.0f));
}

} // namespace Melodify
