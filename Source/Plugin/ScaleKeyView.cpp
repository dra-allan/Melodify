#include "ScaleKeyView.h"
#include "MelodifyParameters.h"
#include "MelodifyTheme.h"

#include <cmath>

namespace Melodify
{

namespace
{
constexpr float kWheelOuterR = 114.0f;
constexpr float kWheelInnerR = 44.0f;
} // namespace

ScaleKeyView::ScaleKeyView(MelodifyAudioProcessor& p, const MelodifyLookAndFeel& lnf)
    : processor(p), lookAndFeel(lnf)
{
    singInButton.setClickingTogglesState(true);
    singInButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    singInButton.onClick = [this]
    {
        singInActive = singInButton.getToggleState();
        if (singInActive)
        {
            processor.resetObservedPitchMask();
            singInButton.setButtonText("Listening for Notes...");
        }
        else
        {
            singInButton.setButtonText("Sing in Notes");
        }
        repaint();
    };
    addAndMakeVisible(singInButton);

    resetButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    resetButton.onClick = [this]
    {
        setIntParameter(ParameterIDs::scaleRoot, 9); // A
        setIntParameter(ParameterIDs::scaleType, static_cast<int>(ScaleType::Minor));
        processor.setCustomScaleMask(ScaleEngine::getScaleMask(ScaleType::Minor, 9));
        processor.resetObservedPitchMask();
        repaint();
    };
    addAndMakeVisible(resetButton);

    scaleLockButton.setClickingTogglesState(true);
    scaleLockButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    addAndMakeVisible(scaleLockButton);
    scaleLockAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.getAPVTS(), ParameterIDs::scaleLock, scaleLockButton);

    for (int i = 0; i < 12; ++i)
        keyBox.addItem(ScaleEngine::pitchClassName(i), i + 1);
    addAndMakeVisible(keyBox);
    keyAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.getAPVTS(), ParameterIDs::scaleRoot, keyBox);

    for (int i = 0; i < static_cast<int>(ScaleType::Count); ++i)
        scaleBox.addItem(ScaleEngine::scaleTypeName(static_cast<ScaleType>(i)), i + 1);
    addAndMakeVisible(scaleBox);
    scaleAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.getAPVTS(), ParameterIDs::scaleType, scaleBox);

    chordsButton.setClickingTogglesState(true);
    chordsButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    addAndMakeVisible(chordsButton);
    chordsAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.getAPVTS(), ParameterIDs::chordEnable, chordsButton);

    for (int i = 0; i < static_cast<int>(ChordMode::Count); ++i)
        chordModeBox.addItem(ScaleEngine::chordModeName(static_cast<ChordMode>(i)), i + 1);
    addAndMakeVisible(chordModeBox);
    chordModeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.getAPVTS(), ParameterIDs::chordMode, chordModeBox);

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

    setupSlider(stickinessSlider, 0.0, 100.0, 1.0, 70.0,
                "Scale quantization stickiness (0-100%).");
    stickinessAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.getAPVTS(), ParameterIDs::scaleStickiness, stickinessSlider);

    setupSlider(tuningSlider, 430.0, 450.0, 0.5, 440.0,
                "Concert A4 reference tuning (430-450 Hz).");
    tuningAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.getAPVTS(), ParameterIDs::referenceTuningHz, tuningSlider);

    ScaleEngine::suggestScales(0, suggested);
}

ScaleKeyView::~ScaleKeyView()
{
    tuningAttachment.reset();
    stickinessAttachment.reset();
    chordModeAttachment.reset();
    chordsAttachment.reset();
    scaleAttachment.reset();
    keyAttachment.reset();
    scaleLockAttachment.reset();
}

void ScaleKeyView::setTelemetry(const LiveTelemetry& telemetry)
{
    live = telemetry;
    ScaleEngine::suggestScales(processor.getObservedPitchMask(), suggested);
    repaint();
}

float ScaleKeyView::parameterValue(const char* id, float fallback) const
{
    if (auto* value = processor.getAPVTS().getRawParameterValue(id))
        return value->load();
    return fallback;
}

void ScaleKeyView::setIntParameter(const char* id, int plainValue)
{
    if (auto* param = processor.getAPVTS().getParameter(id))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(plainValue)));
        param->endChangeGesture();
    }
}

int ScaleKeyView::hitTestWheelWedge(juce::Point<float> pos) const
{
    const auto c = wheelBounds.getCentre();
    const float dx = pos.x - c.x;
    const float dy = pos.y - c.y;
    const float dist = std::hypot(dx, dy);
    if (dist < kWheelInnerR || dist > kWheelOuterR)
        return -1;

    // 0 rad = top (-pi/2), clockwise 30 deg per wedge
    float angle = std::atan2(dy, dx) + juce::MathConstants<float>::halfPi
                + juce::MathConstants<float>::twoPi / 24.0f;
    while (angle < 0.0f)
        angle += juce::MathConstants<float>::twoPi;
    while (angle >= juce::MathConstants<float>::twoPi)
        angle -= juce::MathConstants<float>::twoPi;

    const int wedge = static_cast<int>(angle / (juce::MathConstants<float>::twoPi / 12.0f));
    return juce::jlimit(0, 11, wedge);
}

