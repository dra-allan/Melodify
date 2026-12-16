#include "MelodifyAudioProcessorEditor.h"
#include "MelodifyParameters.h"
#include "MelodifyTheme.h"
#include "MidiMatrixView.h"
#include "ScaleKeyView.h"
#include "SettingsView.h"
#include "TriggersView.h"
#include "TranscriptionView.h"

#include <array>
#include <cmath>

namespace Melodify
{

namespace
{
constexpr int kLogicalWidth = 980;
constexpr int kLogicalHeight = 620;

const juce::Identifier kSkinProperty { "melodifySkin" };
const juce::Identifier kScaleProperty { "melodifyUiScale" };

struct FactoryPreset
{
    const char* name;
    float minHz;
    float maxHz;
    float confidence;
    float sensitivity;
    float onMs;
    float offMs;
    float minLenMs;
    float velSens;
    float gainDb;
};

constexpr std::array<FactoryPreset, 5> kFactoryPresets = {{
    { "Default",              65.0f, 1100.0f, 0.60f, 0.170f, 25.0f,  80.0f, 30.0f, 1.00f,  0.0f },
    { "Live Vocal Set 01",    75.0f, 1100.0f, 0.62f, 0.175f, 20.0f,  75.0f, 30.0f, 1.05f,  2.0f },
    { "Earphone / Soft Hum",  75.0f, 1200.0f, 0.50f, 0.210f, 18.0f,  95.0f, 30.0f, 1.25f, 10.0f },
    { "Tight Lead",           82.0f, 1000.0f, 0.78f, 0.140f, 15.0f,  55.0f, 25.0f, 0.90f,  0.0f },
    { "Low Bass / Baritone",  45.0f,  550.0f, 0.60f, 0.175f, 30.0f, 100.0f, 40.0f, 1.00f,  3.0f }
}};

class TakeRecordButton final : public juce::Button
{
public:
    TakeRecordButton(MelodifyAudioProcessor& p, const MelodifyLookAndFeel& lnf)
        : Button("Record Take"), processor(p), lookAndFeel(lnf)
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
        const auto& pal = lookAndFeel.getPalette();
        auto r = getLocalBounds().toFloat().reduced(0.5f);
        const bool recording = processor.isTakeRecording();
        const bool armed = processor.isTakeArmed();
        const bool active = recording || armed;

        auto fill = active ? pal.accent.withAlpha(highlighted ? 0.26f : 0.18f)
                           : (highlighted ? pal.control.brighter(0.08f) : pal.control);
        if (down)
            fill = fill.darker(0.12f);

        g.setColour(fill);
        g.fillRoundedRectangle(r, 6.0f);
        g.setColour(active ? pal.accentBright : pal.hairline);
        g.drawRoundedRectangle(r, 6.0f, 1.0f);

        const float dotX = r.getX() + 12.0f;
        const float dotY = r.getCentreY();
        g.setColour(recording ? pal.accentBright : (armed ? pal.accent : pal.textDim));
        g.fillEllipse(dotX - 3.0f, dotY - 3.0f, 6.0f, 6.0f);

        const auto label = recording ? "STOP" : (armed ? "ARMED" : "REC");
        Ui::drawText(g, label,
                     { static_cast<int>(r.getX() + 22.0f), static_cast<int>(r.getY()),
                       static_cast<int>(r.getWidth() - 26.0f), static_cast<int>(r.getHeight()) },
                     juce::Justification::centredLeft,
                     Ui::tracked(Ui::monoFont(9.0f, juce::Font::bold), 0.12f),
                     active ? pal.accentBright : pal.text);
    }

private:
    MelodifyAudioProcessor& processor;
    const MelodifyLookAndFeel& lookAndFeel;
};

class TakeDragChip final : public juce::Component,
                           public juce::SettableTooltipClient
{
public:
    TakeDragChip(MelodifyAudioProcessor& p, const MelodifyLookAndFeel& lnf)
        : processor(p), lookAndFeel(lnf)
    {
    }

    void paint(juce::Graphics& g) override
    {
        const auto& pal = lookAndFeel.getPalette();
        auto r = getLocalBounds().toFloat().reduced(0.5f);
        const bool recording = processor.isTakeRecording();
        const bool armed = processor.isTakeArmed();
        const int notes = processor.getTakeNoteCount();
        const bool ready = processor.isTakeReady();

        g.setColour(ready ? pal.accentDeep.withAlpha(0.28f) : pal.well);
        g.fillRoundedRectangle(r, 6.0f);
        g.setColour(ready ? pal.accent : pal.hairline);
        g.drawRoundedRectangle(r, 6.0f, 1.0f);

        const float hx = r.getX() + 11.0f;
        const float hy = r.getCentreY();
        g.setColour(ready ? pal.oledAccent : pal.off);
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

        Ui::drawText(g, text,
                     { static_cast<int>(r.getX() + 26.0f), static_cast<int>(r.getY()),
                       static_cast<int>(r.getWidth() - 30.0f), static_cast<int>(r.getHeight()) },
                     juce::Justification::centredLeft,
                     Ui::tracked(Ui::monoFont(8.5f), 0.08f),
                     ready ? pal.oledAccent : pal.wellTextDim);
    }

    void mouseDown(const juce::MouseEvent&) override { dragStarted = false; }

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

    void mouseUp(const juce::MouseEvent&) override { dragStarted = false; }

private:
    MelodifyAudioProcessor& processor;
    const MelodifyLookAndFeel& lookAndFeel;
    bool dragStarted = false;
};
} // namespace

