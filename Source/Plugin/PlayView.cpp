#include "PlayView.h"
#include "Harmony/ScaleEngine.h"
#include "MelodifyTheme.h"

#include <cmath>

namespace Melodify
{

namespace
{
struct DeckPanels
{
    juce::Rectangle<int> left, centre, right;
};

DeckPanels computeDeckPanels(juce::Rectangle<int> localBounds)
{
    auto deck = localBounds.reduced(14, 10);
    const int gap = 12;
    const int sideWidth = juce::jmax(206, juce::roundToInt(deck.getWidth() * 0.24f));

    DeckPanels panels;
    panels.left = deck.removeFromLeft(sideWidth);
    deck.removeFromLeft(gap);
    panels.right = deck.removeFromRight(sideWidth);
    deck.removeFromRight(gap);
    panels.centre = deck;
    return panels;
}

constexpr int kSensitivityKnobSize = 78;

struct InputPanelLayout
{
    juce::Rectangle<int> content;
    int sourceY = 0;
    int levelY = 0;
    int gainY = 0;
    int transposeY = 0;
    int cleanupY = 0;
    int loadBtnY = 0;
    int statusY = 0;
};

InputPanelLayout computeInputPanelLayout(juce::Rectangle<int> localBounds)
{
    InputPanelLayout layout;
    layout.content = computeDeckPanels(localBounds).left.reduced(16, 14);
    const int top = layout.content.getY();
    layout.sourceY    = top + 26;
    layout.levelY     = layout.sourceY + 44;
    layout.gainY      = layout.levelY + 64;
    layout.transposeY = layout.gainY + 44;
    layout.cleanupY   = layout.transposeY + 44;
    layout.loadBtnY   = layout.cleanupY + 44;
    layout.statusY    = layout.content.getBottom() - 16;
    return layout;
}
} // namespace

PlayView::PlayView(MelodifyAudioProcessor& p, const MelodifyLookAndFeel& lnf)
    : processor(p), lookAndFeel(lnf)
{
    sourceBox.addItem("Voice (Hum / Sing)", 1);
    sourceBox.addItem("Instrument (Mono)", 2);
    sourceBox.addItem("Poly / Chords", 3);
    sourceBox.setTooltip("Input Mode: Voice for singing/humming, Instrument for guitar/bass/flute, Poly / Chords for piano or guitar chords.");
    addAndMakeVisible(sourceBox);
    sourceAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.getAPVTS(), ParameterIDs::sourceMode, sourceBox);

