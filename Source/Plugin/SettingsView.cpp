#include "SettingsView.h"
#include "MelodifyParameters.h"
#include "MelodifyTheme.h"

#include <algorithm>
#include <cmath>

namespace Melodify
{

SettingsView::SettingsView(MelodifyAudioProcessor& p,
                           const MelodifyLookAndFeel& lnf,
                           std::function<void(SkinId)> onSkinChanged)
    : processor(p),
      lookAndFeel(lnf),
      onSkinChangedCallback(std::move(onSkinChanged))
{
    // --- Skin selector ---
    const auto& palettes = getAllSkinPalettes();
    for (int i = 0; i < static_cast<int>(palettes.size()); ++i)
        skinBox.addItem(palettes[static_cast<size_t>(i)].name, i + 1);
    skinBox.setSelectedId(static_cast<int>(lookAndFeel.getSkin()) + 1, juce::dontSendNotification);
    skinBox.onChange = [this]
    {
        const auto skin = skinFromIndex(skinBox.getSelectedId() - 1);
        if (onSkinChangedCallback)
            onSkinChangedCallback(skin);
    };
    addAndMakeVisible(skinBox);

    // --- Live engine (DSP vs neural) ---
    liveEngineBox.addItem("Low latency (DSP)", 1);
    liveEngineBox.addItem("Neural - Basic Pitch", 2);
    liveEngineBox.setTooltip("Live note engine. DSP reacts instantly; Basic Pitch is a neural model with better polyphony but a short detection delay.");
    liveEngineBox.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    liveEngineAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.getAPVTS(), ParameterIDs::engineMode, liveEngineBox);
    addAndMakeVisible(liveEngineBox);

    // --- Offline model (dropped files / take import) ---
    offlineModelBox.addItem("Auto", 1);
    offlineModelBox.addItem("Basic Pitch", 2);
    offlineModelBox.addItem("Piano", 3);
    offlineModelBox.addItem("Guitar", 4);
    offlineModelBox.addItem("Demucs + Basic Pitch", 5);
    offlineModelBox.addItem("Voice (fast)", 6);
    offlineModelBox.setTooltip("Voice (fast) is tuned for short vocal melodies. Basic Pitch and instrument models analyze files offline; Demucs separates stems and takes longer.");
    offlineModelBox.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    offlineModelAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.getAPVTS(), ParameterIDs::offlineModel, offlineModelBox);
    addAndMakeVisible(offlineModelBox);

    auto configureSlider = [this](juce::Slider& s, double min, double max,
                                  double step, double def, const juce::String& tip)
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

    configureSlider(minFreqSlider, 40.0, 200.0, 1.0, 65.0,
                    "Minimum detectable vocal pitch (Hz).");
    minFreqAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.getAPVTS(), ParameterIDs::minFrequency, minFreqSlider);

    configureSlider(maxFreqSlider, 800.0, 2000.0, 1.0, 1100.0,
                    "Maximum detectable vocal pitch (Hz).");
    maxFreqAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.getAPVTS(), ParameterIDs::maxFrequency, maxFreqSlider);

    configureSlider(midiChannelSlider, 1.0, 16.0, 1.0, 1.0,
                    "MIDI output channel (1-16).");
    midiChannelAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.getAPVTS(), ParameterIDs::midiChannel, midiChannelSlider);

    configureSlider(noteOnSlider, 5.0, 100.0, 1.0, 25.0,
                    "Stable pitch hold required before Note-On (ms).");
    noteOnAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.getAPVTS(), ParameterIDs::noteOnThresholdMs, noteOnSlider);

    configureSlider(noteOffSlider, 20.0, 500.0, 1.0, 80.0,
                    "Unvoiced hold before Note-Off (ms).");
    noteOffAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.getAPVTS(), ParameterIDs::noteOffThresholdMs, noteOffSlider);

    configureSlider(minLenSlider, 10.0, 200.0, 1.0, 30.0,
                    "Minimum emitted note duration (ms).");
    minLenAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.getAPVTS(), ParameterIDs::minNoteDurationMs, minLenSlider);

    configureSlider(velocitySensSlider, 0.10, 2.0, 0.01, 1.0,
                    "Velocity response multiplier.");
    velocitySensAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.getAPVTS(), ParameterIDs::velocitySensitivity, velocitySensSlider);

    // --- Calibration Wizard buttons ---
    auto addStepButton = [this](juce::TextButton& btn, WizardStep step)
    {
        btn.setClickingTogglesState(false);
        btn.setMouseCursor(juce::MouseCursor::PointingHandCursor);
        btn.onClick = [this, step] { setStep(step); };
        addAndMakeVisible(btn);
    };
    addStepButton(step1Button, WizardStep::GainStage);
    addStepButton(step2Button, WizardStep::PitchRange);
    addStepButton(step3Button, WizardStep::NoiseFloor);

    autoTrimButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    autoTrimButton.onClick = [this] { autoTrimGain(); };
    addChildComponent(autoTrimButton);

    rangeCaptureToggle.setClickingTogglesState(true);
    rangeCaptureToggle.setToggleState(true, juce::dontSendNotification);
    rangeCaptureToggle.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    rangeCaptureToggle.onClick = [this]
    {
        rangeCaptureActive = rangeCaptureToggle.getToggleState();
        rangeCaptureToggle.setButtonText(rangeCaptureActive ? "Capturing..." : "Capture Paused");
    };
    addChildComponent(rangeCaptureToggle);

    rangeResetButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    rangeResetButton.onClick = [this]
    {
        capturedMinHz = 0.0f;
        capturedMaxHz = 0.0f;
        capturedMinNote = -1;
        capturedMaxNote = -1;
        wizardStatusText = "Range reset. Sing low and high notes.";
        repaint();
    };
    addChildComponent(rangeResetButton);

    rangeApplyButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    rangeApplyButton.onClick = [this] { applyCapturedPitchRange(); };
    addChildComponent(rangeApplyButton);

    noiseMeasureButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    noiseMeasureButton.onClick = [this] { startNoiseFloorMeasurement(); };
    addChildComponent(noiseMeasureButton);

    backButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    backButton.onClick = [this]
    {
        if (currentStep == WizardStep::PitchRange)
            setStep(WizardStep::GainStage);
        else if (currentStep == WizardStep::NoiseFloor)
            setStep(WizardStep::PitchRange);
    };
    addAndMakeVisible(backButton);

    nextButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    nextButton.setToggleState(true, juce::dontSendNotification);
    nextButton.onClick = [this]
    {
        if (currentStep == WizardStep::GainStage)
            setStep(WizardStep::PitchRange);
        else if (currentStep == WizardStep::PitchRange)
            setStep(WizardStep::NoiseFloor);
        else
            applyNoiseFloorGate();
    };
    addAndMakeVisible(nextButton);

    setStep(WizardStep::GainStage);
}