int ScaleKeyView::hitTestSuggestedRow(juce::Point<int> pos) const
{
    for (int i = 0; i < 4; ++i)
    {
        if (suggestedRowBounds[static_cast<size_t>(i)].contains(pos))
            return i;
    }
    return -1;
}

void ScaleKeyView::mouseDown(const juce::MouseEvent& e)
{
    const int wedge = hitTestWheelWedge(e.position);
    if (wedge >= 0)
    {
        if (e.mods.isShiftDown() || e.mods.isRightButtonDown())
        {
            setIntParameter(ParameterIDs::scaleRoot, wedge);
        }
        else
        {
            const uint16_t currentMask = processor.getActiveScaleMask();
            const int rootPc = juce::roundToInt(parameterValue(ParameterIDs::scaleRoot, 9.0f));
            if (wedge != rootPc)
            {
                const uint16_t toggled = static_cast<uint16_t>(currentMask ^ (1u << wedge));
                processor.setCustomScaleMask(toggled);
                setIntParameter(ParameterIDs::scaleType, static_cast<int>(ScaleType::Custom));
            }
        }
        repaint();
        return;
    }

    const int row = hitTestSuggestedRow(e.getPosition());
    if (row >= 0)
    {
        const auto& m = suggested[static_cast<size_t>(row)];
        setIntParameter(ParameterIDs::scaleRoot, m.rootPc);
        setIntParameter(ParameterIDs::scaleType, static_cast<int>(m.type));
        repaint();
    }
}

void ScaleKeyView::resized()
{
    auto deck = getLocalBounds().reduced(14);
    const int gap = 12;
    const int leftW = juce::roundToInt(deck.getWidth() * 0.42f);

    leftPanelBounds = deck.removeFromLeft(leftW);
    deck.removeFromLeft(gap);
    rightPanelBounds = deck;

    leftContentBounds = leftPanelBounds.reduced(16, 15);
    auto left = leftContentBounds;
    left.removeFromTop(42); // header + subtitle

    auto bottomBtns = left.removeFromBottom(32);
    resetButton.setBounds(bottomBtns.removeFromRight(78));
    bottomBtns.removeFromRight(8);
    singInButton.setBounds(bottomBtns);

    left.removeFromBottom(8);
    const float side = static_cast<float>(juce::jmin(left.getWidth(), left.getHeight()));
    wheelBounds = juce::Rectangle<float>(side, side).withCentre(left.getCentre().toFloat());

    // Right panel
    rightContentBounds = rightPanelBounds.reduced(16, 15);
    auto right = rightContentBounds;
    right.removeFromTop(28); // header

    auto topRow1 = right.removeFromTop(28);
    scaleLockButton.setBounds(topRow1.removeFromLeft(96));
    topRow1.removeFromLeft(8);
    keyBox.setBounds(topRow1.removeFromLeft(74));
    topRow1.removeFromLeft(8);
    scaleBox.setBounds(topRow1);

    right.removeFromTop(8);
    auto topRow2 = right.removeFromTop(28);
    chordsButton.setBounds(topRow2.removeFromLeft(96));
    topRow2.removeFromLeft(8);
    chordModeBox.setBounds(topRow2);

    right.removeFromTop(12);
    slidersWellBounds = right.removeFromTop(68);
    auto wellInner = slidersWellBounds.reduced(12, 8);
    const int halfW = (wellInner.getWidth() - 16) / 2;
    auto sLeft = wellInner.removeFromLeft(halfW);
    wellInner.removeFromLeft(16);
    auto sRight = wellInner;
    stickinessSlider.setBounds(sLeft.withTrimmedTop(20));
    tuningSlider.setBounds(sRight.withTrimmedTop(20));

    right.removeFromTop(14);
    right.removeFromTop(18); // "SUGGESTED SCALES" header

    for (int i = 0; i < 4; ++i)
    {
        suggestedRowBounds[static_cast<size_t>(i)] = right.removeFromTop(34);
        right.removeFromTop(6);
    }
}

