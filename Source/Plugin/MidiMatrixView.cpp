#include "MidiMatrixView.h"
#include "MelodifyParameters.h"
#include "MelodifyTheme.h"

#include <cmath>

namespace Melodify
{

MidiMatrixView::MidiMatrixView(MelodifyAudioProcessor& p, const MelodifyLookAndFeel& lnf)
    : processor(p), lookAndFeel(lnf)
{
    auto setupSlider = [this](juce::Slider& s, double min, double max, double step, double def, const juce::String& tip)
    {
        s.setSliderStyle(juce::Slider::LinearHorizontal);
        s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s.setRange(min, max, step);
        s.setDoubleClickReturnValue(true, def);
        s.setMouseCursor(juce::MouseCursor::PointingHandCursor);
        s.setTooltip(tip);
        s.setSliderSnapsToMousePosition(false);
        addAndMakeVisible(s);
    };

    setupSlider(channelSlider, 1.0, 16.0, 1.0, 1.0, "MIDI output channel (1-16).");
    channelAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.getAPVTS(), ParameterIDs::midiChannel, channelSlider);

    pitchBendToggle.setClickingTogglesState(true);
    pitchBendToggle.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    addAndMakeVisible(pitchBendToggle);
    pitchBendAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.getAPVTS(), ParameterIDs::pitchBendEnable, pitchBendToggle);

    setupSlider(pitchBendRangeSlider, 2.0, 48.0, 1.0, 12.0, "Pitch bend range in semitones (+/-2 to +/-48).");
    pitchBendRangeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.getAPVTS(), ParameterIDs::pitchBendRange, pitchBendRangeSlider);

    expressionToggle.setClickingTogglesState(true);
    expressionToggle.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    addAndMakeVisible(expressionToggle);
    expressionAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.getAPVTS(), ParameterIDs::expressionEnable, expressionToggle);

    slots[0].title = "Volume (Loudness)";  slots[0].enableParam = ParameterIDs::cc1Enable; slots[0].numParam = ParameterIDs::cc1Number;
    slots[1].title = "Vowel (Warmth)";     slots[1].enableParam = ParameterIDs::cc2Enable; slots[1].numParam = ParameterIDs::cc2Number;
    slots[2].title = "Brightness (Edge)";  slots[2].enableParam = ParameterIDs::cc3Enable; slots[2].numParam = ParameterIDs::cc3Number;
    slots[3].title = "Mod (Vibrato)";      slots[3].enableParam = ParameterIDs::cc4Enable; slots[3].numParam = ParameterIDs::cc4Number;

    const char* slotTips[4] = {
        "Volume CC: Sends your singing loudness as MIDI CC (great for synth volume or swell).",
        "Vowel Warmth CC: Sends low/warm 'ooo/aaa' vocal tone as MIDI CC (great for filter cutoff).",
        "Brightness CC: Sends bright 'eee/sss' vocal edge as MIDI CC.",
        "Vibrato CC: Sends your natural voice pitch vibrato as MIDI CC (great for mod wheel)."
    };

    for (size_t i = 0; i < slots.size(); ++i)
    {
        auto& s = slots[i];
        s.enableBtn.setClickingTogglesState(true);
        s.enableBtn.setMouseCursor(juce::MouseCursor::PointingHandCursor);
        s.enableBtn.setTooltip(slotTips[i]);
        addAndMakeVisible(s.enableBtn);
        s.enableAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            processor.getAPVTS(), s.enableParam, s.enableBtn);

        setupSlider(s.ccNumSlider, 1.0, 127.0, 1.0, static_cast<double>(i + 1),
                    "Target MIDI CC number (1-127) for this expression lane.");
        s.ccNumAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            processor.getAPVTS(), s.numParam, s.ccNumSlider);
    }
}

MidiMatrixView::~MidiMatrixView()
{
    for (auto& s : slots)
    {
        s.ccNumAttachment.reset();
        s.enableAttachment.reset();
    }
    expressionAttachment.reset();
    pitchBendRangeAttachment.reset();
    pitchBendAttachment.reset();
    channelAttachment.reset();
}

void MidiMatrixView::setTelemetry(const LiveTelemetry& telemetry)
{
    live = telemetry;
    repaint();
}

float MidiMatrixView::parameterValue(const char* id, float fallback) const
{
    if (auto* value = processor.getAPVTS().getRawParameterValue(id))
        return value->load();
    return fallback;
}