// ============================================================================

class MelodifyAudioProcessorEditor::ShellRoot final : public juce::Component
{
public:
    enum class Tab { Play = 0, Transcription, Triggers, ScaleKey, MidiMatrix, Settings };

    ShellRoot(MelodifyAudioProcessor& p,
              MelodifyLookAndFeel& lnf,
              std::function<void(SkinId)> onSkinChangedIn,
              std::function<void(float)> onScaleChangedIn)
        : processor(p),
          lookAndFeel(lnf),
          onSkinChanged(std::move(onSkinChangedIn)),
          onScaleChanged(std::move(onScaleChangedIn))
    {
        takeRecordButton = std::make_unique<TakeRecordButton>(processor, lookAndFeel);
        takeRecordButton->setTooltip("Record Take: Capture your sung notes or chords into a MIDI clip.");
        addAndMakeVisible(*takeRecordButton);

        takeDragChip = std::make_unique<TakeDragChip>(processor, lookAndFeel);
        takeDragChip->setTooltip("Drag Take: Drag this chip onto any DAW track to drop your recorded MIDI (including chords!).");
        addAndMakeVisible(*takeDragChip);

        autoCaptureBtn.setClickingTogglesState(true);
        autoCaptureBtn.setMouseCursor(juce::MouseCursor::PointingHandCursor);
        autoCaptureBtn.setTooltip("Auto Capture: starts a take the moment audio comes in, seals it after silence. No pre-record needed.");
        autoCaptureBtn.setToggleState(processor.isAutoCaptureEnabled(), juce::dontSendNotification);
        autoCaptureBtn.onClick = [this] { processor.setAutoCaptureEnabled(autoCaptureBtn.getToggleState()); };
        addAndMakeVisible(autoCaptureBtn);

        // Factory presets
        for (int i = 0; i < static_cast<int>(kFactoryPresets.size()); ++i)
            presetBox.addItem(kFactoryPresets[static_cast<size_t>(i)].name, i + 1);
        presetBox.setSelectedId(1, juce::dontSendNotification);
        presetBox.setTooltip("Performance presets");
        presetBox.onChange = [this]
        {
            const int idx = presetBox.getSelectedId() - 1;
            if (idx >= 0 && idx < static_cast<int>(kFactoryPresets.size()))
                applyPreset(kFactoryPresets[static_cast<size_t>(idx)]);
        };
        addAndMakeVisible(presetBox);

        // A / B compare
        slotAButton.setToggleState(true, juce::dontSendNotification);
        slotBButton.setToggleState(false, juce::dontSendNotification);
        slotAButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
        slotBButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
        slotAButton.setTooltip("Slot A");
        slotBButton.setTooltip("Slot B");
        slotAButton.onClick = [this] { switchABSlot(0); };
        slotBButton.onClick = [this] { switchABSlot(1); };
        addAndMakeVisible(slotAButton);
        addAndMakeVisible(slotBButton);

        // 5-tab bar
        auto setupTab = [this](juce::TextButton& btn, Tab tab)
        {
            btn.setMouseCursor(juce::MouseCursor::PointingHandCursor);
            btn.onClick = [this, tab] { setActiveTab(tab); };
            addAndMakeVisible(btn);
        };
        setupTab(playTabBtn, Tab::Play);
        setupTab(transcriptionTabBtn, Tab::Transcription);
        setupTab(triggersTabBtn, Tab::Triggers);
        setupTab(scaleTabBtn, Tab::ScaleKey);
        setupTab(midiTabBtn, Tab::MidiMatrix);
        setupTab(settingsTabBtn, Tab::Settings);

        // Footer quick skin + zoom selectors
        const auto& palettes = getAllSkinPalettes();
        for (int i = 0; i < static_cast<int>(palettes.size()); ++i)
            footerSkinBox.addItem(palettes[static_cast<size_t>(i)].name, i + 1);
        footerSkinBox.setSelectedId(static_cast<int>(lookAndFeel.getSkin()) + 1, juce::dontSendNotification);
        footerSkinBox.onChange = [this]
        {
            const auto skin = skinFromIndex(footerSkinBox.getSelectedId() - 1);
            if (onSkinChanged)
                onSkinChanged(skin);
        };
        addAndMakeVisible(footerSkinBox);

        footerZoomBox.addItem("75%", 75);
        footerZoomBox.addItem("90%", 90);
        footerZoomBox.addItem("100%", 100);
        footerZoomBox.addItem("115%", 115);
        footerZoomBox.addItem("125%", 125);
        footerZoomBox.setSelectedId(100, juce::dontSendNotification);
        footerZoomBox.onChange = [this]
        {
            const float s = static_cast<float>(footerZoomBox.getSelectedId()) / 100.0f;
            if (onScaleChanged)
                onScaleChanged(s);
        };
        addAndMakeVisible(footerZoomBox);

        footerMidiOutBtn.setClickingTogglesState(true);
        footerMidiOutBtn.setMouseCursor(juce::MouseCursor::PointingHandCursor);
        footerMidiOutBtn.setTooltip("MIDI Out Mute/Enable: Toggle live MIDI output to your DAW.");
        addAndMakeVisible(footerMidiOutBtn);
        footerMidiOutAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            processor.getAPVTS(), ParameterIDs::midiOutEnable, footerMidiOutBtn);