    offlineEngineBox.addItem("Auto", 1); offlineEngineBox.addItem("Basic Pitch", 2);
    offlineEngineBox.addItem("Piano", 3); offlineEngineBox.addItem("Guitar", 4);
    offlineEngineBox.addItem("Demucs", 5); offlineEngineBox.addItem("Voice (fast)", 6);
    offlineEngineBox.setTooltip("Audio-to-MIDI model. Voice (fast) is best for sung melodies; guitar and mix models take longer.");
    if (auto* model = processor.getAPVTS().getRawParameterValue(ParameterIDs::offlineModel))
        offlineEngineBox.setSelectedId(static_cast<int>(model->load()) + 1, juce::dontSendNotification);
    offlineEngineBox.onChange = [this] { if (auto* param = processor.getAPVTS().getParameter(ParameterIDs::offlineModel)) param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(offlineEngineBox.getSelectedId() - 1))); };
    addAndMakeVisible(offlineEngineBox);

    loadAudioButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    loadAudioButton.setTooltip("Load or drop a WAV/AIFF/MP3 sample to auto-detect its Key and export a draggable MIDI take.");
    loadAudioButton.onClick = [this] { openAudioFileChooser(); };
    addAndMakeVisible(loadAudioButton);

    sensitivityKnob.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    sensitivityKnob.setRotaryParameters(juce::MathConstants<float>::pi * 1.15f,
                                        juce::MathConstants<float>::pi * 2.85f, true);
    sensitivityKnob.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    sensitivityKnob.setRange(0.10, 0.28, 0.001);
    sensitivityKnob.setDoubleClickReturnValue(true, 0.17);
    sensitivityKnob.setMouseDragSensitivity(180);
    sensitivityKnob.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    sensitivityKnob.setTooltip("Pitch Sensitivity: Turn right for quiet/earphone mics or breathy singing; turn left for strict studio vocals.");
    addAndMakeVisible(sensitivityKnob);
    sensitivityAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.getAPVTS(), ParameterIDs::sensitivity, sensitivityKnob);

    auto configureHorizontalSlider = [](juce::Slider& slider, double min, double max,
                                        double step, double defaultVal, const juce::String& tip)
    {
        slider.setSliderStyle(juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        slider.setRange(min, max, step);
        slider.setDoubleClickReturnValue(true, defaultVal);
        slider.setMouseCursor(juce::MouseCursor::PointingHandCursor);
        slider.setTooltip(tip);
        slider.setSliderSnapsToMousePosition(false);
    };

    configureHorizontalSlider(
        gainSlider, -24.0, 24.0, 0.5, 0.0,
        "Input Gain: Boost quiet earphone/phone mics (+6 to +18 dB) so soft humming triggers reliably.");
    addAndMakeVisible(gainSlider);
    gainAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.getAPVTS(), ParameterIDs::inputGainDb, gainSlider);

    configureHorizontalSlider(
        gateSlider, 0.0, 1.0, 0.01, 0.60,
        "Confidence Gate: Minimum pitch certainty required to trigger a note. Lower for soft vocals, raise to reject room noise.");
    gateSlider.setName("gate");
    addAndMakeVisible(gateSlider);
    gateAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.getAPVTS(), ParameterIDs::confidenceThreshold, gateSlider);

    configureHorizontalSlider(
        transposeSlider, -24, 24, 1, 0,
        "Transpose: Shift output MIDI notes up or down by semitones (-24 to +24). Double-click to reset.");
    addAndMakeVisible(transposeSlider);
    transposeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.getAPVTS(), ParameterIDs::transpose, transposeSlider);

    configureHorizontalSlider(
        ghostCleanupSlider, 0.0, 100.0, 1.0, 50.0,
        "Ghost Cleanup: 0% keeps raw detail & ghost notes; 100% removes short/unstable ghost notes for cleaner MIDI.");
    addAndMakeVisible(ghostCleanupSlider);
    ghostCleanupAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.getAPVTS(), ParameterIDs::ghostCleanup, ghostCleanupSlider);

    resetKeyButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    resetKeyButton.setTooltip("Reject & Reset Auto-Detected Key: Clear key history so it re-detects from scratch.");
    resetKeyButton.onClick = [this]
    {
        processor.resetKeyDetector();
        applyKeyButton.setButtonText("Detecting Key...");
    };
    addAndMakeVisible(resetKeyButton);

    applyKeyButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    applyKeyButton.setTooltip("Auto-Detected Key: Click to lock Scale Lock to the detected key of your voice or dropped sample.");
    applyKeyButton.onClick = [this]
    {
        const auto dk = processor.getDetectedKey();
        if (!dk.valid)
            return;

        auto setParam = [this](const char* id, float val)
        {
            if (auto* param = processor.getAPVTS().getParameter(id))
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost(param->convertTo0to1(val));
                param->endChangeGesture();
            }
        };
        setParam(ParameterIDs::scaleRoot, static_cast<float>(dk.rootPc));
        setParam(ParameterIDs::scaleType, static_cast<float>(static_cast<int>(dk.type)));
        setParam(ParameterIDs::scaleLock, 1.0f);
    };
    addAndMakeVisible(applyKeyButton);

    scaleLockButton.setClickingTogglesState(true);
    scaleLockButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    scaleLockButton.setTooltip("Scale Lock: Snap off-key sung notes automatically into the chosen Key & Scale.");
    addAndMakeVisible(scaleLockButton);
    scaleLockAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.getAPVTS(), ParameterIDs::scaleLock, scaleLockButton);

    for (int i = 0; i < 12; ++i)
        keyBox.addItem(ScaleEngine::pitchClassName(i), i + 1);
    keyBox.setTooltip("Musical Key root (C through B).");
    addAndMakeVisible(keyBox);
    keyAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.getAPVTS(), ParameterIDs::scaleRoot, keyBox);

    for (int i = 0; i < static_cast<int>(ScaleType::Count); ++i)
        scaleBox.addItem(ScaleEngine::scaleTypeName(static_cast<ScaleType>(i)), i + 1);
    scaleBox.setTooltip("Scale type used for Scale Lock and diatonic chord building.");
    addAndMakeVisible(scaleBox);
    scaleAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.getAPVTS(), ParameterIDs::scaleType, scaleBox);

    chordsButton.setClickingTogglesState(true);
    chordsButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    chordsButton.setTooltip("Chords: Turn a single sung note into a full chord (both live MIDI and dragged take export!).");
    addAndMakeVisible(chordsButton);
    chordsAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.getAPVTS(), ParameterIDs::chordEnable, chordsButton);

    for (int i = 0; i < static_cast<int>(ChordMode::Count); ++i)
        chordModeBox.addItem(ScaleEngine::chordModeName(static_cast<ChordMode>(i)), i + 1);
    chordModeBox.setTooltip("Chord Voicing: Choose Triads, 7ths, Sus4, Add9, Power 5th, Octave, or Adv Spread.");
    addAndMakeVisible(chordModeBox);
    chordModeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.getAPVTS(), ParameterIDs::chordMode, chordModeBox);

    voiceLeadButton.setClickingTogglesState(true);
    voiceLeadButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    voiceLeadButton.setTooltip("Voice Lead / Invert: Keep chords inverted in the same octave zone across a progression.");
    addAndMakeVisible(voiceLeadButton);
    voiceLeadAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.getAPVTS(), ParameterIDs::chordVoiceLead, voiceLeadButton);

    velSensButton.setClickingTogglesState(true);
    velSensButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    velSensButton.setTooltip("Velocity Sensitivity: ON = dynamic loudness; OFF = fixed output velocity.");
    addAndMakeVisible(velSensButton);
    velSensAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.getAPVTS(), ParameterIDs::velocityEnable, velSensButton);

    configureHorizontalSlider(
        fixedVelSlider, 1.0, 127.0, 1.0, 100.0,
        "Fixed Velocity (1-127): Used when Vel Sens is OFF.");
    addAndMakeVisible(fixedVelSlider);
    fixedVelAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.getAPVTS(), ParameterIDs::fixedVelocity, fixedVelSlider);
}