void MidiMatrixView::resized()
{
    auto deck = getLocalBounds().reduced(14);
    const int gap = 12;
    const int leftW = juce::roundToInt(deck.getWidth() * 0.41f);

    leftPanelBounds = deck.removeFromLeft(leftW);
    deck.removeFromLeft(gap);
    rightPanelBounds = deck;

    leftContentBounds = leftPanelBounds.reduced(16, 15);
    auto left = leftContentBounds;
    left.removeFromTop(32); // header

    left.removeFromTop(16); // MIDI CH label
    channelSlider.setBounds(left.removeFromTop(20));
    left.removeFromTop(14);

    pbWellBounds = left.removeFromTop(112);
    auto pbInner = pbWellBounds.reduced(12, 12);
    pbInner.removeFromTop(22); // card header
    pitchBendToggle.setBounds(pbInner.removeFromTop(26));
    pbInner.removeFromTop(18); // range label
    pitchBendRangeSlider.setBounds(pbInner.removeFromTop(20));

    left.removeFromTop(14);
    expressionToggle.setBounds(left.removeFromTop(32));

    activityBounds = leftContentBounds.withTop(leftContentBounds.getBottom() - 40);

    // Right panel: 2x2 CC grid
    rightContentBounds = rightPanelBounds.reduced(16, 15);
    auto right = rightContentBounds;
    right.removeFromTop(32); // header

    const int colGap = 10;
    const int rowGap = 10;
    const int cardW = (right.getWidth() - colGap) / 2;
    const int cardH = (right.getHeight() - rowGap) / 2;

    for (int i = 0; i < 4; ++i)
    {
        const int col = i % 2;
        const int row = i / 2;
        auto card = juce::Rectangle<int>(right.getX() + col * (cardW + colGap),
                                         right.getY() + row * (cardH + rowGap),
                                         cardW, cardH);
        slots[static_cast<size_t>(i)].cardBounds = card;

        auto bottom = card.reduced(12, 10).removeFromBottom(24);
        slots[static_cast<size_t>(i)].enableBtn.setBounds(bottom.removeFromLeft(66));
        bottom.removeFromLeft(8);
        slots[static_cast<size_t>(i)].ccNumSlider.setBounds(bottom);
    }
}