        footerAnalogBtn.setClickingTogglesState(true);
        footerAnalogBtn.setMouseCursor(juce::MouseCursor::PointingHandCursor);
        footerAnalogBtn.setTooltip("Switch between Digital Hardware and Vintage Analog Console look.");
        footerAnalogBtn.setToggleState(lookAndFeel.getSkin() == SkinId::Analog, juce::dontSendNotification);
        footerAnalogBtn.onClick = [this]
        {
            const auto targetSkin = footerAnalogBtn.getToggleState() ? SkinId::Analog : SkinId::Titanium;
            if (onSkinChanged)
                onSkinChanged(targetSkin);
        };
        addAndMakeVisible(footerAnalogBtn);

        footerPreviewBtn.setClickingTogglesState(true);
        footerPreviewBtn.setMouseCursor(juce::MouseCursor::PointingHandCursor);
        footerPreviewBtn.setTooltip("Built-in 4-Voice Preview Synth: Audition detected notes & chords directly.");
        addAndMakeVisible(footerPreviewBtn);
        footerPreviewAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            processor.getAPVTS(), ParameterIDs::previewAudio, footerPreviewBtn);

        // Views
        playView = std::make_unique<PlayView>(processor, lookAndFeel);
        addChildComponent(*playView);

        transcriptionView = std::make_unique<TranscriptionView>(processor, lookAndFeel);
        addChildComponent(*transcriptionView);

        triggersView = std::make_unique<TriggersView>(processor, lookAndFeel);
        addChildComponent(*triggersView);

        scaleView = std::make_unique<ScaleKeyView>(processor, lookAndFeel);
        addChildComponent(*scaleView);

        midiMatrixView = std::make_unique<MidiMatrixView>(processor, lookAndFeel);
        addChildComponent(*midiMatrixView);

        settingsView = std::make_unique<SettingsView>(
            processor, lookAndFeel,
            [this](SkinId skin)
            {
                if (onSkinChanged)
                    onSkinChanged(skin);
            });
        addChildComponent(*settingsView);

        setActiveTab(Tab::Play);
    }

    void setTelemetry(const LiveTelemetry& telemetry)
    {
        live = telemetry;
        if (processor.getOfflineImportState() == MelodifyAudioProcessor::OfflineImportState::processing
            && activeTab == Tab::Play)
            setActiveTab(Tab::Transcription);

        // Update live Hint Bar from hovered component tooltip
        juce::String newHint = "Tip: Enable AUTO to capture takes as you play, or press REC — hover any control for help.";
        if (auto* comp = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse())
        {
            for (juce::Component* c = comp; c != nullptr; c = c->getParentComponent())
            {
                if (auto* tc = dynamic_cast<juce::TooltipClient*>(c))
                {
                    const auto tip = tc->getTooltip();
                    if (tip.isNotEmpty())
                    {
                        newHint = tip;
                        break;
                    }
                }
            }
        }
        hintText = newHint;

        if (playView != nullptr && activeTab == Tab::Play)
            playView->setTelemetry(live);
        if (triggersView != nullptr && activeTab == Tab::Triggers)
            triggersView->refreshLive();
        if (scaleView != nullptr && activeTab == Tab::ScaleKey)
            scaleView->setTelemetry(live);
        if (midiMatrixView != nullptr && activeTab == Tab::MidiMatrix)
            midiMatrixView->setTelemetry(live);
        if (settingsView != nullptr && activeTab == Tab::Settings)
            settingsView->setTelemetry(live);
        if (takeRecordButton != nullptr)
            takeRecordButton->repaint();
        if (takeDragChip != nullptr)
            takeDragChip->repaint();
        repaint();
    }

    void syncSkin(SkinId skin)
    {
        const int targetId = static_cast<int>(skin) + 1;
        if (footerSkinBox.getSelectedId() != targetId)
            footerSkinBox.setSelectedId(targetId, juce::dontSendNotification);
        footerAnalogBtn.setToggleState(skin == SkinId::Analog, juce::dontSendNotification);
        footerAnalogBtn.setButtonText(skin == SkinId::Analog ? "Analog" : "Digital");
        if (settingsView != nullptr)
            settingsView->syncSkinSelection(skin);
        repaint();
    }

    void syncZoom(float scale)
    {
        const int pct = juce::roundToInt(scale * 100.0f);
        if (footerZoomBox.getSelectedId() != pct)
            footerZoomBox.setSelectedId(pct, juce::dontSendNotification);
    }

    void setActiveTab(Tab tab)
    {
        activeTab = tab;
        playTabBtn.setToggleState(tab == Tab::Play, juce::dontSendNotification);
        transcriptionTabBtn.setToggleState(tab == Tab::Transcription, juce::dontSendNotification);
        triggersTabBtn.setToggleState(tab == Tab::Triggers, juce::dontSendNotification);
        scaleTabBtn.setToggleState(tab == Tab::ScaleKey, juce::dontSendNotification);
        midiTabBtn.setToggleState(tab == Tab::MidiMatrix, juce::dontSendNotification);
        settingsTabBtn.setToggleState(tab == Tab::Settings, juce::dontSendNotification);

        playView->setVisible(tab == Tab::Play);
        transcriptionView->setVisible(tab == Tab::Transcription);
        triggersView->setVisible(tab == Tab::Triggers);
        scaleView->setVisible(tab == Tab::ScaleKey);
        midiMatrixView->setVisible(tab == Tab::MidiMatrix);
        settingsView->setVisible(tab == Tab::Settings);

        if (tab == Tab::Play)
            playView->setTelemetry(live);
        else if (tab == Tab::ScaleKey)
            scaleView->setTelemetry(live);
        else if (tab == Tab::MidiMatrix)
            midiMatrixView->setTelemetry(live);
        else if (tab == Tab::Settings)
            settingsView->setTelemetry(live);

        repaint();
    }

    void resized() override
    {
        auto inner = getLocalBounds().reduced(13);
        auto header = inner.removeFromTop(62);
        auto tabs = inner.removeFromTop(34);
        inner.removeFromTop(4); // header mic meter strip
        auto footer = inner.removeFromBottom(36);
        hintBarBounds = inner.removeFromBottom(22);
        deckBounds = inner;

        // Header layout
        presetBox.setBounds(header.getX() + 185, header.getCentreY() - 13, 148, 26);
        slotAButton.setBounds(header.getX() + 341, header.getCentreY() - 13, 24, 26);
        slotBButton.setBounds(header.getX() + 367, header.getCentreY() - 13, 24, 26);

        const auto pill = juce::Rectangle<int>(header.getRight() - 18 - 118,
                                               header.getCentreY() - 14, 118, 28);
        const int chipW = 196;
        const int buttonW = 86;
        const int chipX = pill.getX() - 8 - chipW;
        const int buttonX = chipX - 8 - buttonW;

        takeRecordButton->setBounds(buttonX, header.getCentreY() - 13, buttonW, 26);
        takeDragChip->setBounds(chipX, header.getCentreY() - 13, chipW, 26);
        autoCaptureBtn.setBounds(header.getX() + 404, header.getCentreY() - 13, 66, 26);

        // 6-tab bar
        int tx = tabs.getX() + 18;
        const int ty = tabs.getCentreY() - 12;
        const int th = 24;
        auto placeTab = [&](juce::TextButton& btn, int w)
        {
            btn.setBounds(tx, ty, w, th);
            tx += w + 6;
        };
        placeTab(playTabBtn, 62);
        placeTab(transcriptionTabBtn, 102);
        placeTab(triggersTabBtn, 84);
        placeTab(scaleTabBtn, 96);
        placeTab(midiTabBtn, 98);
        placeTab(settingsTabBtn, 84);

        // Footer quick controls
        footerMidiOutBtn.setBounds(footer.getX() + 14, footer.getCentreY() - 11, 72, 22);
        footerPreviewBtn.setBounds(footer.getX() + 168, footer.getCentreY() - 11, 64, 22);
        footerSkinBox.setBounds(footer.getX() + 278, footer.getCentreY() - 12, 132, 24);
        footerAnalogBtn.setBounds(footer.getX() + 414, footer.getCentreY() - 12, 62, 24);
        footerZoomBox.setBounds(footer.getX() + 516, footer.getCentreY() - 12, 70, 24);

        // Deck views
        playView->setBounds(deckBounds);
        transcriptionView->setBounds(deckBounds);
        triggersView->setBounds(deckBounds);
        scaleView->setBounds(deckBounds);
        midiMatrixView->setBounds(deckBounds);
        settingsView->setBounds(deckBounds);
    }

    void paint(juce::Graphics& g) override
    {
        const auto& pal = lookAndFeel.getPalette();
        g.fillAll(pal.bg);

        const auto chassis = getLocalBounds().reduced(12);
        const auto inner = chassis.reduced(1);

        juce::Path chassisPath;
        chassisPath.addRoundedRectangle(chassis.toFloat(), 14.0f);

        juce::ColourGradient chassisGrad(pal.chassisTop, 0.0f, static_cast<float>(chassis.getY()),
                                         pal.chassisBottom, 0.0f, static_cast<float>(chassis.getBottom()),
                                         false);
        g.setGradientFill(chassisGrad);
        g.fillPath(chassisPath);

        {
            juce::Graphics::ScopedSaveState clip(g);
            g.reduceClipRegion(chassisPath);

            Ui::drawBrushedTexture(g, inner, pal);

            auto area = inner;

            // -------------------------------------------------------- header --
            auto header = area.removeFromTop(62);
            g.setColour(pal.header);
            g.fillRect(header);
            Ui::hairline(g, header.getX(), header.getRight(), header.getBottom() - 1, pal.hairline);

            Ui::drawBrandMark(g, {header.getX() + 18, header.getY() + 18, 30, 30}, pal);

            Ui::drawText(g, "Melodify", {header.getX() + 58, header.getY() + 12, 120, 26},
                         juce::Justification::centredLeft, Ui::displayFont(22.0f), pal.text);
            Ui::drawText(g, "AUDYO MACHINE", {header.getX() + 59, header.getY() + 37, 120, 12},
                         juce::Justification::centredLeft,
                         Ui::tracked(Ui::monoFont(8.5f), 0.16f), pal.outline);

            const bool listening = live.rms > 0.0025f || live.confidence > 0.05f;
            const auto pill = juce::Rectangle<int>(header.getRight() - 18 - 118,
                                                   header.getCentreY() - 14, 118, 28);
            g.setColour(pal.panelHigh);
            g.fillRoundedRectangle(pill.toFloat(), 14.0f);
            g.setColour(pal.hairline);
            g.drawRoundedRectangle(pill.toFloat(), 14.0f, 1.0f);
            Ui::drawLed(g, static_cast<float>(pill.getX() + 15), static_cast<float>(pill.getCentreY()),
                        listening, pal, 4.0f);
            Ui::drawText(g, listening ? "listening" : "idle",
                         {pill.getX() + 26, pill.getY(), pill.getWidth() - 26, pill.getHeight()},
                         juce::Justification::centredLeft,
                         Ui::tracked(Ui::sansFont(10.5f, juce::Font::bold), 0.05f),
                         listening ? pal.text : pal.outline);

            // ----------------------------------------------------- tab strip --
            auto tabs = area.removeFromTop(34);
            g.setColour(pal.tabStrip);
            g.fillRect(tabs);
            Ui::hairline(g, tabs.getX(), tabs.getRight(), tabs.getBottom() - 1, pal.hairlineSoft);

            Ui::drawText(g, "VOICE  >  MIDI",
                         {tabs.getRight() - 170, tabs.getY(), 152, tabs.getHeight()},
                         juce::Justification::centredRight,
                         Ui::tracked(Ui::monoFont(8.5f), 0.14f), pal.outline);

            // ---------------------------------------------- header mic meter --
            auto micMeter = area.removeFromTop(4);
            g.setColour(pal.well);
            g.fillRect(micMeter);
            const float db = 20.0f * std::log10(juce::jmax(live.rms, 1.0e-6f));
            const float normLevel = (juce::jlimit(-60.0f, 0.0f, db) + 60.0f) / 60.0f;
            if (normLevel > 0.01f)
            {
                g.setColour(pal.accent);
                g.fillRect(micMeter.withWidth(juce::roundToInt(micMeter.getWidth() * normLevel)));
            }
            // Target level marker (-12 dB = 80%)
            const int targetX = micMeter.getX() + juce::roundToInt(micMeter.getWidth() * 0.80f);
            g.setColour(pal.green);
            g.fillRect(targetX, micMeter.getY(), 2, micMeter.getHeight());

            // -------------------------------------------------------- footer --
            auto footer = area.removeFromBottom(36);
            g.setColour(pal.footer);
            g.fillRect(footer);
            Ui::hairline(g, footer.getX(), footer.getRight(), footer.getY(), pal.hairline);

            const auto wrapper = juce::PluginHostType::getPluginLoadedAs();
            const bool standalone = wrapper == juce::AudioProcessor::wrapperType_Standalone;
            const bool midiOn = live.midiPulse > 0.15f;

            Ui::drawText(g, standalone ? "VIRTUAL" : "TO HOST",
                         {footer.getX() + 92, footer.getY(), 72, footer.getHeight()},
                         juce::Justification::centredLeft,
                         Ui::tracked(Ui::monoFont(8.5f), 0.10f), pal.outline);

            Ui::drawText(g, "SKIN", {footer.getX() + 236, footer.getY(), 36, footer.getHeight()},
                         juce::Justification::centredRight,
                         Ui::tracked(Ui::monoFont(8.5f), 0.10f), pal.outline);
            Ui::drawText(g, "SIZE", {footer.getX() + 478, footer.getY(), 34, footer.getHeight()},
                         juce::Justification::centredRight,
                         Ui::tracked(Ui::monoFont(8.5f), 0.10f), pal.outline);

            Ui::drawText(g, "AUDYO MACHINE  /  V2.4.1",
                         {footer.getRight() - 220, footer.getY(), 202, footer.getHeight()},
                         juce::Justification::centredRight,
                         Ui::tracked(Ui::monoFont(8.5f), 0.12f), pal.outline);

            // ------------------------------------------------------ hint bar --
            g.setColour(pal.well);
            g.fillRect(hintBarBounds);
            Ui::hairline(g, hintBarBounds.getX(), hintBarBounds.getRight(), hintBarBounds.getY(), pal.hairlineSoft);
            Ui::drawText(g, hintText, hintBarBounds.reduced(16, 0),
                         juce::Justification::centredLeft, Ui::sansFont(11.0f), pal.wellTextDim);

            // -------------------------------------------------------- screws --
            const float inset = 12.0f;
            Ui::drawScrew(g, static_cast<float>(chassis.getX()) + inset,
                          static_cast<float>(chassis.getY()) + inset, pal);
            Ui::drawScrew(g, static_cast<float>(chassis.getRight()) - inset,
                          static_cast<float>(chassis.getY()) + inset, pal);
            Ui::drawScrew(g, static_cast<float>(chassis.getX()) + inset,
                          static_cast<float>(chassis.getBottom()) - inset, pal);
            Ui::drawScrew(g, static_cast<float>(chassis.getRight()) - inset,
                          static_cast<float>(chassis.getBottom()) - inset, pal);
        }

        g.setColour(pal.hairline);
        g.strokePath(chassisPath, juce::PathStrokeType(1.0f));
    }