PlayView::~PlayView()
{
    fixedVelAttachment.reset();
    velSensAttachment.reset();
    voiceLeadAttachment.reset();
    chordModeAttachment.reset();
    chordsAttachment.reset();
    scaleAttachment.reset();
    keyAttachment.reset();
    scaleLockAttachment.reset();
    ghostCleanupAttachment.reset();
    gainAttachment.reset();
    transposeAttachment.reset();
    gateAttachment.reset();
    sensitivityAttachment.reset();
    sourceAttachment.reset();
}

bool PlayView::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (const auto& f : files)
    {
        const auto ext = juce::File(f).getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".mp3" || ext == ".flac")
            return true;
    }
    return false;
}

void PlayView::filesDropped(const juce::StringArray& files, int, int)
{
    fileDragOver = false;
    for (const auto& path : files)
    {
        if (isInterestedInFileDrag({ path }))
        {
            processor.queueAudioFileTranscription(juce::File(path));
            break;
        }
    }
    repaint();
}

void PlayView::openAudioFileChooser()
{
    fileChooser = std::make_unique<juce::FileChooser>(
        "Select an audio loop or vocal sample...",
        juce::File::getSpecialLocation(juce::File::userDesktopDirectory),
        "*.wav;*.aif;*.aiff;*.mp3;*.flac");

    juce::Component::SafePointer<PlayView> safeThis(this);
    fileChooser->launchAsync(juce::FileBrowserComponent::openMode
                               | juce::FileBrowserComponent::canSelectFiles,
                           [safeThis](const juce::FileChooser& fc)
                           {
                               const auto f = fc.getResult();
                               if (safeThis != nullptr && f.existsAsFile())
                                   safeThis->processor.queueAudioFileTranscription(f);
                           });
}

void PlayView::setTelemetry(const LiveTelemetry& telemetry)
{
    live = telemetry;

    const auto dk = processor.getDetectedKey();
    if (dk.valid)
    {
        const juce::String label = "Key: " + juce::String(ScaleEngine::pitchClassName(dk.rootPc))
                                 + " " + (dk.type == ScaleType::Major ? "Maj" : "Min")
                                 + " (" + juce::String(dk.confidencePercent) + "%)";
        if (applyKeyButton.getButtonText() != label)
            applyKeyButton.setButtonText(label);
    }
    else
    {
        if (applyKeyButton.getButtonText() != "Detecting Key...")
            applyKeyButton.setButtonText("Detecting Key...");
    }

    repaint();
}

float PlayView::parameterValue(const char* id, float fallback) const
{
    if (auto* value = processor.getAPVTS().getRawParameterValue(id))
        return value->load();
    return fallback;
}

juce::Rectangle<int> PlayView::sensitivityKnobBounds() const
{
    const auto right = computeDeckPanels(getLocalBounds()).right.reduced(16, 14);
    const int knobY = right.getBottom() - 34 - kSensitivityKnobSize;
    return juce::Rectangle<int>(right.getCentreX() - kSensitivityKnobSize / 2,
                                knobY, kSensitivityKnobSize, kSensitivityKnobSize);
}