void ScaleKeyView::paint(juce::Graphics& g)
{
    const auto& pal = lookAndFeel.getPalette();
    const int rootPc = juce::roundToInt(parameterValue(ParameterIDs::scaleRoot, 9.0f));
    const auto type = static_cast<ScaleType>(
        juce::roundToInt(parameterValue(ParameterIDs::scaleType, 2.0f)));
    const uint16_t mask = processor.getActiveScaleMask();
    const uint16_t observed = processor.getObservedPitchMask();
    const int activeLivePc = live.note >= 0 ? ((live.note % 12) + 12) % 12 : -1;

    // --------------------------------------------------------- left panel --
    Ui::drawPanel(g, leftPanelBounds, pal.panel, pal.hairline);
    const juce::String badge = juce::String(ScaleEngine::pitchClassName(rootPc)) + " "
                             + juce::String(ScaleEngine::scaleTypeName(type)).toUpperCase();
    Ui::drawPanelHeader(g, leftContentBounds, "Scale Wheel", pal.accent, badge, false, pal);
    Ui::drawText(g, "Click wedges to toggle degrees; Shift-click sets root.",
                 {leftContentBounds.getX(), leftContentBounds.getY() + 22, leftContentBounds.getWidth(), 16},
                 juce::Justification::centredLeft, Ui::sansFont(11.0f), pal.textDim);

    // 12-note chromatic wheel
    const auto c = wheelBounds.getCentre();
    const float sliceAngle = juce::MathConstants<float>::twoPi / 12.0f;

    g.setColour(pal.well);
    g.fillEllipse(c.x - kWheelOuterR - 6.0f, c.y - kWheelOuterR - 6.0f,
                  (kWheelOuterR + 6.0f) * 2.0f, (kWheelOuterR + 6.0f) * 2.0f);
    g.setColour(pal.hairline);
    g.drawEllipse(c.x - kWheelOuterR - 6.0f, c.y - kWheelOuterR - 6.0f,
                  (kWheelOuterR + 6.0f) * 2.0f, (kWheelOuterR + 6.0f) * 2.0f, 1.2f);

    for (int i = 0; i < 12; ++i)
    {
        const float startA = -juce::MathConstants<float>::halfPi + (static_cast<float>(i) - 0.5f) * sliceAngle;
        const float endA = startA + sliceAngle;
        const float midA = (startA + endA) * 0.5f;

        juce::Path wedge;
        wedge.addPieSegment(c.x - kWheelOuterR, c.y - kWheelOuterR,
                            kWheelOuterR * 2.0f, kWheelOuterR * 2.0f,
                            startA + 0.015f, endA - 0.015f, kWheelInnerR / kWheelOuterR);

        const bool isRoot = (i == rootPc);
        const bool inScale = (mask & (1u << i)) != 0;
        bool isLive = (i == activeLivePc);
        if (!isLive && live.chordCount > 1)
        {
            for (int c = 0; c < live.chordCount; ++c)
            {
                const int cn = live.chordNotes[static_cast<size_t>(c)];
                if (cn >= 0 && ((cn % 12) + 12) % 12 == i)
                {
                    isLive = true;
                    break;
                }
            }
        }
        const bool isObs = singInActive && ((observed & (1u << i)) != 0);

        juce::Colour fill = pal.well;
        if (isRoot)
            fill = pal.accent;
        else if (inScale)
            fill = pal.accent.withAlpha(0.32f);
        else
            fill = pal.well.brighter(0.06f);

        if (isLive)
            fill = fill.brighter(0.28f);

        g.setColour(fill);
        g.fillPath(wedge);
        g.setColour(isLive ? pal.oledAccent : (isObs ? pal.green : pal.hairline));
        g.strokePath(wedge, juce::PathStrokeType(isLive || isObs ? 2.2f : 1.1f));

        const float labelR = (kWheelOuterR + kWheelInnerR) * 0.52f;
        const float lx = c.x + std::cos(midA) * labelR;
        const float ly = c.y + std::sin(midA) * labelR;
        const juce::Colour txtCol = isRoot ? pal.onAccent
                                           : (inScale ? pal.wellText : pal.wellTextDim);
        Ui::drawText(g, ScaleEngine::pitchClassName(i),
                     {static_cast<int>(lx - 14.0f), static_cast<int>(ly - 8.0f), 28, 16},
                     juce::Justification::centred,
                     Ui::monoFont(inScale ? 11.0f : 10.0f, isRoot ? juce::Font::bold : juce::Font::plain),
                     txtCol);
    }

    // Center hub
    g.setColour(pal.well);
    g.fillEllipse(c.x - kWheelInnerR, c.y - kWheelInnerR, kWheelInnerR * 2.0f, kWheelInnerR * 2.0f);
    g.setColour(pal.hairline);
    g.drawEllipse(c.x - kWheelInnerR, c.y - kWheelInnerR, kWheelInnerR * 2.0f, kWheelInnerR * 2.0f, 1.5f);

    const bool showChord = live.chordCount > 1;
    const juce::String hubTitle = showChord
        ? juce::String(ScaleEngine::identifyChordName(live.chordNotes.data(), live.chordCount))
        : (juce::String(ScaleEngine::pitchClassName(rootPc)) + " "
           + juce::String(ScaleEngine::scaleTypeName(type)).substring(0, 3));
    const juce::String hubSub = showChord
        ? "ACTIVE CHORD"
        : (juce::String(ScaleEngine::countNotesInMask(mask)) + " NOTES");
    Ui::drawText(g, hubTitle,
                 {static_cast<int>(c.x - kWheelInnerR), static_cast<int>(c.y - 18.0f),
                  static_cast<int>(kWheelInnerR * 2.0f), 22},
                 juce::Justification::centred, Ui::displayFont(showChord ? 15.0f : 17.0f), pal.oledAccent);
    Ui::drawText(g, hubSub,
                 {static_cast<int>(c.x - kWheelInnerR), static_cast<int>(c.y + 4.0f),
                  static_cast<int>(kWheelInnerR * 2.0f), 14},
                 juce::Justification::centred, Ui::monoFont(8.5f), pal.wellTextDim);

    // -------------------------------------------------------- right panel --
    Ui::drawPanel(g, rightPanelBounds, pal.panel, pal.hairline);
    Ui::drawPanelHeader(g, rightContentBounds, "Scale & Tuning Controls",
                        pal.green, "HARMONY", false, pal);

    // Stickiness & Tuning well
    Ui::drawPanel(g, slidersWellBounds, pal.well, pal.hairline, 8.0f);
    {
        auto wellInner = slidersWellBounds.reduced(12, 8);
        const int halfW = (wellInner.getWidth() - 16) / 2;
        auto sLeft = wellInner.removeFromLeft(halfW);
        wellInner.removeFromLeft(16);
        auto sRight = wellInner;

        const int stickPct = juce::roundToInt(parameterValue(ParameterIDs::scaleStickiness, 70.0f));
        Ui::drawText(g, "STICKINESS", sLeft.withHeight(14),
                     juce::Justification::centredLeft, Ui::tracked(Ui::monoFont(8.5f), 0.12f), pal.wellTextDim);
        Ui::drawText(g, juce::String(stickPct) + "%", sLeft.withHeight(14),
                     juce::Justification::centredRight, Ui::monoFont(10.0f), pal.oledAccent);

        const float a4Hz = parameterValue(ParameterIDs::referenceTuningHz, 440.0f);
        Ui::drawText(g, "REFERENCE TUNING", sRight.withHeight(14),
                     juce::Justification::centredLeft, Ui::tracked(Ui::monoFont(8.5f), 0.10f), pal.wellTextDim);
        Ui::drawText(g, juce::String(a4Hz, 1) + " Hz", sRight.withHeight(14),
                     juce::Justification::centredRight, Ui::monoFont(10.0f), pal.oledAccent);
    }

    // Suggested Scales header
    const auto hdrY = slidersWellBounds.getBottom() + 14;
    Ui::drawText(g, "SUGGESTED SCALES (CLICK TO APPLY)",
                 {rightContentBounds.getX(), hdrY, rightContentBounds.getWidth() - 80, 14},
                 juce::Justification::centredLeft, Ui::tracked(Ui::monoFont(8.5f), 0.12f), pal.outline);
    Ui::drawText(g, "MATCH %",
                 {rightContentBounds.getRight() - 80, hdrY, 80, 14},
                 juce::Justification::centredRight, Ui::tracked(Ui::monoFont(8.5f), 0.12f), pal.outline);

    for (int i = 0; i < 4; ++i)
    {
        const auto& rowR = suggestedRowBounds[static_cast<size_t>(i)];
        const auto& m = suggested[static_cast<size_t>(i)];
        const bool selected = (m.rootPc == rootPc && m.type == type);

        Ui::drawPanel(g, rowR,
                      selected ? pal.panelHigh : pal.panelLow,
                      selected ? pal.accent : pal.hairline, 6.0f);

        auto inner = rowR.reduced(12, 0);
        const auto pctCol = m.matchPercent >= 95 ? pal.green : (selected ? pal.accentBright : pal.textDim);
        Ui::drawText(g, juce::String(m.matchPercent) + "%", inner.removeFromLeft(44),
                     juce::Justification::centredLeft, Ui::monoFont(11.0f, juce::Font::bold), pctCol);

        const juce::String name = juce::String(ScaleEngine::pitchClassName(m.rootPc)) + " "
                                + ScaleEngine::scaleTypeName(m.type);
        Ui::drawText(g, name, inner.removeFromLeft(150),
                     juce::Justification::centredLeft, Ui::sansFont(12.5f, juce::Font::bold), pal.text);

        Ui::drawText(g, ScaleEngine::formatScaleNotes(m.mask, m.rootPc), inner,
                     juce::Justification::centredRight, Ui::monoFont(10.0f),
                     selected ? pal.accentBright : pal.outline);
    }
}

} // namespace Melodify