private:
    void applyPreset(const FactoryPreset& p)
    {
        auto setParam = [this](const char* id, float val)
        {
            if (auto* param = processor.getAPVTS().getParameter(id))
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost(param->convertTo0to1(val));
                param->endChangeGesture();
            }
        };

        setParam(ParameterIDs::minFrequency, p.minHz);
        setParam(ParameterIDs::maxFrequency, p.maxHz);
        setParam(ParameterIDs::confidenceThreshold, p.confidence);
        setParam(ParameterIDs::sensitivity, p.sensitivity);
        setParam(ParameterIDs::noteOnThresholdMs, p.onMs);
        setParam(ParameterIDs::noteOffThresholdMs, p.offMs);
        setParam(ParameterIDs::minNoteDurationMs, p.minLenMs);
        setParam(ParameterIDs::velocitySensitivity, p.velSens);
        setParam(ParameterIDs::inputGainDb, p.gainDb);
    }

    void switchABSlot(int targetSlot)
    {
        if (targetSlot == activeAbSlot)
            return;

        abSlots[static_cast<size_t>(activeAbSlot)] = processor.getAPVTS().copyState();
        activeAbSlot = targetSlot;

        auto& targetTree = abSlots[static_cast<size_t>(activeAbSlot)];
        if (targetTree.isValid())
        {
            // Preserve active UI skin/zoom properties across A/B swaps.
            const auto skinVal = processor.getAPVTS().state.getProperty(kSkinProperty);
            const auto scaleVal = processor.getAPVTS().state.getProperty(kScaleProperty);
            processor.getAPVTS().replaceState(targetTree.createCopy());
            if (!skinVal.isVoid())
                processor.getAPVTS().state.setProperty(kSkinProperty, skinVal, nullptr);
            if (!scaleVal.isVoid())
                processor.getAPVTS().state.setProperty(kScaleProperty, scaleVal, nullptr);
        }

        slotAButton.setToggleState(activeAbSlot == 0, juce::dontSendNotification);
        slotBButton.setToggleState(activeAbSlot == 1, juce::dontSendNotification);
        repaint();
    }

    MelodifyAudioProcessor& processor;
    MelodifyLookAndFeel& lookAndFeel;
    std::function<void(SkinId)> onSkinChanged;
    std::function<void(float)> onScaleChanged;

    LiveTelemetry live;
    Tab activeTab = Tab::Play;
    juce::Rectangle<int> deckBounds;
    juce::Rectangle<int> hintBarBounds;
    juce::String hintText { "Tip: Enable AUTO to capture takes as you play, or press REC — hover any control for help." };

    std::unique_ptr<TakeRecordButton> takeRecordButton;
    std::unique_ptr<TakeDragChip> takeDragChip;
    juce::TextButton autoCaptureBtn { "AUTO" };
    juce::ComboBox presetBox;
    juce::TextButton slotAButton { "A" };
    juce::TextButton slotBButton { "B" };
    int activeAbSlot = 0;
    std::array<juce::ValueTree, 2> abSlots;

    juce::TextButton playTabBtn     { "Play" };
    juce::TextButton transcriptionTabBtn { "Transcribe" };
    juce::TextButton triggersTabBtn { "Triggers" };
    juce::TextButton scaleTabBtn    { "Scale & Key" };
    juce::TextButton midiTabBtn     { "MIDI Matrix" };
    juce::TextButton settingsTabBtn { "Settings" };

    juce::TextButton footerMidiOutBtn { "MIDI OUT" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> footerMidiOutAttachment;
    juce::TextButton footerPreviewBtn { "Preview" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> footerPreviewAttachment;
    juce::TextButton footerAnalogBtn { "Digital" };
    juce::ComboBox footerSkinBox;
    juce::ComboBox footerZoomBox;

    std::unique_ptr<PlayView> playView;
    std::unique_ptr<TranscriptionView> transcriptionView;
    std::unique_ptr<TriggersView> triggersView;
    std::unique_ptr<ScaleKeyView> scaleView;
    std::unique_ptr<MidiMatrixView> midiMatrixView;
    std::unique_ptr<SettingsView> settingsView;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ShellRoot)
};