void PlayView::resized()
{
    sensitivityKnob.setBounds(sensitivityKnobBounds());

    auto centre = computeDeckPanels(getLocalBounds()).centre.reduced(18, 14);
    resetKeyButton.setBounds(centre.getRight() - 22, centre.getY() - 2, 22, 22);
    applyKeyButton.setBounds(centre.getRight() - 166, centre.getY() - 2, 140, 22);

    const auto meterArea = centre.removeFromBottom(44);
    gateSlider.setBounds(meterArea);

    centre.removeFromBottom(6);
    auto harmonyStrip = centre.removeFromBottom(24);
    scaleLockButton.setBounds(harmonyStrip.removeFromLeft(46));
    harmonyStrip.removeFromLeft(4);
    keyBox.setBounds(harmonyStrip.removeFromLeft(50));
    harmonyStrip.removeFromLeft(4);
    scaleBox.setBounds(harmonyStrip.removeFromLeft(98));
    harmonyStrip.removeFromLeft(6);
    chordsButton.setBounds(harmonyStrip.removeFromLeft(52));
    harmonyStrip.removeFromLeft(4);
    voiceLeadButton.setBounds(harmonyStrip.removeFromRight(48));
    harmonyStrip.removeFromRight(4);
    chordModeBox.setBounds(harmonyStrip);

    const auto right = computeDeckPanels(getLocalBounds()).right.reduced(16, 14);
    const int velRowY = right.getY() + 206;
    velSensButton.setBounds(right.getX(), velRowY, 68, 20);
    fixedVelSlider.setBounds(right.getX() + 74, velRowY, right.getWidth() - 74, 20);

    const auto inputLayout = computeInputPanelLayout(getLocalBounds());
    sourceBox.setBounds(inputLayout.content.getX(), inputLayout.sourceY + 14,
                        inputLayout.content.getWidth(), 24);
    gainSlider.setBounds(inputLayout.content.getX(), inputLayout.gainY + 14,
                         inputLayout.content.getWidth(), 20);
    transposeSlider.setBounds(inputLayout.content.getX(), inputLayout.transposeY + 14,
                              inputLayout.content.getWidth(), 20);
    ghostCleanupSlider.setBounds(inputLayout.content.getX(), inputLayout.cleanupY + 14,
                                 inputLayout.content.getWidth(), 20);
    auto loadRow = inputLayout.content.withY(inputLayout.loadBtnY).withHeight(26);
    offlineEngineBox.setBounds(loadRow.removeFromLeft((loadRow.getWidth() - 6) / 2));
    loadRow.removeFromLeft(6);
    loadAudioButton.setBounds(loadRow);
}