SettingsView::~SettingsView()
{
    velocitySensAttachment.reset();
    minLenAttachment.reset();
    noteOffAttachment.reset();
    noteOnAttachment.reset();
    midiChannelAttachment.reset();
    maxFreqAttachment.reset();
    minFreqAttachment.reset();
}

void SettingsView::syncSkinSelection(SkinId skin)
{
    const int targetId = static_cast<int>(skin) + 1;
    if (skinBox.getSelectedId() != targetId)
        skinBox.setSelectedId(targetId, juce::dontSendNotification);
}

float SettingsView::parameterValue(const char* id, float fallback) const
{
    if (auto* value = processor.getAPVTS().getRawParameterValue(id))
        return value->load();
    return fallback;
}

void SettingsView::setParameterValue(const char* id, float plainValue)
{
    if (auto* param = processor.getAPVTS().getParameter(id))
    {
        const float norm = param->convertTo0to1(plainValue);
        param->beginChangeGesture();
        param->setValueNotifyingHost(norm);
        param->endChangeGesture();
    }
}

void SettingsView::setStep(WizardStep step)
{
    currentStep = step;
    step1Button.setToggleState(step == WizardStep::GainStage, juce::dontSendNotification);
    step2Button.setToggleState(step == WizardStep::PitchRange, juce::dontSendNotification);
    step3Button.setToggleState(step == WizardStep::NoiseFloor, juce::dontSendNotification);

    autoTrimButton.setVisible(step == WizardStep::GainStage);

    rangeCaptureToggle.setVisible(step == WizardStep::PitchRange);
    rangeResetButton.setVisible(step == WizardStep::PitchRange);
    rangeApplyButton.setVisible(step == WizardStep::PitchRange);

    noiseMeasureButton.setVisible(step == WizardStep::NoiseFloor);

    backButton.setEnabled(step != WizardStep::GainStage);
    if (step == WizardStep::GainStage)
        nextButton.setButtonText("Next: Pitch Range");
    else if (step == WizardStep::PitchRange)
        nextButton.setButtonText("Next: Noise Floor");
    else
        nextButton.setButtonText("Apply & Finish");

    wizardStatusText.clear();
    repaint();
}

