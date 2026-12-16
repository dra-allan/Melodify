#include "TranscriptionView.h"

namespace Melodify
{
namespace
{
void setIntParam(MelodifyAudioProcessor& processor, const char* id, int value)
{
    if (auto* p = processor.getAPVTS().getParameter(id))
        p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(value)));
}
void setBoolParam(MelodifyAudioProcessor& processor, const char* id, bool value)
{
    if (auto* p = processor.getAPVTS().getParameter(id))
        p->setValueNotifyingHost(value ? 1.0f : 0.0f);
}
}

TranscriptionView::TranscriptionView(MelodifyAudioProcessor& p, const MelodifyLookAndFeel& l)
    : processor(p), lnf(l)
{
    title.setText("Audio to MIDI", juce::dontSendNotification);
    title.setFont(juce::Font(juce::FontOptions(22.0f, juce::Font::bold)));
    detail.setText("Sing into the DAW or load a dry vocal take. Review the melody, then drag MIDI into your arrangement.", juce::dontSendNotification);
    status.setText("Ready for audio", juce::dontSendNotification);
    status.setColour(juce::Label::textColourId, juce::Colour(0xffaab3c1));
    noteLabel.setText("Edit note", juce::dontSendNotification);
    pitchLabel.setText("Pitch", juce::dontSendNotification);
    startLabel.setText("Start (s)", juce::dontSendNotification);
    lengthLabel.setText("Length (s)", juce::dontSendNotification);
    velocityLabel.setText("Velocity", juce::dontSendNotification);
    for (auto* label : { &title, &detail, &status, &noteLabel, &pitchLabel, &startLabel, &lengthLabel, &velocityLabel, &keySuggestion }) addAndMakeVisible(*label);
    loadButton.onClick = [this] { loadAudio(); };
    analyzeButton.onClick = [this] { if (!processorAudio.existsAsFile()) { status.setText("Load an audio file first", juce::dontSendNotification); return; } notes.clear(); status.setText("Transcribing audio…", juce::dontSendNotification); processor.queueAudioFileTranscription(processorAudio); };
    addAndMakeVisible(loadButton); addAndMakeVisible(analyzeButton); addAndMakeVisible(exportButton); addAndMakeVisible(dragMidiButton); addAndMakeVisible(stemsButton);
    addAndMakeVisible(undoButton); addAndMakeVisible(quantizeButton); addAndMakeVisible(applyKeyButton);
    engineBox.addItem("Auto", 1); engineBox.addItem("Basic Pitch", 2); engineBox.addItem("Piano", 3); engineBox.addItem("Guitar", 4); engineBox.addItem("Demucs + Basic Pitch", 5); engineBox.addItem("Voice (fast)", 6);
    engineBox.setTooltip("Choose the transcription model. Voice (fast) is tuned for sung melody; Guitar and Demucs can take longer.");
    const auto* selectedModel = processor.getAPVTS().getRawParameterValue(ParameterIDs::offlineModel);
    engineBox.setSelectedId(selectedModel != nullptr ? static_cast<int>(selectedModel->load()) + 1 : 6, juce::dontSendNotification);
    engineBox.onChange = [this] { setIntParam(processor, ParameterIDs::offlineModel, engineBox.getSelectedId() - 1); };
    addAndMakeVisible(engineBox);
    noteBox.onChange = [this] { selectedNote = noteBox.getSelectedId() - 1; selectNote(); }; addAndMakeVisible(noteBox);
    gridBox.addItem("1/8", 1); gridBox.addItem("1/8 triplet", 2); gridBox.addItem("1/16", 3); gridBox.addItem("1/16 triplet", 4); gridBox.addItem("1/32", 5); gridBox.addItem("1/32 triplet", 6); gridBox.setSelectedId(3); gridBox.setTooltip("Choose the rhythmic grid used by Quantize."); addAndMakeVisible(gridBox);
    strengthBox.addItem("100%", 1); strengthBox.addItem("75%", 2); strengthBox.addItem("50%", 3); strengthBox.addItem("25%", 4); strengthBox.setSelectedId(1); strengthBox.setTooltip("How far notes move toward the selected grid. 100% snaps fully to it."); addAndMakeVisible(strengthBox);
    noteLabel.setText("Selected note", juce::dontSendNotification);
    pitchLabel.setText("Pitch", juce::dontSendNotification); startLabel.setText("Start", juce::dontSendNotification); lengthLabel.setText("Length", juce::dontSendNotification); velocityLabel.setText("Velocity", juce::dontSendNotification);
    dynamicsButton.setToggleState(true, juce::dontSendNotification); dynamicsButton.setTooltip("Keep the velocity captured from your singing. Turn off to use a uniform velocity of 100."); dynamicsButton.onClick = [this] { applyDynamicsMode(); }; addAndMakeVisible(dynamicsButton);
    scaleButton.setToggleState(processor.getAPVTS().getRawParameterValue(ParameterIDs::scaleLock)->load() >= .5f, juce::dontSendNotification);
    scaleButton.setTooltip("Use the existing Scale and Key settings to correct detected vocal notes."); scaleButton.onClick = [this] { setBoolParam(processor, ParameterIDs::scaleLock, scaleButton.getToggleState()); }; addAndMakeVisible(scaleButton);
    auto setup = [this](juce::Slider& s, const juce::String& name, double lo, double hi, double step)
    { s.setName(name); s.setRange(lo, hi, step); s.setTextBoxStyle(juce::Slider::TextBoxRight, false, 72, 22); s.setSliderStyle(juce::Slider::LinearHorizontal); s.onValueChange = [this] { commitNote(); }; addAndMakeVisible(s); };
    setup(pitchSlider,"Pitch",0,127,1); setup(startSlider,"Start (s)",0,120,0.01); setup(lengthSlider,"Length (s)",0.01,32,0.01); setup(velocitySlider,"Velocity",1,127,1);
    exportButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser>("Export MIDI", juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Melodify.mid"), "*.mid");
        juce::Component::SafePointer<TranscriptionView> safe(this);
        chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
            [safe](const juce::FileChooser& fc) { if (safe != nullptr && fc.getResult() != juce::File() && safe->processor.exportTakeMidi(fc.getResult())) safe->status.setText("MIDI exported", juce::dontSendNotification); });
    };
    dragMidiButton.setTooltip("Drag the finished melody as a single MIDI file into the DAW piano roll.");
    dragMidiButton.onClick = [this]
    {
        const auto file = processor.writeTakeMidiFile();
        if (!file.existsAsFile()) { status.setText("Transcribe a take before dragging MIDI", juce::dontSendNotification); return; }
        juce::StringArray files { file.getFullPathName() };
        if (!juce::DragAndDropContainer::performExternalDragDropOfFiles(files, false, this))
            status.setText("MIDI is ready. Use Export MIDI if this DAW does not accept drag and drop.", juce::dontSendNotification);
    };
    stemsButton.setTooltip("Open the audio stems created by the Demucs transcription mode.");
    stemsButton.onClick = [this] { const auto files = processor.getSeparatedStemFiles(); if (files.isEmpty()) { status.setText("No separated stems are available for this take.", juce::dontSendNotification); return; } juce::PopupMenu menu; for (int i = 0; i < files.size(); ++i) menu.addItem(i + 1, files[i].getFileName()); menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&stemsButton), [files](int result) { if (result > 0 && result <= files.size()) files[result - 1].revealToUser(); }); };
    undoButton.onClick = [this] { undo(); };
    quantizeButton.onClick = [this] { quantize(); };
    applyKeyButton.onClick = [this]
    {
        const auto key = processor.getDetectedKey();
        if (!key.valid) { status.setText("No confident key detected yet", juce::dontSendNotification); return; }
        setIntParam(processor, ParameterIDs::scaleRoot, key.rootPc);
        setIntParam(processor, ParameterIDs::scaleType, static_cast<int>(key.type));
        setBoolParam(processor, ParameterIDs::scaleLock, true);
        scaleButton.setToggleState(true, juce::dontSendNotification);
        status.setText("Scale set from detected key. Transcribe again to apply it.", juce::dontSendNotification);
    };
    startTimerHz(5);
}