// ============================================================================

MelodifyAudioProcessorEditor::MelodifyAudioProcessorEditor(MelodifyAudioProcessor& p)
    : AudioProcessorEditor(&p), processor(p)
{
    setLookAndFeel(&lookAndFeel);

    // Restore persisted skin and UI zoom from processor state if present.
    const auto savedSkin = processor.getAPVTS().state.getProperty(kSkinProperty).toString();
    if (savedSkin.isNotEmpty())
        lookAndFeel.setSkin(skinFromKey(savedSkin));

    const auto savedScale = processor.getAPVTS().state.getProperty(kScaleProperty);
    if (!savedScale.isVoid())
        uiScale = juce::jlimit(0.75f, 1.25f, static_cast<float>(savedScale));

    shellRoot = std::make_unique<ShellRoot>(
        processor, lookAndFeel,
        [this](SkinId skin) { applySkin(skin); },
        [this](float scale) { applyUiScale(scale); });
    addAndMakeVisible(*shellRoot);
    shellRoot->syncSkin(lookAndFeel.getSkin());
    shellRoot->syncZoom(uiScale);

    setResizable(true, true);
    setResizeLimits(820, 540, 1600, 1100);
    setSize(juce::roundToInt(static_cast<float>(kLogicalWidth) * uiScale),
            juce::roundToInt(static_cast<float>(kLogicalHeight) * uiScale));

    refreshState();
    startTimerHz(60);
}