void SettingsView::setTelemetry(const LiveTelemetry& telemetry)
{
    live = telemetry;
    updateWizardFromTelemetry();
    repaint();
}

void SettingsView::updateWizardFromTelemetry()
{
    if (currentStep == WizardStep::PitchRange && rangeCaptureActive
        && live.note >= 0 && live.frequency > 35.0f && live.frequency < 2100.0f)
    {
        if (capturedMinHz <= 0.0f || live.frequency < capturedMinHz)
        {
            capturedMinHz = live.frequency;
            capturedMinNote = live.note;
        }
        if (capturedMaxHz <= 0.0f || live.frequency > capturedMaxHz)
        {
            capturedMaxHz = live.frequency;
            capturedMaxNote = live.note;
        }
    }

    if (measuringNoise)
    {
        peakNoiseRms = juce::jmax(peakNoiseRms, live.rms);
        peakNoiseConfidence = juce::jmax(peakNoiseConfidence, live.confidence);
        if (++noiseTicksCollected >= kNoiseMeasureTicks)
        {
            measuringNoise = false;
            noiseMeasured = true;
            noiseMeasureButton.setEnabled(true);
            noiseMeasureButton.setButtonText("Re-Measure (1.5s)");
            const float recommended = juce::jlimit(0.35f, 0.85f, peakNoiseConfidence + 0.10f);
            wizardStatusText = "Ambient measured. Suggested gate: "
                             + juce::String(juce::roundToInt(recommended * 100.0f)) + "%";
        }
    }
}

void SettingsView::autoTrimGain()
{
    if (live.rms < 1.0e-5f)
    {
        wizardStatusText = "Sing or hum first so Auto-Trim can measure level.";
        repaint();
        return;
    }

    const float currentDb = 20.0f * std::log10(live.rms);
    const float currentGain = parameterValue(ParameterIDs::inputGainDb, 0.0f);
    // Target -12 dB inside the -18..-6 dB window.
    const float delta = -12.0f - currentDb;
    const float newGain = juce::jlimit(-24.0f, 24.0f,
                                       std::round((currentGain + delta) * 2.0f) * 0.5f);
    setParameterValue(ParameterIDs::inputGainDb, newGain);
    wizardStatusText = "Input Gain set to "
                     + (newGain > 0.0f ? juce::String("+") : juce::String())
                     + juce::String(newGain, 1) + " dB.";
    repaint();
}

void SettingsView::applyCapturedPitchRange()
{
    if (capturedMinHz <= 0.0f || capturedMaxHz <= 0.0f)
    {
        wizardStatusText = "Sing at least one low and high note before applying.";
        repaint();
        return;
    }

    const float newMin = juce::jlimit(40.0f, 200.0f, std::floor(capturedMinHz * 0.85f));
    const float newMax = juce::jlimit(800.0f, 2000.0f, std::ceil(capturedMaxHz * 1.15f));
    setParameterValue(ParameterIDs::minFrequency, newMin);
    setParameterValue(ParameterIDs::maxFrequency, newMax);
    wizardStatusText = "Applied pitch range: " + juce::String(juce::roundToInt(newMin))
                     + " - " + juce::String(juce::roundToInt(newMax)) + " Hz.";
    repaint();
}

void SettingsView::startNoiseFloorMeasurement()
{
    measuringNoise = true;
    noiseMeasured = false;
    noiseTicksCollected = 0;
    peakNoiseRms = 0.0f;
    peakNoiseConfidence = 0.0f;
    noiseMeasureButton.setEnabled(false);
    noiseMeasureButton.setButtonText("Measuring...");
    wizardStatusText = "Stay quiet for 1.5 seconds...";
    repaint();
}