TranscriptionView::~TranscriptionView() { stopTimer(); }
void TranscriptionView::loadAudio()
{
    chooser = std::make_unique<juce::FileChooser>("Choose audio", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3");
    juce::Component::SafePointer<TranscriptionView> safe(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safe](const juce::FileChooser& fc) { if (safe != nullptr && fc.getResult() != juce::File()) { safe->processorAudio = fc.getResult(); safe->detail.setText(fc.getResult().getFileName(), juce::dontSendNotification); safe->status.setText("Audio loaded. Choose Voice (fast) for a melody take.", juce::dontSendNotification); } });
}
void TranscriptionView::timerCallback()
{
    const auto state = processor.getOfflineImportState();
    if (state == MelodifyAudioProcessor::OfflineImportState::processing) status.setText("Analyzing vocal…", juce::dontSendNotification);
    else if (state == MelodifyAudioProcessor::OfflineImportState::complete) { status.setText(juce::String(processor.getTakeNoteCount()) + " notes ready. Drag a note to move it; drag its right edge to resize.", juce::dontSendNotification); if (notes.size() != static_cast<size_t>(processor.getTakeNoteCount())) refreshNotes(); }
    else if (state == MelodifyAudioProcessor::OfflineImportState::noNotes) status.setText("No notes detected. Try Voice (fast), raise input gain, or check the pitch range.", juce::dontSendNotification);
    else if (state == MelodifyAudioProcessor::OfflineImportState::failed) status.setText("Could not read or transcribe this audio file.", juce::dontSendNotification);
    else if (state == MelodifyAudioProcessor::OfflineImportState::modelUnavailable) status.setText("Demucs model unavailable. Install optional models or choose another engine.", juce::dontSendNotification);
    exportButton.setEnabled(processor.isTakeReady()); dragMidiButton.setEnabled(processor.isTakeReady()); stemsButton.setEnabled(processor.getSeparatedStemFiles().size() > 0); undoButton.setEnabled(!undoNotes.empty()); quantizeButton.setEnabled(!notes.empty());
    const auto key = processor.getDetectedKey();
    if (key.valid) { static const char* names[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"}; keySuggestion.setText("Detected key: " + juce::String(names[key.rootPc]) + " " + juce::String(ScaleEngine::scaleTypeName(key.type)) + "  ·  " + juce::String(key.confidencePercent) + "%", juce::dontSendNotification); }
    repaint();
}
void TranscriptionView::refreshNotes()
{
    notes = processor.copyEditableTakeNotes(); selectedNote = notes.empty() ? -1 : 0;
    noteBox.clear(juce::dontSendNotification);
    for (size_t i = 0; i < notes.size(); ++i)
        noteBox.addItem(juce::String(i + 1) + " · " + juce::MidiMessage::getMidiNoteName(notes[i].pitch, true, true, 4), static_cast<int>(i + 1));
    noteBox.setSelectedId(selectedNote + 1, juce::dontSendNotification);
    capturedVelocities.clear(); for (const auto& note : notes) capturedVelocities.push_back(note.velocity);
    if (!dynamicsButton.getToggleState()) applyDynamicsMode();
    selectNote(); repaint();
}
double TranscriptionView::visibleSeconds() const
{
    double end = 8.0; for (const auto& n : notes) end = std::max(end, n.startSeconds + n.durationSeconds);
    // 120 seconds covers a 16-bar phrase at very slow tempos (40 BPM = 96 s).
    // Keep the whole supported vocal take visible instead of silently clipping
    // the piano roll at the old 32-second limit.
    return std::min(120.0, std::ceil(end / 2.0) * 2.0);
}
int TranscriptionView::hitNote(juce::Point<int> point) const
{
    if (!rollArea.contains(point)) return -1;
    constexpr int lo = 40, hi = 88;
    const double pxPerSecond = static_cast<double>(rollArea.getWidth()) / visibleSeconds();
    const double rowHeight = static_cast<double>(rollArea.getHeight()) / (hi - lo + 1);
    for (int i = static_cast<int>(notes.size()) - 1; i >= 0; --i)
    {
        const auto& n = notes[static_cast<size_t>(i)];
        const int x = rollArea.getX() + juce::roundToInt(n.startSeconds * pxPerSecond);
        const int w = juce::jmax(6, juce::roundToInt(n.durationSeconds * pxPerSecond));
        const int y = rollArea.getBottom() - juce::roundToInt((n.pitch - lo + 1) * rowHeight);
        if (juce::Rectangle<int>(x, y, w, juce::jmax(3, juce::roundToInt(rowHeight - 1))).expanded(1).contains(point)) return i;
    }
    return -1;
}
void TranscriptionView::mouseDown(const juce::MouseEvent& e)
{
    dragNote = hitNote(e.getPosition()); selectedNote = dragNote; noteBox.setSelectedId(dragNote + 1, juce::dontSendNotification); selectNote();
    if (dragNote < 0) return;
    pushUndo(); dragStart = e.getPosition(); dragOriginal = notes[static_cast<size_t>(dragNote)];
    const double pxPerSecond = static_cast<double>(rollArea.getWidth()) / visibleSeconds();
    const int noteX = rollArea.getX() + juce::roundToInt(dragOriginal.startSeconds * pxPerSecond);
    const int noteW = juce::jmax(6, juce::roundToInt(dragOriginal.durationSeconds * pxPerSecond));
    dragMode = e.x >= noteX + noteW - 8 ? 2 : 1;
}
void TranscriptionView::mouseDrag(const juce::MouseEvent& e)
{
    if (dragNote < 0 || dragMode == 0) return;
    auto& n = notes[static_cast<size_t>(dragNote)];
    const double pxPerSecond = static_cast<double>(rollArea.getWidth()) / visibleSeconds();
    const double rowHeight = static_cast<double>(rollArea.getHeight()) / 49.0;
    if (dragMode == 1)
    {
        n.startSeconds = std::max(0.0, dragOriginal.startSeconds + (e.x - dragStart.x) / pxPerSecond);
        n.pitch = juce::jlimit(40, 88, dragOriginal.pitch + juce::roundToInt((dragStart.y - e.y) / rowHeight));
    }
    else n.durationSeconds = std::max(0.04, dragOriginal.durationSeconds + (e.x - dragStart.x) / pxPerSecond);
    processor.editTakeNote(dragNote, n); selectNote(); repaint();
}
void TranscriptionView::mouseUp(const juce::MouseEvent&) { dragMode = 0; dragNote = -1; }
bool TranscriptionView::isInterestedInFileDrag(const juce::StringArray& files)
{
    if (files.isEmpty()) return false;
    const juce::File file(files[0]);
    const auto ext = file.getFileExtension().toLowerCase();
    return ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac" || ext == ".mp3";
}
void TranscriptionView::filesDropped(const juce::StringArray& files, int, int)
{
    if (files.isEmpty() || !isInterestedInFileDrag(files)) return;
    processorAudio = juce::File(files[0]);
    detail.setText(processorAudio.getFileName(), juce::dontSendNotification);
    notes.clear(); selectedNote = -1; undoNotes.clear(); noteBox.clear(juce::dontSendNotification); repaint();
    status.setText("Audio dropped. Transcribing…", juce::dontSendNotification);
    processor.queueAudioFileTranscription(processorAudio);
}
void TranscriptionView::pushUndo() { undoNotes = notes; }
void TranscriptionView::undo()
{
    if (undoNotes.empty()) return; notes = undoNotes; undoNotes.clear();
    for (size_t i = 0; i < notes.size(); ++i) processor.editTakeNote(static_cast<int>(i), notes[i]);
    selectNote(); repaint();
}
void TranscriptionView::quantize()
{
    if (notes.empty()) return; pushUndo();
    const double beat = 60.0 / juce::jmax(1.0, processor.getFinishedTakeBpm());
    const double quarterFractions[] = { 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125, 1.0 / 12.0 };
    const int gridIndex = juce::jlimit(0, 5, gridBox.getSelectedId() - 1);
    const double grid = beat * quarterFractions[gridIndex];
    const double strength = std::array<double, 4> { 1.0, 0.75, 0.5, 0.25 }[static_cast<size_t>(juce::jlimit(0, 3, strengthBox.getSelectedId() - 1))];
    for (size_t i = 0; i < notes.size(); ++i)
    {
        auto& n = notes[i];
        const double snappedStart = std::round(n.startSeconds / grid) * grid;
        const double snappedEnd = std::round((n.startSeconds + n.durationSeconds) / grid) * grid;
        n.startSeconds = std::max(0.0, n.startSeconds + (snappedStart - n.startSeconds) * strength);
        const double targetDuration = std::max(grid, snappedEnd - snappedStart);
        n.durationSeconds = std::max(0.03, n.durationSeconds + (targetDuration - n.durationSeconds) * strength);
        processor.editTakeNote(static_cast<int>(i), n);
    }
    status.setText("Notes quantized. Undo restores the performed timing.", juce::dontSendNotification); repaint();
}
void TranscriptionView::applyDynamicsMode()
{
    if (notes.empty()) return;
    pushUndo();
    for (size_t i = 0; i < notes.size(); ++i)
    {
        notes[i].velocity = dynamicsButton.getToggleState()
            ? (i < capturedVelocities.size() ? capturedVelocities[i] : 100) : 100;
        processor.editTakeNote(static_cast<int>(i), notes[i]);
    }
    selectNote(); repaint();
}
void TranscriptionView::selectNote()
{
    const bool valid = selectedNote >= 0 && selectedNote < static_cast<int>(notes.size());
    for (auto* s : { &pitchSlider, &startSlider, &lengthSlider, &velocitySlider }) s->setEnabled(valid);
    if (!valid) return; noteBox.setSelectedId(selectedNote + 1, juce::dontSendNotification); const auto& n = notes[static_cast<size_t>(selectedNote)];
    pitchSlider.setValue(n.pitch, juce::dontSendNotification); startSlider.setValue(n.startSeconds, juce::dontSendNotification); lengthSlider.setValue(n.durationSeconds, juce::dontSendNotification); velocitySlider.setValue(n.velocity, juce::dontSendNotification); repaint();
}
void TranscriptionView::commitNote()
{
    if (selectedNote < 0 || selectedNote >= static_cast<int>(notes.size())) return;
    pushUndo(); auto& n = notes[static_cast<size_t>(selectedNote)]; n.pitch = static_cast<int>(pitchSlider.getValue()); n.startSeconds = startSlider.getValue(); n.durationSeconds = lengthSlider.getValue(); n.velocity = static_cast<int>(velocitySlider.getValue()); processor.editTakeNote(selectedNote, n); repaint();
}
void TranscriptionView::paint(juce::Graphics& g)
{
    const auto& p = lnf.getPalette(); g.fillAll(p.bg);
    auto panel = getLocalBounds().reduced(20); g.setColour(p.panel); g.fillRoundedRectangle(panel.toFloat(), 10); g.setColour(p.hairline); g.drawRoundedRectangle(panel.toFloat(), 10, 1);
    if (rollArea.isEmpty()) return;
    constexpr int lo = 40, hi = 88; const double seconds = visibleSeconds();
    const double rowHeight = static_cast<double>(rollArea.getHeight()) / 49.0; const double px = rollArea.getWidth() / seconds;
    constexpr int keyboardWidth = 36;
    for (int note = lo; note <= hi; ++note)
    {
        const int y = rollArea.getBottom() - juce::roundToInt((note - lo + 1) * rowHeight);
        const int pitchClass = note % 12;
        const bool black = pitchClass == 1 || pitchClass == 3 || pitchClass == 6 || pitchClass == 8 || pitchClass == 10;
        const juce::Rectangle<int> key(rollArea.getX() - keyboardWidth, y, keyboardWidth, juce::jmax(1, juce::roundToInt(rowHeight)));
        g.setColour(black ? juce::Colour(0xff242832) : juce::Colour(0xffd9dce2)); g.fillRect(key);
        g.setColour(juce::Colour(0xff646a75)); g.drawRect(key, 1);
        if (!black && key.getHeight() >= 10) { g.setColour(juce::Colour(0xff242832)); g.setFont(juce::Font(juce::FontOptions(9.0f))); g.drawText(juce::MidiMessage::getMidiNoteName(note, true, true, 4), key.reduced(3, 0), juce::Justification::centredLeft, false); }
    }
    g.saveState(); g.reduceClipRegion(rollArea);
    for (int note = lo; note <= hi; ++note)
    {
        const int y = rollArea.getBottom() - juce::roundToInt((note - lo + 1) * rowHeight);
        if (note % 12 == 0 || note % 12 == 5) { g.setColour(p.panel.brighter(0.13f)); g.fillRect(rollArea.getX(), y, rollArea.getWidth(), juce::roundToInt(rowHeight)); }
        g.setColour(p.hairline.withAlpha(0.45f)); g.drawHorizontalLine(y, static_cast<float>(rollArea.getX()), static_cast<float>(rollArea.getRight()));
    }
    for (double t = 0; t <= seconds; t += 0.5) { g.setColour(p.hairline.withAlpha(t == std::round(t / 2.0) * 2.0 ? 0.9f : 0.35f)); g.drawVerticalLine(rollArea.getX() + juce::roundToInt(t * px), static_cast<float>(rollArea.getY()), static_cast<float>(rollArea.getBottom())); }
    for (size_t i = 0; i < notes.size(); ++i)
    {
        const auto& n = notes[i]; const int x = rollArea.getX() + juce::roundToInt(n.startSeconds * px); const int y = rollArea.getBottom() - juce::roundToInt((n.pitch - lo + 1) * rowHeight); const int w = juce::jmax(5, juce::roundToInt(n.durationSeconds * px));
        g.setColour(static_cast<int>(i) == selectedNote ? p.accent : p.accent.withAlpha(0.64f)); g.fillRoundedRectangle(juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y + 1), static_cast<float>(w), static_cast<float>(juce::jmax(3.0, rowHeight - 2.0))), 3.0f);
        g.setColour(p.text); if (w > 34) g.drawText(juce::MidiMessage::getMidiNoteName(n.pitch, true, true, 4), x + 4, y, w - 8, juce::roundToInt(rowHeight), juce::Justification::centredLeft, false);
    }
    g.restoreState();
}
void TranscriptionView::resized()
{
    auto r = getLocalBounds().reduced(24, 18);
    title.setBounds(r.removeFromTop(28));
    detail.setBounds(r.removeFromTop(22));
    r.removeFromTop(5);
    auto row = r.removeFromTop(32);
    constexpr int gap = 6;
    loadButton.setBounds(row.removeFromLeft(92)); row.removeFromLeft(gap);
    undoButton.setBounds(row.removeFromRight(58)); row.removeFromRight(gap);
    stemsButton.setBounds(row.removeFromRight(82)); row.removeFromRight(gap);
    exportButton.setBounds(row.removeFromRight(88)); row.removeFromRight(gap);
    analyzeButton.setBounds(row.removeFromRight(94)); row.removeFromRight(gap);
    engineBox.setBounds(row);

    r.removeFromTop(4);
    status.setBounds(r.removeFromTop(20));
    r.removeFromTop(2);
    row = r.removeFromTop(28);
    dynamicsButton.setBounds(row.removeFromLeft(juce::jmin(154, row.getWidth() / 3)));
    row.removeFromLeft(gap);
    scaleButton.setBounds(row.removeFromLeft(juce::jmin(132, row.getWidth() / 2)));
    row.removeFromLeft(gap);
    applyKeyButton.setBounds(row.removeFromLeft(juce::jmin(142, row.getWidth())));
    keySuggestion.setBounds(row);
    r.removeFromTop(3);
    const int bottomToolsHeight = 26 + 5 + 4 * 24 + 3;
    const int editorHeight = juce::jmax(70, r.getHeight() - bottomToolsHeight - 5);
    rollArea = r.removeFromTop(editorHeight).reduced(2, 0);
    rollArea.setX(rollArea.getX() + 38);
    rollArea.setWidth(juce::jmax(1, rollArea.getWidth() - 38));
    r.removeFromTop(5);
    auto tools = r.removeFromTop(26);
    noteLabel.setBounds(tools.removeFromLeft(64));
    noteBox.setBounds(tools.removeFromLeft(juce::jmin(148, tools.getWidth())));
    tools.removeFromLeft(gap);
    gridBox.setBounds(tools.removeFromLeft(juce::jmin(108, tools.getWidth())));
    tools.removeFromLeft(gap);
    strengthBox.setBounds(tools.removeFromLeft(juce::jmin(62, tools.getWidth())));
    tools.removeFromLeft(gap);
    quantizeButton.setBounds(tools.removeFromLeft(juce::jmin(82, tools.getWidth())));
    tools.removeFromLeft(gap);
    dragMidiButton.setBounds(tools);
    r.removeFromTop(5);
    const std::array<std::pair<juce::Label*, juce::Slider*>, 4> fields {{{&pitchLabel,&pitchSlider},{&startLabel,&startSlider},{&lengthLabel,&lengthSlider},{&velocityLabel,&velocitySlider}}};
    for (const auto& [label, slider] : fields) { auto line = r.removeFromTop(24); label->setBounds(line.removeFromLeft(78)); slider->setBounds(line); r.removeFromTop(1); }
}
}