MelodifyAudioProcessorEditor::~MelodifyAudioProcessorEditor()
{
    stopTimer();
    shellRoot.reset();
    setLookAndFeel(nullptr);
}

void MelodifyAudioProcessorEditor::applySkin(SkinId skin)
{
    lookAndFeel.setSkin(skin);
    processor.getAPVTS().state.setProperty(kSkinProperty, getSkinPalette(skin).key, nullptr);
    if (shellRoot != nullptr)
        shellRoot->syncSkin(skin);
    sendLookAndFeelChange();
    repaint();
}

void MelodifyAudioProcessorEditor::applyUiScale(float scale)
{
    uiScale = juce::jlimit(0.75f, 1.25f, scale);
    processor.getAPVTS().state.setProperty(kScaleProperty, uiScale, nullptr);
    if (shellRoot != nullptr)
        shellRoot->syncZoom(uiScale);
    setSize(juce::roundToInt(static_cast<float>(kLogicalWidth) * uiScale),
            juce::roundToInt(static_cast<float>(kLogicalHeight) * uiScale));
}

void MelodifyAudioProcessorEditor::refreshState()
{
    live.note = processor.getCurrentNote();
    live.lastNote = processor.getLastNote();
    live.confidence = juce::jlimit(0.0f, 1.0f, processor.getCurrentConfidence());
    live.rms = processor.getInputLevel();
    live.frequency = processor.getFrequencyHz();
    live.cents = processor.getCents();
    live.lastVelocity = processor.getLastVelocity();
    live.noteOnCount = processor.getNoteOnCount();
    live.noteOffCount = processor.getNoteOffCount();

    if (auto* ch = processor.getAPVTS().getRawParameterValue(ParameterIDs::midiChannel))
        live.channel = juce::roundToInt(ch->load());
    else
        live.channel = 1;

    live.windowSize = processor.getWindowSize();
    live.hopSize = processor.getHopSize();
    live.sampleRate = processor.getSampleRateHz();
    live.expAmplitude = processor.getExpAmplitude();
    live.expWarmth = processor.getExpWarmth();
    live.expBrightness = processor.getExpBrightness();
    live.expVibrato = processor.getExpVibrato();
    live.chordCount = processor.getActiveChordNotes(live.chordNotes);

    if (processor.consumeMidiFlash() > 0)
        live.midiPulse = 1.0f;
    else
        live.midiPulse = juce::jmax(0.0f, live.midiPulse - 0.12f);

    if (shellRoot != nullptr)
        shellRoot->setTelemetry(live);
}

void MelodifyAudioProcessorEditor::timerCallback()
{
    refreshState();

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
}

void MelodifyAudioProcessorEditor::resized()
{
    if (shellRoot == nullptr)
        return;

    shellRoot->setBounds(0, 0, kLogicalWidth, kLogicalHeight);
    const float sx = static_cast<float>(getWidth()) / static_cast<float>(kLogicalWidth);
    const float sy = static_cast<float>(getHeight()) / static_cast<float>(kLogicalHeight);
    shellRoot->setTransform(juce::AffineTransform::scale(sx, sy));
}

void MelodifyAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(lookAndFeel.getPalette().bg);
}

} // namespace Melodify