void SettingsView::applyNoiseFloorGate()
{
    if (!noiseMeasured)
    {
        startNoiseFloorMeasurement();
        return;
    }

    const float recommended = juce::jlimit(0.35f, 0.85f, peakNoiseConfidence + 0.10f);
    const float rounded = std::round(recommended * 100.0f) / 100.0f;
    setParameterValue(ParameterIDs::confidenceThreshold, rounded);
    wizardStatusText = "Confidence gate set to "
                     + juce::String(juce::roundToInt(rounded * 100.0f)) + "%.";
    repaint();
}

void SettingsView::resized()
{
    auto deck = getLocalBounds().reduced(14);
    const int gap = 12;
    const int leftW = juce::roundToInt(deck.getWidth() * 0.42f);

    leftPanelBounds = deck.removeFromLeft(leftW);
    deck.removeFromLeft(gap);
    rightPanelBounds = deck;

    leftContentBounds = leftPanelBounds.reduced(16, 15);
    auto left = leftContentBounds;
    left.removeFromTop(28); // panel header

    const int colGap = 12;

    // Skin row spanning both columns
    left.removeFromTop(12);
    skinBox.setBounds(left.removeFromTop(24));
    left.removeFromTop(10);

    // Engine selectors, side by side
    auto engineRow = left.removeFromTop(38);
    auto engineLeftCol = engineRow.removeFromLeft((engineRow.getWidth() - colGap) / 2);
    engineRow.removeFromLeft(colGap);
    liveEngineBox.setBounds(engineLeftCol.withTrimmedTop(14).withHeight(24));
    offlineModelBox.setBounds(engineRow.withTrimmedTop(14).withHeight(24));
    left.removeFromTop(12);

    // Status blocks pinned to the bottom of the panel
    auto statusArea = left.removeFromBottom(80);
    neuralStatusBounds = statusArea.removeFromTop(38);
    statusArea.removeFromTop(8);
    midiStatusBounds = statusArea;

    // Sliders in two columns so the extra engine controls still fit
    auto grid = left;
    auto colA = grid.removeFromLeft((grid.getWidth() - colGap) / 2);
    grid.removeFromLeft(colGap);
    auto colB = grid;

    juce::Slider* sliderGrid[7] = { &minFreqSlider, &maxFreqSlider, &midiChannelSlider,
                                    &noteOnSlider, &noteOffSlider, &minLenSlider,
                                    &velocitySensSlider };

    for (int i = 0; i < 7; ++i)
    {
        auto& column = (i % 2 == 0) ? colA : colB;
        column.removeFromTop(14); // label + value painted above
        sliderGrid[i]->setBounds(column.removeFromTop(17));
        column.removeFromTop(8);
    }

    // Right column: Calibration Wizard
    rightContentBounds = rightPanelBounds.reduced(16, 15);
    auto right = rightContentBounds;
    right.removeFromTop(28); // header

    auto tabsRow = right.removeFromTop(32);
    const int tabW = (tabsRow.getWidth() - 16) / 3;
    step1Button.setBounds(tabsRow.removeFromLeft(tabW));
    tabsRow.removeFromLeft(8);
    step2Button.setBounds(tabsRow.removeFromLeft(tabW));
    tabsRow.removeFromLeft(8);
    step3Button.setBounds(tabsRow);

    right.removeFromTop(12);
    auto footerRow = right.removeFromBottom(32);
    backButton.setBounds(footerRow.removeFromLeft(96));
    nextButton.setBounds(footerRow.removeFromRight(176));

    right.removeFromBottom(12);
    wizardWellBounds = right;

    auto wellInner = wizardWellBounds.reduced(16, 16);
    autoTrimButton.setBounds(wellInner.getX(), wellInner.getBottom() - 30, 148, 30);

    auto step2Btns = wellInner.withTop(wellInner.getBottom() - 30);
    rangeCaptureToggle.setBounds(step2Btns.removeFromLeft(126));
    step2Btns.removeFromLeft(8);
    rangeResetButton.setBounds(step2Btns.removeFromLeft(78));
    rangeApplyButton.setBounds(step2Btns.removeFromRight(120));

    noiseMeasureButton.setBounds(wellInner.getX(), wellInner.getBottom() - 30, 176, 30);
}