void PlayView::paint(juce::Graphics& g)
{
    const auto& pal = lookAndFeel.getPalette();
    const auto panels = computeDeckPanels(getLocalBounds());
    const auto leftPanel = panels.left;
    const auto centrePanel = panels.centre;
    const auto rightPanel = panels.right;

    // --------------------------------------------------------- input panel --
    Ui::drawPanel(g, leftPanel, pal.panel, fileDragOver ? pal.oledAccent : pal.hairline);
    const auto inputLayout = computeInputPanelLayout(getLocalBounds());
    auto left = inputLayout.content;

    Ui::drawPanelHeader(g, left, "Input", pal.green, "MONO / POLY", false, pal);

    Ui::drawText(g, "SOURCE MODE", {left.getX(), inputLayout.sourceY, left.getWidth(), 12},
                 juce::Justification::centredLeft,
                 Ui::tracked(Ui::monoFont(8.5f), 0.14f), pal.outline);

    Ui::drawText(g, "INPUT LEVEL", {left.getX(), inputLayout.levelY, left.getWidth(), 12},
                 juce::Justification::centredLeft,
                 Ui::tracked(Ui::monoFont(8.5f), 0.14f), pal.outline);

    const float db = 20.0f * std::log10(juce::jmax(live.rms, 1.0e-6f));
    const auto levelText = live.rms < 1.0e-5f ? "-" + Ui::infin() + " dB"
                                              : juce::String(db, 1) + " dB";
    Ui::drawText(g, levelText, {left.getX(), inputLayout.levelY + 12, left.getWidth(), 24},
                 juce::Justification::centredLeft, Ui::monoFont(19.0f), pal.text);

    Ui::drawMeterBar(g, {left.getX(), inputLayout.levelY + 40, left.getWidth(), 9},
                     (juce::jlimit(-60.0f, 0.0f, db) + 60.0f) / 60.0f, pal);

    const float gainDb = parameterValue(ParameterIDs::inputGainDb, 0.0f);
    const juce::String gainText = (gainDb > 0.0f ? "+" : "") + juce::String(gainDb, 1) + " dB";
    Ui::drawText(g, "INPUT GAIN", {left.getX(), inputLayout.gainY, left.getWidth(), 12},
                 juce::Justification::centredLeft,
                 Ui::tracked(Ui::monoFont(8.5f), 0.14f), pal.outline);
    Ui::drawText(g, gainText, {left.getX(), inputLayout.gainY, left.getWidth(), 12},
                 juce::Justification::centredRight, Ui::monoFont(10.0f), pal.text);

    const int transpose = juce::roundToInt(parameterValue(ParameterIDs::transpose, 0.0f));
    const juce::String transposeText = transpose == 0 ? "0"
        : (transpose > 0 ? "+" + juce::String(transpose) : juce::String(transpose));
    Ui::drawText(g, "TRANSPOSE", {left.getX(), inputLayout.transposeY, left.getWidth(), 12},
                 juce::Justification::centredLeft,
                 Ui::tracked(Ui::monoFont(8.5f), 0.12f), pal.outline);
    Ui::drawText(g, transposeText + " st", {left.getX(), inputLayout.transposeY, left.getWidth(), 12},
                 juce::Justification::centredRight, Ui::monoFont(10.0f), pal.text);

    const int cleanupPct = juce::roundToInt(parameterValue(ParameterIDs::ghostCleanup, 50.0f));
    Ui::drawText(g, "GHOST CLEANUP", {left.getX(), inputLayout.cleanupY, left.getWidth(), 12},
                 juce::Justification::centredLeft,
                 Ui::tracked(Ui::monoFont(8.5f), 0.12f), pal.outline);
    Ui::drawText(g, juce::String(cleanupPct) + "%", {left.getX(), inputLayout.cleanupY, left.getWidth(), 12},
                 juce::Justification::centredRight, Ui::monoFont(10.0f), pal.text);

    const int statusY = inputLayout.statusY;
    Ui::drawLed(g, static_cast<float>(left.getX() + 4), static_cast<float>(statusY + 7),
                live.rms > 0.0025f, pal, 3.5f);
    const auto importState = processor.getOfflineImportState();
    juce::String status = fileDragOver ? "DROP AUDIO FILE"
        : (live.rms > 0.0025f ? "SIGNAL" : "SILENCE");
    juce::Colour statusColour = fileDragOver ? pal.oledAccent
        : (live.rms > 0.0025f ? pal.green : pal.outline);
    if (importState == MelodifyAudioProcessor::OfflineImportState::processing)
    {
        status = "ANALYZING AUDIO...";
        statusColour = pal.accentBright;
    }
    else if (importState == MelodifyAudioProcessor::OfflineImportState::complete)
    {
        status = "MIDI READY - DRAG TAKE";
        statusColour = pal.green;
    }
    else if (importState == MelodifyAudioProcessor::OfflineImportState::noNotes)
    {
        status = "NO NOTES FOUND - TRY ANOTHER MODE";
        statusColour = pal.accentBright;
    }
    else if (importState == MelodifyAudioProcessor::OfflineImportState::failed)
    {
        status = "AUDIO COULD NOT BE READ";
        statusColour = pal.accentBright;
    }

    Ui::drawText(g, status,
                 {left.getX() + 16, statusY, left.getWidth() - 16, 14},
                 juce::Justification::centredLeft,
                 Ui::tracked(Ui::monoFont(8.5f), 0.12f),
                 statusColour);

    // -------------------------------------------------------- output panel --
    Ui::drawPanel(g, rightPanel, pal.panel, pal.hairline);
    auto right = rightPanel.reduced(16, 14);

    Ui::drawPanelHeader(g, right, "Output", pal.accent, "", false, pal);
    Ui::drawLed(g, static_cast<float>(right.getRight() - 44),
                static_cast<float>(right.getY() + 7), live.midiPulse > 0.15f, pal, 3.0f);
    Ui::drawText(g, "MIDI", {right.getRight() - 34, right.getY(), 34, 18},
                 juce::Justification::centredRight,
                 Ui::tracked(Ui::monoFont(8.5f), 0.12f), pal.outline);

    const bool hasChord = live.chordCount > 1;
    const juce::String chordLabel = hasChord
        ? juce::String(ScaleEngine::identifyChordName(live.chordNotes.data(), live.chordCount))
        : Ui::noteName(live.lastNote);

    int ry = right.getY() + 30;
    Ui::drawText(g, hasChord ? "LAST CHORD" : "LAST NOTE", {right.getX(), ry, right.getWidth(), 12},
                 juce::Justification::centredLeft,
                 Ui::tracked(Ui::monoFont(8.5f), 0.16f), pal.outline);
    ry += 14;

    Ui::drawText(g, chordLabel, {right.getX(), ry, 102, 38},
                 juce::Justification::centredLeft, Ui::displayFont(hasChord ? 25.0f : 32.0f),
                 (hasChord || live.lastNote >= 0) ? pal.text : pal.outline);
    Ui::drawText(g, (hasChord || live.lastNote >= 0) ? "vel " + juce::String(live.lastVelocity) : "waiting",
                 {right.getX() + 102, ry + 10, right.getWidth() - 102, 20},
                 juce::Justification::centredLeft, Ui::monoFont(10.5f), pal.outline);
    ry += 42;

    Ui::hairline(g, right.getX(), right.getRight(), ry, pal.hairlineSoft);
    ry += 8;

    // 4 Expression mini-rings (matching Stitch Expression cards)
    Ui::drawText(g, "EXPRESSION (LIVE)", {right.getX(), ry, right.getWidth(), 12},
                 juce::Justification::centredLeft,
                 Ui::tracked(Ui::monoFont(8.0f), 0.14f), pal.outline);
    ry += 16;

    const struct { const char* label; float val; juce::Colour col; } expRings[4] = {
        { "VOL",    live.expAmplitude,  pal.green },
        { "WARM",   live.expWarmth,     pal.accent },
        { "BRIGHT", live.expBrightness, pal.oledAccent },
        { "VIB",    live.expVibrato,    pal.accentBright }
    };

    const int ringBoxW = (right.getWidth() - 8) / 2;
    const int ringBoxH = 44;
    for (int i = 0; i < 4; ++i)
    {
        const int col = i % 2;
        const int row = i / 2;
        const auto box = juce::Rectangle<int>(right.getX() + col * (ringBoxW + 8),
                                              ry + row * (ringBoxH + 6),
                                              ringBoxW, ringBoxH);
        Ui::drawPanel(g, box, pal.well, pal.hairline, 6.0f);

        const float rcx = static_cast<float>(box.getX() + 20);
        const float rcy = static_cast<float>(box.getCentreY());
        const float rad = 12.0f;

        juce::Path bgArc, valArc;
        const float startA = -juce::MathConstants<float>::halfPi;
        const float fullA = startA + juce::MathConstants<float>::twoPi;
        bgArc.addCentredArc(rcx, rcy, rad, rad, 0.0f, startA, fullA, true);
        g.setColour(pal.well.brighter(0.12f));
        g.strokePath(bgArc, juce::PathStrokeType(3.0f));

        const float v = juce::jlimit(0.0f, 1.0f, expRings[i].val);
        if (v > 0.01f)
        {
            valArc.addCentredArc(rcx, rcy, rad, rad, 0.0f,
                                 startA, startA + v * juce::MathConstants<float>::twoPi, true);
            g.setColour(expRings[i].col);
            g.strokePath(valArc, juce::PathStrokeType(3.0f,
                         juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        Ui::drawText(g, expRings[i].label,
                     {box.getX() + 36, box.getY() + 6, box.getWidth() - 40, 14},
                     juce::Justification::centredLeft, Ui::monoFont(8.5f, juce::Font::bold), pal.wellTextDim);
        Ui::drawText(g, juce::String(juce::roundToInt(v * 100.0f)) + "%",
                     {box.getX() + 36, box.getY() + 22, box.getWidth() - 40, 16},
                     juce::Justification::centredLeft, Ui::monoFont(10.5f), pal.wellText);
    }

    {
        const auto knob = sensitivityKnobBounds();
        Ui::hairline(g, right.getX(), right.getRight(), knob.getY() - 20, pal.hairlineSoft);

        Ui::drawText(g, "SENSITIVITY",
                     {right.getX(), knob.getY() - 15, right.getWidth(), 12},
                     juce::Justification::centredLeft,
                     Ui::tracked(Ui::monoFont(8.5f), 0.16f), pal.outline);

        const float threshold = parameterValue(ParameterIDs::sensitivity, 0.17f);
        const int periodicity = juce::roundToInt((1.0f - threshold) * 100.0f);
        Ui::drawText(g, juce::String(periodicity) + "%",
                     {right.getX(), knob.getBottom() + 1, right.getWidth(), 16},
                     juce::Justification::centred, Ui::monoFont(13.0f), pal.text);
        Ui::drawText(g, "MIN PERIODICITY",
                     {right.getX(), knob.getBottom() + 17, right.getWidth(), 11},
                     juce::Justification::centred,
                     Ui::tracked(Ui::monoFont(8.0f), 0.12f), pal.outline);
    }

    // --------------------------------------------------------- hero panel --
    Ui::drawPanel(g, centrePanel, pal.well, pal.hairline);
    auto centre = centrePanel.reduced(18, 14);

    {
        const float cyHdr = static_cast<float>(centre.getY() + 7);
        g.setColour(pal.oledAccent);
        g.fillEllipse(static_cast<float>(centre.getX()), cyHdr - 3.0f, 6.0f, 6.0f);
        Ui::drawText(g, "Pitch", {centre.getX() + 12, centre.getY(), 100, 18},
                     juce::Justification::centredLeft, Ui::sansFont(13.5f, juce::Font::bold), pal.wellText);
    }

    auto meterArea = centre.removeFromBottom(44);
    centre.removeFromBottom(32); // harmony strip
    auto circleArea = centre.withTrimmedTop(24).reduced(4, 2);

    const int diameter = juce::jmin(266, juce::jmin(circleArea.getWidth(), circleArea.getHeight()));
    const float cx = static_cast<float>(circleArea.getCentreX());
    const float cy = static_cast<float>(circleArea.getCentreY());
    const float outerR = static_cast<float>(diameter) * 0.5f - 8.0f;
    const float ringR  = outerR - 10.0f;
    const float wellR  = outerR - 26.0f;

    const bool voiced = live.note >= 0 || live.chordCount > 0;
    const float centsNorm = juce::jlimit(-1.0f, 1.0f, live.cents / 50.0f);
    const float compassAngle = -juce::MathConstants<float>::halfPi + centsNorm * (juce::MathConstants<float>::pi * 0.35f);

    for (int i = 0; i < 48; ++i)
    {
        const float angle = -juce::MathConstants<float>::halfPi
                          + static_cast<float>(i) * juce::MathConstants<float>::twoPi / 48.0f;
        const bool major = (i % 12) == 0;
        const float inner = outerR - (major ? 8.0f : 3.5f);
        float diff = std::abs(angle - compassAngle);
        if (diff > juce::MathConstants<float>::pi)
            diff = juce::MathConstants<float>::twoPi - diff;
        const bool litSpoke = voiced && (diff < 0.16f);
        g.setColour(litSpoke ? pal.oledAccent : pal.well.brighter(0.16f));
        g.drawLine(cx + std::cos(angle) * inner, cy + std::sin(angle) * inner,
                   cx + std::cos(angle) * outerR, cy + std::sin(angle) * outerR,
                   litSpoke ? 2.4f : (major ? 1.6f : 1.0f));
    }

    {
        juce::Path track;
        track.addCentredArc(cx, cy, ringR, ringR, 0.0f,
                            -juce::MathConstants<float>::halfPi,
                            -juce::MathConstants<float>::halfPi + juce::MathConstants<float>::twoPi,
                            true);
        g.setColour(pal.well.brighter(0.10f));
        g.strokePath(track, juce::PathStrokeType(5.0f,
                      juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float sweep = juce::jlimit(0.0f, 1.0f, live.confidence)
                          * juce::MathConstants<float>::twoPi;
        if (sweep > 0.004f)
        {
            juce::Path value;
            value.addCentredArc(cx, cy, ringR, ringR, 0.0f,
                                -juce::MathConstants<float>::halfPi,
                                -juce::MathConstants<float>::halfPi + sweep, true);
            g.setColour(live.note >= 0 ? pal.oledAccent : pal.accentDeep);
            g.strokePath(value, juce::PathStrokeType(5.0f,
                          juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    {
        juce::ColourGradient wellGrad(pal.well.brighter(0.08f), cx, cy - wellR,
                                      pal.well.darker(0.25f), cx, cy + wellR, false);
        g.setGradientFill(wellGrad);
        g.fillEllipse(cx - wellR, cy - wellR, wellR * 2.0f, wellR * 2.0f);
        g.setColour(pal.hairline);
        g.drawEllipse(cx - wellR, cy - wellR, wellR * 2.0f, wellR * 2.0f, 1.5f);
    }

    const int srcModeVal = juce::roundToInt(parameterValue(ParameterIDs::sourceMode, 0.0f));
    const bool chordsEnabled = parameterValue(ParameterIDs::chordEnable, 0.0f) >= 0.5f;
    const bool inChordDisplay = (live.chordCount > 1) || ((srcModeVal == 2 || chordsEnabled) && live.chordCount > 0);

    const juce::String statusBadge = !voiced ? "SILENT"
        : (srcModeVal == 2 ? "POLY CHORD" : (inChordDisplay ? "CHORD" : "VOICED"));
    Ui::drawText(g, statusBadge,
                 {static_cast<int>(cx - 80.0f), static_cast<int>(cy - wellR + 20.0f), 160, 12},
                 juce::Justification::centred,
                 Ui::tracked(Ui::monoFont(8.5f), 0.20f), voiced ? pal.green : pal.wellTextDim);

    if (inChordDisplay && live.chordCount > 1)
    {
        const juce::String chordName = ScaleEngine::identifyChordName(live.chordNotes.data(), live.chordCount);
        const float fontSz = chordName.length() >= 5 ? 44.0f : 52.0f;
        Ui::drawText(g, chordName,
                     {static_cast<int>(cx - wellR + 8.0f), static_cast<int>(cy - 50.0f),
                      static_cast<int>((wellR - 8.0f) * 2.0f), 68},
                     juce::Justification::centred, Ui::displayFont(fontSz), pal.oledAccent);

        juce::String notesList;
        for (int c = 0; c < live.chordCount; ++c)
        {
            if (c > 0)
                notesList += " · ";
            notesList += Ui::noteName(live.chordNotes[static_cast<size_t>(c)]);
        }
        Ui::drawText(g, notesList,
                     {static_cast<int>(cx - wellR + 10.0f), static_cast<int>(cy + 18.0f),
                      static_cast<int>((wellR - 10.0f) * 2.0f), 16},
                     juce::Justification::centred, Ui::monoFont(11.0f), pal.wellText);
    }
    else
    {
        Ui::drawText(g, Ui::noteName(live.note),
                     {static_cast<int>(cx - wellR), static_cast<int>(cy - 52.0f),
                      static_cast<int>(wellR * 2.0f), 72},
                     juce::Justification::centred, Ui::displayFont(68.0f),
                     voiced ? pal.oledAccent : pal.wellTextDim.withAlpha(0.5f));

        Ui::drawText(g, live.note >= 0 && live.frequency > 0.0f
                            ? juce::String(live.frequency, 1) + " Hz"
                            : Ui::dash() + " Hz",
                     {static_cast<int>(cx - 90.0f), static_cast<int>(cy + 18.0f), 180, 16},
                     juce::Justification::centred, Ui::monoFont(12.0f), pal.wellTextDim);
    }

    {
        const auto bar = juce::Rectangle<int>(static_cast<int>(cx) - 45,
                                              static_cast<int>(cy) + 38, 90, 4);
        g.setColour(pal.well.brighter(0.10f));
        g.fillRoundedRectangle(bar.toFloat(), 2.0f);
        const auto mid = static_cast<float>(bar.getCentreX());
        g.setColour(pal.wellTextDim.withAlpha(0.5f));
        g.drawLine(mid, static_cast<float>(bar.getY()) - 1.0f,
                   mid, static_cast<float>(bar.getBottom()) + 1.0f, 1.0f);
        const float normalised = juce::jlimit(-1.0f, 1.0f, live.cents / 50.0f);
        const float mx = mid + normalised * 41.0f;
        g.setColour(voiced ? pal.oledAccent : pal.wellTextDim);
        g.drawLine(mx, static_cast<float>(bar.getY()) - 2.5f,
                   mx, static_cast<float>(bar.getBottom()) + 2.5f, 2.0f);
        Ui::drawText(g, Ui::formatCents(live.cents),
                     {static_cast<int>(cx - 60.0f), static_cast<int>(cy + 46.0f), 120, 12},
                     juce::Justification::centred, Ui::monoFont(8.5f), pal.wellTextDim);
    }

    Ui::drawText(g, "CONFIDENCE",
                 {meterArea.getX(), meterArea.getY(), 160, 14},
                 juce::Justification::centredLeft,
                 Ui::tracked(Ui::monoFont(8.5f), 0.16f), pal.wellTextDim);
    Ui::drawText(g, juce::String(juce::roundToInt(live.confidence * 100.0f)) + "%",
                 {meterArea.getRight() - 64, meterArea.getY(), 64, 14},
                 juce::Justification::centredRight, Ui::monoFont(11.0f), pal.oledAccent);
    Ui::drawMeterBar(g, {meterArea.getX(), meterArea.getY() + 20,
                         meterArea.getWidth(), 9}, live.confidence, pal);
}

} // namespace Melodify