void MidiMatrixView::paint(juce::Graphics& g)
{
    const auto& pal = lookAndFeel.getPalette();

    // --------------------------------------------------------- left panel --
    Ui::drawPanel(g, leftPanelBounds, pal.panel, pal.hairline);
    Ui::drawPanelHeader(g, leftContentBounds, "MIDI Routing & Bend", pal.accent, "OUTPUT", false, pal);

    {
        const auto b = channelSlider.getBounds();
        const auto row = juce::Rectangle<int>(b.getX(), b.getY() - 16, b.getWidth(), 14);
        Ui::drawText(g, "OUTPUT CHANNEL", row, juce::Justification::centredLeft,
                     Ui::tracked(Ui::monoFont(8.5f), 0.12f), pal.outline);
        Ui::drawText(g, "CH " + juce::String(juce::roundToInt(parameterValue(ParameterIDs::midiChannel, 1.0f))).paddedLeft('0', 2),
                     row, juce::Justification::centredRight, Ui::monoFont(10.5f), pal.text);
    }

    Ui::drawPanel(g, pbWellBounds, pal.well, pal.hairline, 8.0f);
    {
        auto pbInner = pbWellBounds.reduced(12, 12);
        const int pbRange = juce::roundToInt(parameterValue(ParameterIDs::pitchBendRange, 12.0f));
        Ui::drawText(g, "PITCH BEND", pbInner.withHeight(16),
                     juce::Justification::centredLeft, Ui::sansFont(12.0f, juce::Font::bold), pal.wellText);
        Ui::drawText(g, "+/-" + juce::String(pbRange) + " st", pbInner.withHeight(16),
                     juce::Justification::centredRight, Ui::monoFont(10.5f), pal.oledAccent);

        const auto rb = pitchBendRangeSlider.getBounds();
        Ui::drawText(g, "BEND RANGE", {rb.getX(), rb.getY() - 15, rb.getWidth(), 13},
                     juce::Justification::centredLeft,
                     Ui::tracked(Ui::monoFont(8.0f), 0.12f), pal.wellTextDim);
    }

    // MIDI Activity card
    Ui::drawPanel(g, activityBounds, pal.well, pal.hairline, 8.0f);
    {
        auto act = activityBounds.reduced(12, 0);
        Ui::drawText(g, "MIDI ACTIVITY", act.removeFromLeft(110),
                     juce::Justification::centredLeft, Ui::tracked(Ui::monoFont(8.5f), 0.10f), pal.wellTextDim);

        const bool active = live.midiPulse > 0.15f;
        const bool expOn = parameterValue(ParameterIDs::expressionEnable, 0.0f) >= 0.5f;

        Ui::drawLed(g, static_cast<float>(act.getX() + 10), static_cast<float>(act.getCentreY()),
                    active, pal, 4.0f);
        Ui::drawText(g, "NOTE", {act.getX() + 20, act.getY(), 50, act.getHeight()},
                     juce::Justification::centredLeft, Ui::monoFont(9.5f), pal.wellText);

        Ui::drawLed(g, static_cast<float>(act.getX() + 86), static_cast<float>(act.getCentreY()),
                    expOn, pal, 4.0f, pal.oledAccent);
        Ui::drawText(g, "CC", {act.getX() + 96, act.getY(), 40, act.getHeight()},
                     juce::Justification::centredLeft, Ui::monoFont(9.5f), pal.wellText);
    }

    // -------------------------------------------------------- right panel --
    Ui::drawPanel(g, rightPanelBounds, pal.panel, pal.hairline);
    Ui::drawPanelHeader(g, rightContentBounds, "CC Dials & Mapping Matrix",
                        pal.green, "0 - 127", false, pal);

    const bool masterExpOn = parameterValue(ParameterIDs::expressionEnable, 0.0f) >= 0.5f;

    for (size_t i = 0; i < slots.size(); ++i)
    {
        const auto& s = slots[i];
        const bool slotOn = parameterValue(s.enableParam, 1.0f) >= 0.5f;
        const int ccNum = juce::roundToInt(parameterValue(s.numParam, static_cast<float>(i + 1)));
        const int ccVal = processor.getCcValue(static_cast<int>(i));

        Ui::drawPanel(g, s.cardBounds, pal.well,
                      (masterExpOn && slotOn) ? pal.accent.withAlpha(0.7f) : pal.hairline, 8.0f);

        auto inner = s.cardBounds.reduced(12, 10);
        auto hdr = inner.removeFromTop(18);
        Ui::drawText(g, s.title, hdr, juce::Justification::centredLeft,
                     Ui::sansFont(13.0f, juce::Font::bold), pal.wellText);
        Ui::drawText(g, "CC " + juce::String(ccNum), hdr, juce::Justification::centredRight,
                     Ui::monoFont(10.5f, juce::Font::bold), pal.oledAccent);

        // Live rotary CC meter
        auto dialArea = inner.withTrimmedBottom(28);
        const float cx = static_cast<float>(dialArea.getCentreX()) - 28.0f;
        const float cy = static_cast<float>(dialArea.getCentreY());
        const float r = juce::jmin(28.0f, static_cast<float>(dialArea.getHeight()) * 0.42f);

        const float startA = -juce::MathConstants<float>::pi * 0.75f;
        const float endA   =  juce::MathConstants<float>::pi * 0.75f;
        const float norm   = static_cast<float>(ccVal) / 127.0f;
        const float valA   = startA + norm * (endA - startA);

        juce::Path track;
        track.addCentredArc(cx, cy, r, r, 0.0f, startA, endA, true);
        g.setColour(pal.well.brighter(0.10f));
        g.strokePath(track, juce::PathStrokeType(4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        if (norm > 0.005f)
        {
            juce::Path arc;
            arc.addCentredArc(cx, cy, r, r, 0.0f, startA, valA, true);
            g.setColour((masterExpOn && slotOn) ? pal.oledAccent : pal.wellTextDim);
            g.strokePath(arc, juce::PathStrokeType(4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Pointer
        const float angleFromRight = valA - juce::MathConstants<float>::halfPi;
        g.setColour(pal.wellText);
        g.drawLine(cx, cy, cx + std::cos(angleFromRight) * (r - 5.0f),
                   cy + std::sin(angleFromRight) * (r - 5.0f), 2.0f);

        // Numeric 0-127 readout box
        const auto readout = juce::Rectangle<int>(static_cast<int>(cx + r + 14.0f),
                                                  static_cast<int>(cy - 14.0f), 46, 28);
        Ui::drawPanel(g, readout, pal.well.brighter(0.05f), pal.hairline, 6.0f);
        Ui::drawText(g, juce::String(ccVal), readout, juce::Justification::centred,
                     Ui::monoFont(13.0f, juce::Font::bold), pal.oledAccent);
    }
}

} // namespace Melodify