void SettingsView::paint(juce::Graphics& g)
{
    const auto& pal = lookAndFeel.getPalette();

    // --------------------------------------------------------- left panel --
    Ui::drawPanel(g, leftPanelBounds, pal.panel, pal.hairline);
    Ui::drawPanelHeader(g, leftContentBounds, "Engine & Appearance", pal.accent, "APVTS", false, pal);

    auto drawControlLabel = [&](const juce::Component& c, const juce::String& label,
                                const juce::String& valueText)
    {
        const auto b = c.getBounds();
        const auto row = juce::Rectangle<int>(b.getX(), b.getY() - 14, b.getWidth(), 13);
        Ui::drawText(g, label, row, juce::Justification::centredLeft,
                     Ui::tracked(Ui::monoFont(8.5f), 0.12f), pal.outline);
        if (valueText.isNotEmpty())
            Ui::drawText(g, valueText, row, juce::Justification::centredRight,
                         Ui::monoFont(9.5f), pal.text);
    };

    drawControlLabel(skinBox, "HARDWARE SKIN", "");
    drawControlLabel(liveEngineBox, "LIVE ENGINE", "");
    drawControlLabel(offlineModelBox, "OFFLINE MODEL", "");
    drawControlLabel(minFreqSlider, "MIN PITCH",
                     juce::String(juce::roundToInt(parameterValue(ParameterIDs::minFrequency, 65.0f))) + " Hz");
    drawControlLabel(maxFreqSlider, "MAX PITCH",
                     juce::String(juce::roundToInt(parameterValue(ParameterIDs::maxFrequency, 1100.0f))) + " Hz");
    drawControlLabel(midiChannelSlider, "MIDI CHANNEL",
                     "CH " + juce::String(juce::roundToInt(parameterValue(ParameterIDs::midiChannel, 1.0f))).paddedLeft('0', 2));
    drawControlLabel(noteOnSlider, "ON HOLD",
                     juce::String(juce::roundToInt(parameterValue(ParameterIDs::noteOnThresholdMs, 25.0f))) + " ms");
    drawControlLabel(noteOffSlider, "OFF HOLD",
                     juce::String(juce::roundToInt(parameterValue(ParameterIDs::noteOffThresholdMs, 80.0f))) + " ms");
    drawControlLabel(minLenSlider, "MIN NOTE LENGTH",
                     juce::String(juce::roundToInt(parameterValue(ParameterIDs::minNoteDurationMs, 30.0f))) + " ms");
    drawControlLabel(velocitySensSlider, "VELOCITY SENSITIVITY",
                     juce::String(parameterValue(ParameterIDs::velocitySensitivity, 1.0f), 2) + "x");

    // Neural engine status
    Ui::drawPanel(g, neuralStatusBounds, pal.well, pal.hairline, 6.0f);
    {
        const bool neuralOn = processor.isNeuralEngineActive();
        Ui::drawText(g, "NEURAL ENGINE", neuralStatusBounds.reduced(10, 0).removeFromTop(15),
                     juce::Justification::centredLeft,
                     Ui::tracked(Ui::monoFont(8.0f), 0.12f), pal.outline);
        Ui::drawText(g, processor.getNeuralStatusText(),
                     neuralStatusBounds.reduced(10, 0).withTrimmedTop(15),
                     juce::Justification::centredLeft,
                     Ui::monoFont(9.5f), neuralOn ? pal.green : pal.wellTextDim);
    }

    // Virtual MIDI Port / Host status box
    Ui::drawPanel(g, midiStatusBounds, pal.well, pal.hairline, 6.0f);
    const bool standalone = juce::PluginHostType::getPluginLoadedAs()
                            == juce::AudioProcessor::wrapperType_Standalone;
    Ui::drawText(g, "MIDI OUTPUT", midiStatusBounds.reduced(10, 0),
                 juce::Justification::centredLeft, Ui::sansFont(11.0f, juce::Font::bold), pal.wellText);
    Ui::drawText(g, standalone ? "VIRTUAL PORT ENABLED" : "HOST MIDI ROUTING",
                 midiStatusBounds.reduced(10, 0),
                 juce::Justification::centredRight,
                 Ui::tracked(Ui::monoFont(8.5f), 0.08f), pal.green);

    // -------------------------------------------------------- right panel --
    Ui::drawPanel(g, rightPanelBounds, pal.panel, pal.hairline);
    Ui::drawPanelHeader(g, rightContentBounds, "Voice Calibration Wizard",
                        pal.green, "3-STEP SETUP", false, pal);

    // Dark OLED Calibration Well
    Ui::drawPanel(g, wizardWellBounds, pal.well, pal.hairline, 8.0f);
    auto well = wizardWellBounds.reduced(16, 16);

    if (currentStep == WizardStep::GainStage)
    {
        const float db = 20.0f * std::log10(juce::jmax(live.rms, 1.0e-6f));
        const bool inTarget = db >= -18.0f && db <= -6.0f;
        const bool clipping = db > -3.0f;
        const auto dbText = live.rms < 1.0e-5f ? "-" + Ui::infin() + " dB"
                                               : juce::String(db, 1) + " dB";
        const auto dbCol = clipping ? pal.red : (inTarget ? pal.green : pal.oledAccent);

        Ui::drawText(g, "Sing at normal volume",
                     {well.getX(), well.getY(), well.getWidth() - 100, 26},
                     juce::Justification::centredLeft, Ui::displayFont(21.0f), pal.wellText);
        Ui::drawText(g, dbText,
                     {well.getRight() - 100, well.getY(), 100, 26},
                     juce::Justification::centredRight, Ui::monoFont(17.0f, juce::Font::bold), dbCol);

        Ui::drawText(g, "Keep your vocal peak inside the green target zone (-18 to -6 dB).",
                     {well.getX(), well.getY() + 28, well.getWidth(), 18},
                     juce::Justification::centredLeft, Ui::sansFont(12.0f), pal.wellTextDim);

        // Target meter (-48 dB to 0 dB)
        const auto meterRect = juce::Rectangle<int>(well.getX(), well.getY() + 72, well.getWidth(), 34);
        const auto mf = meterRect.toFloat();
        g.setColour(pal.well.brighter(0.06f));
        g.fillRoundedRectangle(mf, 6.0f);
        g.setColour(pal.hairline);
        g.drawRoundedRectangle(mf, 6.0f, 1.0f);

        auto xForDb = [&](float targetDb)
        {
            const float norm = (juce::jlimit(-48.0f, 0.0f, targetDb) + 48.0f) / 48.0f;
            return mf.getX() + norm * mf.getWidth();
        };

        const float tLeft = xForDb(-18.0f);
        const float tRight = xForDb(-6.0f);
        g.setColour(pal.green.withAlpha(0.18f));
        g.fillRect(tLeft, mf.getY() + 1.0f, tRight - tLeft, mf.getHeight() - 2.0f);
        g.setColour(pal.green);
        g.drawLine(tLeft, mf.getY(), tLeft, mf.getBottom(), 1.5f);
        g.drawLine(tRight, mf.getY(), tRight, mf.getBottom(), 1.5f);

        const float clipLeft = xForDb(-3.0f);
        g.setColour(pal.red.withAlpha(0.20f));
        g.fillRect(clipLeft, mf.getY() + 1.0f, mf.getRight() - clipLeft, mf.getHeight() - 2.0f);
        g.setColour(pal.red);
        g.drawLine(clipLeft, mf.getY(), clipLeft, mf.getBottom(), 1.5f);

        const float fillNorm = (juce::jlimit(-48.0f, 0.0f, db) + 48.0f) / 48.0f;
        if (fillNorm > 0.01f)
        {
            auto fill = mf.reduced(3.0f, 6.0f);
            fill.setWidth(juce::jmax(4.0f, fill.getWidth() * fillNorm));
            g.setColour(clipping ? pal.red : (inTarget ? pal.green : pal.accent));
            g.fillRoundedRectangle(fill, 4.0f);
        }

        const int labelsY = meterRect.getBottom() + 8;
        Ui::drawText(g, "-48 dB", {well.getX(), labelsY, 80, 14},
                     juce::Justification::centredLeft, Ui::monoFont(9.0f), pal.wellTextDim);
        Ui::drawText(g, "TARGET (-18 to -6 dB)", {well.getX() + 80, labelsY, well.getWidth() - 160, 14},
                     juce::Justification::centred, Ui::monoFont(9.0f), pal.green);
        Ui::drawText(g, "CLIP 0 dB", {well.getRight() - 90, labelsY, 90, 14},
                     juce::Justification::centredRight, Ui::monoFont(9.0f), pal.red);
    }
    else if (currentStep == WizardStep::PitchRange)
    {
        Ui::drawText(g, "Sing your lowest -> highest note",
                     {well.getX(), well.getY(), well.getWidth(), 26},
                     juce::Justification::centredLeft, Ui::displayFont(21.0f), pal.wellText);
        Ui::drawText(g, "Sing your lowest comfortable note, then glide up to your highest.",
                     {well.getX(), well.getY() + 28, well.getWidth(), 18},
                     juce::Justification::centredLeft, Ui::sansFont(12.0f), pal.wellTextDim);

        auto cards = juce::Rectangle<int>(well.getX(), well.getY() + 64, well.getWidth(), 116);
        auto lowCard = cards.removeFromLeft((cards.getWidth() - 12) / 2);
        cards.removeFromLeft(12);
        auto highCard = cards;

        auto drawRangeCard = [&](juce::Rectangle<int> card, const juce::String& title,
                                 int midiNote, float hz)
        {
            Ui::drawPanel(g, card, pal.well.brighter(0.06f), pal.oledAccent.withAlpha(0.65f), 8.0f);
            auto inner = card.reduced(14, 12);
            Ui::drawText(g, title, inner.removeFromTop(14), juce::Justification::centredLeft,
                         Ui::tracked(Ui::monoFont(9.0f), 0.12f), pal.oledAccent);
            Ui::drawText(g, Ui::noteName(midiNote), inner.removeFromTop(48),
                         juce::Justification::centredLeft, Ui::displayFont(36.0f), pal.wellText);
            Ui::drawText(g, hz > 0.0f ? juce::String(hz, 1) + " Hz" : "waiting for voice...",
                         inner, juce::Justification::centredLeft,
                         Ui::monoFont(11.0f), pal.wellTextDim);
        };

        drawRangeCard(lowCard, "LOWEST NOTE", capturedMinNote, capturedMinHz);
        drawRangeCard(highCard, "HIGHEST NOTE", capturedMaxNote, capturedMaxHz);
    }
    else
    {
        const float noiseDb = 20.0f * std::log10(juce::jmax(peakNoiseRms, 1.0e-6f));
        const auto noiseDbText = peakNoiseRms < 1.0e-5f ? "-" + Ui::infin() + " dB"
                                                        : juce::String(noiseDb, 1) + " dB";

        Ui::drawText(g, "Stay quiet",
                     {well.getX(), well.getY(), well.getWidth() - 110, 26},
                     juce::Justification::centredLeft, Ui::displayFont(21.0f), pal.wellText);
        Ui::drawText(g, noiseDbText,
                     {well.getRight() - 110, well.getY(), 110, 26},
                     juce::Justification::centredRight, Ui::monoFont(17.0f, juce::Font::bold), pal.oledAccent);

        Ui::drawText(g, "Measures room ambient noise to prevent ghost notes on silence.",
                     {well.getX(), well.getY() + 28, well.getWidth(), 18},
                     juce::Justification::centredLeft, Ui::sansFont(12.0f), pal.wellTextDim);

        const float progress = measuringNoise
            ? static_cast<float>(noiseTicksCollected) / static_cast<float>(kNoiseMeasureTicks)
            : (noiseMeasured ? 1.0f : 0.0f);
        Ui::drawMeterBar(g, {well.getX(), well.getY() + 74, well.getWidth(), 12}, progress, pal);

        const int peakConfPct = juce::roundToInt(peakNoiseConfidence * 100.0f);
        const float recGate = juce::jlimit(0.55f, 0.92f, peakNoiseConfidence + 0.12f);
        const int recPct = juce::roundToInt(recGate * 100.0f);
        const juce::String summary = noiseMeasured
            ? "Peak room confidence: " + juce::String(peakConfPct) + "%   |   Recommended Gate: " + juce::String(recPct) + "%"
            : (measuringNoise ? "Sampling room floor..." : "Click Measure Room, stay silent, then Apply & Finish.");
        Ui::drawText(g, summary, {well.getX(), well.getY() + 100, well.getWidth(), 20},
                     juce::Justification::centredLeft, Ui::monoFont(10.5f), pal.wellTextDim);
    }

    if (wizardStatusText.isNotEmpty())
    {
        Ui::drawText(g, wizardStatusText,
                     {well.getX(), well.getBottom() - 56, well.getWidth(), 18},
                     juce::Justification::centredLeft, Ui::monoFont(10.0f), pal.oledAccent);
    }
}

} // namespace Melodify
