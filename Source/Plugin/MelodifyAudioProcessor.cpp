#include "MelodifyAudioProcessor.h"
#include "MelodifyAudioProcessorEditor.h"
#include "Takes/TakeMusicalizer.h"
#include "Neural/NeuralEngine.h"
#ifdef MELODIFY_NEURAL
 #include "Neural/DemucsEngine.h"
#endif

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#if JUCE_MAC
 #include <dlfcn.h>
#endif

namespace Melodify
{

namespace
{

// Path of the binary that contains this code. For AU/VST3 this is the plugin
// bundle, not the host application.
juce::File currentModuleFile()
{
#if JUCE_MAC
    Dl_info info {};
    if (dladdr(reinterpret_cast<const void*>(&currentModuleFile), &info) != 0
        && info.dli_fname != nullptr)
        return juce::File(juce::String::fromUTF8(info.dli_fname));
#endif
    return juce::File::getSpecialLocation(juce::File::currentExecutableFile);
}

juce::File findModelsDirectory()
{
    if (const char* env = std::getenv("MELODIFY_MODELS_DIR"); env != nullptr && env[0] != '\0')
    {
        const juce::File f(env);
        if (f.isDirectory())
            return f;
    }

    const auto userModels = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                                .getChildFile("Melodify")
                                .getChildFile("Models");
    if (userModels.isDirectory())
        return userModels;

    const juce::File systemModels("/Library/Application Support/Melodify/Models");
    if (systemModels.isDirectory())
        return systemModels;

    auto dir = currentModuleFile().getParentDirectory();
    for (int depth = 0; depth < 10; ++depth)
    {
        const auto bundled = dir.getChildFile("Resources").getChildFile("Models");
        if (bundled.isDirectory())
            return bundled;

        const auto beside = dir.getChildFile("Models");
        if (beside.isDirectory())
            return beside;

        const auto parent = dir.getParentDirectory();
        if (parent == dir)
            break;
        dir = parent;
    }

    const auto cwdModels = juce::File::getCurrentWorkingDirectory().getChildFile("Models");
    if (cwdModels.isDirectory())
        return cwdModels;

    return {};
}

struct ModelSpec
{
    const char* engine;
    const char* relativePath;
    const char* label;
};

juce::File modelForOfflineMode(int offlineMode, ModelSpec& specOut)
{
    static const ModelSpec basicPitch { "basic-pitch", "basic_pitch/nmp.onnx", "Basic Pitch" };
    static const ModelSpec piano      { "piano",       "piano/piano-notes-v1.onnx", "Piano" };
    static const ModelSpec guitar     { "guitar",      "guitar/guitar_crnn.onnx", "Guitar" };
    static const ModelSpec demucs     { "demucs",      "demucs/htdemucs.onnx", "Demucs + Basic Pitch" };

    const auto root = findModelsDirectory();
    if (root == juce::File())
        return {};

    auto exists = [&root](const ModelSpec& spec)
    {
        return root.getChildFile(spec.relativePath).existsAsFile();
    };

    const ModelSpec* chosen = nullptr;
    switch (offlineMode)
    {
        case 5: return {};
        case 2: chosen = &piano; break;
        case 3: chosen = &guitar; break;
        case 4: chosen = &demucs; break;
        case 1: chosen = &basicPitch; break;
        default:
            if (exists(basicPitch)) chosen = &basicPitch;
            else if (exists(piano)) chosen = &piano;
            else if (exists(guitar)) chosen = &guitar;
            break;
    }

    if (chosen == nullptr || !exists(*chosen))
        return {};

    specOut = *chosen;
    return root.getChildFile(chosen->relativePath);
}

juce::File liveBasicPitchModel()
{
    const auto root = findModelsDirectory();
    if (root == juce::File())
        return {};
    return root.getChildFile("basic_pitch").getChildFile("nmp.onnx");
}

class AudioImportJob final : public juce::ThreadPoolJob
{
public:
    AudioImportJob(MelodifyAudioProcessor& processorIn, juce::File fileIn)
        : ThreadPoolJob("Melodify audio transcription"), processor(processorIn), file(std::move(fileIn))
    {
    }

    JobStatus runJob() override
    {
        processor.transcribeAudioFile(file);
        return jobHasFinished;
    }

private:
    MelodifyAudioProcessor& processor;
    juce::File file;
};

} // namespace

void MelodifyAudioProcessor::BiquadState::setLowPass(double sr, float cutoffHz, float q) noexcept
{
    const float fs = static_cast<float>(sr > 0.0 ? sr : 44100.0);
    const float w0 = 2.0f * juce::MathConstants<float>::pi * cutoffHz / fs;
    const float cosW0 = std::cos(w0);
    const float sinW0 = std::sin(w0);
    const float alpha = sinW0 / (2.0f * q);
    const float a0 = 1.0f + alpha;

    b0 = ((1.0f - cosW0) * 0.5f) / a0;
    b1 = (1.0f - cosW0) / a0;
    b2 = b0;
    a1 = (-2.0f * cosW0) / a0;
    a2 = (1.0f - alpha) / a0;
}

void MelodifyAudioProcessor::BiquadState::setHighPass(double sr, float cutoffHz, float q) noexcept
{
    const float fs = static_cast<float>(sr > 0.0 ? sr : 44100.0);
    const float w0 = 2.0f * juce::MathConstants<float>::pi * cutoffHz / fs;
    const float cosW0 = std::cos(w0);
    const float sinW0 = std::sin(w0);
    const float alpha = sinW0 / (2.0f * q);
    const float a0 = 1.0f + alpha;

    b0 = ((1.0f + cosW0) * 0.5f) / a0;
    b1 = -(1.0f + cosW0) / a0;
    b2 = b0;
    a1 = (-2.0f * cosW0) / a0;
    a2 = (1.0f - alpha) / a0;
}

MelodifyAudioProcessor::MelodifyAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "MelodifyParams", createParameterLayout())
{
    neuralCaptureIndex.fill(-1);
    neuralOutputNote.fill(-1);
    neuralEventScratch.reserve(4096);
    neuralRequestedMode.store(static_cast<int>(
        apvts.getRawParameterValue(ParameterIDs::engineMode)->load()), std::memory_order_relaxed);
#if JUCE_STANDALONE_APPLICATION
    midiSink = std::make_unique<StandaloneMidiSink>("Melodify MIDI Out");
#endif
}

MelodifyAudioProcessor::~MelodifyAudioProcessor()
{
    offlineTranscriptionPool.removeAllJobs(false, -1);
    stopNeuralEngine();
#if JUCE_STANDALONE_APPLICATION
    // Sends a final note-off + All Notes Off, stops the drain thread, closes the port.
    midiSink.reset();
#endif
}

bool MelodifyAudioProcessor::queueAudioFileTranscription(const juce::File& file)
{
    if (!file.existsAsFile())
    {
        offlineImportState.store(static_cast<int>(OfflineImportState::failed), std::memory_order_release);
        return false;
    }

    int expected = offlineImportState.load(std::memory_order_acquire);
    do
    {
        if (expected == static_cast<int>(OfflineImportState::processing))
            return false;
    }
    while (!offlineImportState.compare_exchange_weak(
        expected, static_cast<int>(OfflineImportState::processing),
        std::memory_order_acq_rel, std::memory_order_acquire));

    takeReady.store(false, std::memory_order_release);
    takeState.store(TakeState::idle, std::memory_order_release);
    offlineTranscriptionPool.addJob(new AudioImportJob(*this, file), true);
    return true;
}

std::vector<MelodifyAudioProcessor::EditableTakeNote> MelodifyAudioProcessor::copyEditableTakeNotes() const
{
    std::vector<EditableTakeNote> result;
    if (!isTakeReady()) return result;
    const double sr = finishedSampleRate > 0.0 ? finishedSampleRate : 44100.0;
    const int64_t origin = finishedImportedAudio ? 0 : finishedTakeStartSample;
    result.reserve(static_cast<size_t>(finishedWriteCount));
    for (int i = 0; i < finishedWriteCount; ++i)
    {
        const auto& n = finishedNotes[static_cast<size_t>(i)];
        result.push_back({ n.notes[0], n.velocity,
            static_cast<double>(n.startSample - origin) / sr,
            std::max(0.01, static_cast<double>(n.endSample - n.startSample) / sr) });
    }
    return result;
}

bool MelodifyAudioProcessor::editTakeNote(int index, const EditableTakeNote& note)
{
    if (!isTakeReady() || index < 0 || index >= finishedWriteCount) return false;
    const double sr = finishedSampleRate > 0.0 ? finishedSampleRate : 44100.0;
    const int64_t origin = finishedImportedAudio ? 0 : finishedTakeStartSample;
    auto& n = finishedNotes[static_cast<size_t>(index)];
    const auto start = origin + juce::jmax<int64_t>(0, static_cast<int64_t>(std::llround(note.startSeconds * sr)));
    n.notes[0] = juce::jlimit(0, 127, note.pitch);
    n.velocity = juce::jlimit(1, 127, note.velocity);
    n.startSample = start;
    n.endSample = start + juce::jmax<int64_t>(1, static_cast<int64_t>(std::llround(note.durationSeconds * sr)));
    if (finishedPpqValid)
    {
        n.startPpq = finishedTakeStartPpq + note.startSeconds * finishedBpm / 60.0;
        n.endPpq = n.startPpq + note.durationSeconds * finishedBpm / 60.0;
    }
    // An editable event may contain a chord or several detected pitches.
    // The piano roll edits the lead pitch, timing, and velocity for the whole
    // event; keep the other captured voices intact for MIDI export.
    return true;
}

bool MelodifyAudioProcessor::exportTakeMidi(const juce::File& destination) const
{
    const auto midi = writeTakeMidiFile();
    if (!midi.existsAsFile() || !destination.getParentDirectory().createDirectory()) return false;
    if (destination.existsAsFile() && !destination.deleteFile()) return false;
    return midi.copyFileTo(destination);
}

juce::Array<juce::File> MelodifyAudioProcessor::getSeparatedStemFiles() const
{
    const std::lock_guard<std::mutex> lock(separatedStemMutex);
    return separatedStemFiles;
}

void MelodifyAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    engineConfig = EngineConfiguration{};
    engineConfig.sampleRate = sampleRate;
    updateConfigFromParams();

    pipeline.prepare(sampleRate, engineConfig);
    highBandConfig = engineConfig;
    highBandConfig.minFrequencyHz = 240.0f;
    highBandConfig.maxFrequencyHz = 2000.0f;
    highBandPipeline.prepare(sampleRate, highBandConfig);
    lowBandFilter.setLowPass(sampleRate, 260.0f);
    lowBandFilter.reset();
    highBandFilter.setHighPass(sampleRate, 260.0f);
    highBandFilter.reset();
    polyDetector.prepare(sampleRate);
    expressionEngine.prepare(sampleRate, engineConfig.expressionSmoothingMs);
    liveKeyDetector.reset();
    transientDetector.prepare(sampleRate);
    for (int i = 0; i < TransientDetector::kNumSlots; ++i)
    {
        uiTriggerTakeCounts[static_cast<size_t>(i)].store(transientDetector.slot(i).takeCount);
        uiTriggerMidiNotes[static_cast<size_t>(i)].store(transientDetector.slot(i).midiNote);
        uiTriggerVelSens[static_cast<size_t>(i)].store(transientDetector.slot(i).velocitySensitive);
    }
    for (auto& pv : previewVoices)
        pv = PreviewVoice{};
    lastChordCenterMidi = 60;
    polyRing.fill(0.0f);
    polyRingFill = 0;
    polyHopAccum = 0;
    lastSentCc = { -1, -1, -1, -1 };
    lastSentPitchBend = -1;

    // Preallocate for a generous max block so the audio thread never reallocates.
    const size_t scratchLen = static_cast<size_t>(juce::jmax(samplesPerBlock, 8192));
    monoScratch.assign(scratchLen, 0.0f);
    lowScratch.assign(scratchLen, 0.0f);
    highScratch.assign(scratchLen, 0.0f);

    lastNote = -1;
    lastChannel = engineConfig.midiChannel;
    activeNote = -1;
    activeChannel = engineConfig.midiChannel;
    activeChordNotes = { -1, -1, -1, -1 };
    activeChordCount = 0;
    lastQuantizedNote = -1;
    activeLowNote = -1;
    activeHighNote = -1;
    lastQuantizedLowNote = -1;
    lastQuantizedHighNote = -1;
    silenceSamplesAccum = 0;
    for (auto& a : uiActiveChordNotes)
        a.store(-1);
    uiActiveChordCount.store(0);
    pendingNoteOff = false;
    uiCurrentNote.store(-1);
    uiLastNote.store(-1);
    uiConfidence.store(0.0f);
    uiRms.store(0.0f);
    uiFrequency.store(0.0f);
    uiCents.store(0.0f);
    uiLastVelocity.store(0);
    uiNoteOnCount.store(0);
    uiNoteOffCount.store(0);
    uiWindowSize.store(pipeline.getWindowSize());
    uiHopSize.store(pipeline.getHopSize());
    uiSampleRate.store(sampleRate);
    midiFlash.store(0);
    takeSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    resetTakeState();

    // Neural live engine. The model loads on a worker thread so a large model
    // never stalls the host's audio setup.
    if (neuralStreamer == nullptr)
        neuralStreamer = std::make_unique<NeuralStreamer>();
    else
        neuralStreamer->stop();
    neuralStreamer->configure(NeuralConfig {});
    neuralOpen.fill(false);
    neuralOutputNote.fill(-1);
    neuralCaptureIndex.fill(-1);
    neuralEventScratch.clear();
    neuralModelState.store(0, std::memory_order_relaxed);
    triggerAsyncUpdate();
}

void MelodifyAudioProcessor::releaseResources()
{
#if JUCE_STANDALONE_APPLICATION
    // Device stop / audio device change: ask the drain thread to release any
    // held note (non-blocking; never called on the audio thread).
    if (midiSink != nullptr)
    {
        if (activeChordCount > 0)
        {
            for (int i = 0; i < activeChordCount; ++i)
                midiSink->requestFlush(activeChordNotes[static_cast<size_t>(i)], activeChannel);
        }
        else
        {
            midiSink->requestFlush(activeNote, activeChannel);
        }
    }
#endif
    // Make the next block (if audio restarts) also emit the note-off to the host.
    pendingNoteOff = true;
}

void MelodifyAudioProcessor::reset()
{
    pipeline.reset();
    highBandPipeline.reset();
    lowBandFilter.reset();
    highBandFilter.reset();
    polyDetector.reset();
    expressionEngine.reset();
    liveKeyDetector.reset();
    transientDetector.reset();
    for (auto& pv : previewVoices)
        pv = PreviewVoice{};
    lastChordCenterMidi = 60;
    polyRing.fill(0.0f);
    polyRingFill = 0;
    polyHopAccum = 0;
    lastSentCc = { -1, -1, -1, -1 };
    lastSentPitchBend = -1;
    uiCurrentNote.store(-1);
    uiLastNote.store(-1);
    uiConfidence.store(0.0f);
    uiRms.store(0.0f);
    uiFrequency.store(0.0f);
    uiCents.store(0.0f);
    uiLastVelocity.store(0);
    uiNoteOnCount.store(0);
    uiNoteOffCount.store(0);
    for (auto& a : uiActiveChordNotes)
        a.store(-1);
    uiActiveChordCount.store(0);
    activeNote = -1;
    activeChordNotes = { -1, -1, -1, -1 };
    activeChordCount = 0;
    lastQuantizedNote = -1;
    activeLowNote = -1;
    activeHighNote = -1;
    lastQuantizedLowNote = -1;
    lastQuantizedHighNote = -1;
    silenceSamplesAccum = 0;
    pendingNoteOff = true;
    resetTakeState();

    if (neuralStreamer != nullptr)
        neuralStreamer->reset();
    neuralOpen.fill(false);
    neuralOutputNote.fill(-1);
    neuralCaptureIndex.fill(-1);
    neuralEventScratch.clear();
}

void MelodifyAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                          juce::MidiBuffer& midiBuffer)
{
    juce::ScopedNoDenormals noDenormals;
    midiBuffer.clear();

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();

    if (numSamples <= 0)
        return;

    if (static_cast<int>(monoScratch.size()) < numSamples)
        monoScratch.resize(static_cast<size_t>(numSamples));
    if (static_cast<int>(lowScratch.size()) < numSamples)
        lowScratch.resize(static_cast<size_t>(numSamples));
    if (static_cast<int>(highScratch.size()) < numSamples)
        highScratch.resize(static_cast<size_t>(numSamples));

    if (pendingNoteOff)
    {
        if (activeChordCount > 0)
        {
            for (int i = 0; i < activeChordCount; ++i)
            {
                const int n = activeChordNotes[static_cast<size_t>(i)];
                if (n >= 0)
                    emitNote(midiBuffer, activeChannel, n, 0, 0, false);
            }
        }
        else if (activeNote >= 0)
        {
            emitNote(midiBuffer, activeChannel, activeNote, 0, 0, false);
        }
        pendingNoteOff = false;
        activeNote = -1;
        activeChordNotes = { -1, -1, -1, -1 };
        activeChordCount = 0;
    }

    if (numChannels == 0)
    {
        uiConfidence.store(0.0f);
        uiRms.store(0.0f);
        return;
    }

    if (numChannels == 1)
    {
        const float* src = buffer.getReadPointer(0);
        std::copy(src, src + numSamples, monoScratch.begin());
    }
    else
    {
        for (int i = 0; i < numSamples; ++i)
        {
            float sum = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch)
                sum += buffer.getReadPointer(ch)[i];
            monoScratch[static_cast<size_t>(i)] = sum / static_cast<float>(numChannels);
        }
    }

    if (keyResetRequested.exchange(false))
    {
        liveKeyDetector.reset();
        uiDetectedKeyValid.store(false);
        uiDetectedKeyConf.store(0);
    }

    const int srcMode = apvts.getRawParameterValue(ParameterIDs::sourceMode) != nullptr
                      ? static_cast<int>(apvts.getRawParameterValue(ParameterIDs::sourceMode)->load())
                      : 0;
    const float ghostCleanupPct = apvts.getRawParameterValue(ParameterIDs::ghostCleanup) != nullptr
                                ? apvts.getRawParameterValue(ParameterIDs::ghostCleanup)->load()
                                : 50.0f;
    const float cleanupNorm = juce::jlimit(-1.0f, 1.0f, (ghostCleanupPct - 50.0f) / 50.0f);

    updateConfigFromParams();
    // Apply dynamic Ghost Cleanup scaling to note-on/duration/confidence thresholds
    engineConfig.noteOnThresholdMs = juce::jlimit(5.0f, 120.0f,
        engineConfig.noteOnThresholdMs * (1.0f + 0.55f * cleanupNorm));
    engineConfig.minNoteDurationMs = juce::jlimit(10.0f, 220.0f,
        engineConfig.minNoteDurationMs * (1.0f + 0.65f * cleanupNorm));
    engineConfig.confidenceThreshold = juce::jlimit(0.05f, 0.95f,
        engineConfig.confidenceThreshold + 0.12f * cleanupNorm);

    if (srcMode == 1) // Instrument mode: full-band primary (40-2000 Hz) + high-band secondary (300-2000 Hz)
    {
        engineConfig.minFrequencyHz = 40.0f;
        engineConfig.maxFrequencyHz = 2000.0f;
        engineConfig.noteOnThresholdMs = std::min(engineConfig.noteOnThresholdMs, 15.0f + 12.0f * std::max(0.0f, cleanupNorm));
        engineConfig.noteOffThresholdMs = std::min(engineConfig.noteOffThresholdMs, 55.0f);
        engineConfig.yinThreshold = std::max(engineConfig.yinThreshold, 0.22f);

        highBandConfig = engineConfig;
        highBandConfig.minFrequencyHz = 300.0f;
        highBandConfig.maxFrequencyHz = 2000.0f;
        highBandPipeline.setConfiguration(highBandConfig);
    }
    pipeline.setConfiguration(engineConfig); // allocation-free re-prepare

    // Pre-detector gain. Confidence is the product of periodicity and signal
    // energy, so boosting here raises confidence without touching the source.
    if (engineConfig.inputGainDb != 0.0f)
    {
        const float gain = juce::Decibels::decibelsToGain(engineConfig.inputGainDb);
        float* samples = monoScratch.data();
        for (int i = 0; i < numSamples; ++i)
            samples[i] *= gain;
    }

    struct AudioProcessingFlag
    {
        std::atomic<bool>& flag;
        ~AudioProcessingFlag() { flag.store(false); }
    } audioFlag { audioProcessing };
    audioProcessing.store(true);

    const int64_t blockStartSample = pipeline.getStreamPosition();
    const int64_t blockEndSample = blockStartSample + numSamples;

    double blockPpq = 0.0;
    double blockBpm = takeBpm > 0.0 ? takeBpm : 120.0;
    bool ppqValid = false;
    bool transportAvailable = false;
    bool hostPlaying = false;
    double blockBarStartPpq = 0.0;
    bool barStartValid = false;
    double blockBeatsPerBar = 4.0;
    int blockTimeSigNumerator = 4;
    int blockTimeSigDenominator = 4;

    if (auto* playHead = getPlayHead())
    {
        if (auto position = playHead->getPosition())
        {
            transportAvailable = true;
            hostPlaying = position->getIsPlaying();

            if (auto ppq = position->getPpqPosition())
            {
                blockPpq = *ppq;
                ppqValid = true;
            }
            if (auto bpm = position->getBpm())
                if (*bpm > 0.0)
                    blockBpm = *bpm;
            if (auto timeSig = position->getTimeSignature())
            {
                blockTimeSigNumerator = juce::jmax(1, timeSig->numerator);
                blockTimeSigDenominator = juce::jmax(1, timeSig->denominator);
                blockBeatsPerBar = static_cast<double>(blockTimeSigNumerator) * 4.0
                                 / static_cast<double>(blockTimeSigDenominator);
            }
            if (auto barStart = position->getPpqPositionOfLastBarStart())
            {
                blockBarStartPpq = *barStart;
                barStartValid = true;
            }
        }
    }
    if (blockBpm > 0.0)
        hostTempoBpm.store(blockBpm, std::memory_order_relaxed);

    if (!barStartValid && ppqValid)
    {
        blockBarStartPpq = std::floor(blockPpq / blockBeatsPerBar) * blockBeatsPerBar;
        barStartValid = true;
    }

    const auto state = takeState.load(std::memory_order_relaxed);

    if (takeStartRequest.exchange(false))
    {
        if (state == TakeState::idle || state == TakeState::ready)
        {
            if (transportAvailable && !hostPlaying)
            {
                takeState.store(TakeState::armed);
            }
            else
            {
                beginTake(blockStartSample, blockPpq, blockBpm, ppqValid,
                          blockBarStartPpq, blockBeatsPerBar,
                          blockTimeSigNumerator, blockTimeSigDenominator);
            }
        }
    }

    if (takeState.load(std::memory_order_relaxed) == TakeState::armed && hostPlaying)
        beginTake(blockStartSample, blockPpq, blockBpm, ppqValid,
                  blockBarStartPpq, blockBeatsPerBar,
                  blockTimeSigNumerator, blockTimeSigDenominator);

    // --- Auto Capture: start on input, seal on silence (live / standalone) ---
    if (autoCaptureEnabled.load(std::memory_order_relaxed))
    {
        const double autoSr = getSampleRate() > 0.0 ? getSampleRate() : 44100.0;
        double sumSq = 0.0;
        for (int i = 0; i < numSamples; ++i)
        {
            const float x = monoScratch[static_cast<size_t>(i)];
            sumSq += static_cast<double>(x) * x;
        }
        const float blockRms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(numSamples)));
        const bool loud = blockRms >= juce::Decibels::decibelsToGain(kAutoCaptureThresholdDb);
        const int64_t onRequired = static_cast<int64_t>(0.025 * autoSr);

        // A neural engine reports notes a couple of seconds after the audio, so
        // the take must stay open long enough for those events to land.
        double neuralLagSec = 0.0;
        if (neuralStreamer != nullptr && neuralStreamer->isReady()
            && apvts.getRawParameterValue(ParameterIDs::engineMode) != nullptr
            && apvts.getRawParameterValue(ParameterIDs::engineMode)->load() > 0.5f)
            neuralLagSec = neuralStreamer->windowSeconds() + 0.5;

        const int64_t silenceRequired = static_cast<int64_t>((0.600 + neuralLagSec) * autoSr);
        const auto autoState = takeState.load(std::memory_order_relaxed);

        if ((autoState == TakeState::idle || autoState == TakeState::ready) && !hostPlaying)
        {
            autoCaptureSilenceSamples.store(0, std::memory_order_relaxed);
            if (loud)
            {
                const int64_t on = autoCaptureOnSamples.load(std::memory_order_relaxed) + numSamples;
                autoCaptureOnSamples.store(on, std::memory_order_relaxed);
                if (on >= onRequired)
                {
                    beginTake(blockStartSample, blockPpq, blockBpm, ppqValid,
                              blockBarStartPpq, blockBeatsPerBar,
                              blockTimeSigNumerator, blockTimeSigDenominator);
                    autoCaptureOnSamples.store(0, std::memory_order_relaxed);
                }
            }
            else
            {
                autoCaptureOnSamples.store(0, std::memory_order_relaxed);
            }
        }
        else if (autoState == TakeState::recording && !hostPlaying)
        {
            autoCaptureOnSamples.store(0, std::memory_order_relaxed);
            if (!loud)
            {
                const int64_t quiet = autoCaptureSilenceSamples.load(std::memory_order_relaxed) + numSamples;
                autoCaptureSilenceSamples.store(quiet, std::memory_order_relaxed);
                if (quiet >= silenceRequired)
                {
                    endTake(blockEndSample, blockPpq);
                    autoCaptureSilenceSamples.store(0, std::memory_order_relaxed);
                }
            }
            else
            {
                autoCaptureSilenceSamples.store(0, std::memory_order_relaxed);
            }
        }
    }

    // A DAW transport stop closes the take at the stop boundary. The next
    // block is not needed, so this happens before the detector runs.
    if (takeState.load(std::memory_order_relaxed) == TakeState::recording
        && transportAvailable && wasHostPlaying && !hostPlaying)
        endTake(blockStartSample, blockPpq);

    auto ppqAt = [&](int64_t sample) -> double
    {
        if (!takePpqValid)
            return 0.0;

        if (ppqValid)
            return blockPpq
                 + (static_cast<double>(sample - blockStartSample) / takeSampleRate)
                       * (blockBpm / 60.0);

        return takeStartPpq
             + (static_cast<double>(sample - takeStartSample) / takeSampleRate)
                   * (takeBpm / 60.0);
    };

    // Reset KeyDetector whenever playback starts/restarts or loops backward
    if (transportAvailable
        && ((!wasHostPlaying && hostPlaying)
            || (ppqValid && lastHostPpqValid && blockPpq < lastHostPpq - 0.25)))
    {
        liveKeyDetector.reset();
        uiDetectedKeyValid.store(false);
        uiDetectedKeyConf.store(0);
        observedPitchMask.store(0);
    }

    // Gentle decay after prolonged silence (~2.5s) in live mode so new phrases adapt cleanly
    {
        double sumSq = 0.0;
        for (int i = 0; i < numSamples; ++i)
            sumSq += static_cast<double>(monoScratch[static_cast<size_t>(i)]) * monoScratch[static_cast<size_t>(i)];
        const float blockRms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(numSamples)));
        if (blockRms < 0.002f)
        {
            silenceSamplesAccum += numSamples;
            const int sr = static_cast<int>(getSampleRate() > 0.0 ? getSampleRate() : 44100.0);
            if (silenceSamplesAccum > sr * 2.5)
            {
                liveKeyDetector.decay(0.85f);
                silenceSamplesAccum = sr * 2; // decay periodically while silent
            }
        }
        else
        {
            silenceSamplesAccum = 0;
        }
    }

    const bool capturingTake = takeState.load(std::memory_order_relaxed) == TakeState::recording;

    const bool scaleLockOn = apvts.getRawParameterValue(ParameterIDs::scaleLock) != nullptr
                           && apvts.getRawParameterValue(ParameterIDs::scaleLock)->load() >= 0.5f;
    const int scaleRootPc = apvts.getRawParameterValue(ParameterIDs::scaleRoot) != nullptr
                          ? static_cast<int>(apvts.getRawParameterValue(ParameterIDs::scaleRoot)->load())
                          : 9;
    const auto scaleTypeVal = static_cast<ScaleType>(
        apvts.getRawParameterValue(ParameterIDs::scaleType) != nullptr
            ? static_cast<int>(apvts.getRawParameterValue(ParameterIDs::scaleType)->load())
            : 2);
    const uint16_t activeMask = ScaleEngine::getScaleMask(scaleTypeVal, scaleRootPc,
                                                          customScaleMask.load(std::memory_order_relaxed));
    const int stickinessPct = apvts.getRawParameterValue(ParameterIDs::scaleStickiness) != nullptr
                            ? static_cast<int>(apvts.getRawParameterValue(ParameterIDs::scaleStickiness)->load())
                            : 70;
    const bool chordsOn = apvts.getRawParameterValue(ParameterIDs::chordEnable) != nullptr
                        && apvts.getRawParameterValue(ParameterIDs::chordEnable)->load() >= 0.5f;
    const auto chordModeVal = chordsOn
        ? static_cast<ChordMode>(
              apvts.getRawParameterValue(ParameterIDs::chordMode) != nullptr
                  ? static_cast<int>(apvts.getRawParameterValue(ParameterIDs::chordMode)->load())
                  : 1)
        : ChordMode::Off;
    const bool velSensOn = apvts.getRawParameterValue(ParameterIDs::velocityEnable) == nullptr
                         || apvts.getRawParameterValue(ParameterIDs::velocityEnable)->load() >= 0.5f;
    const int fixedVelVal = apvts.getRawParameterValue(ParameterIDs::fixedVelocity) != nullptr
                          ? juce::jlimit(1, 127, static_cast<int>(apvts.getRawParameterValue(ParameterIDs::fixedVelocity)->load()))
                          : 100;
    const bool voiceLeadOn = apvts.getRawParameterValue(ParameterIDs::chordVoiceLead) == nullptr
                           || apvts.getRawParameterValue(ParameterIDs::chordVoiceLead)->load() >= 0.5f;

    auto resolveVelocity = [&](int dynVel) -> int
    {
        return velSensOn ? juce::jlimit(1, 127, dynVel) : fixedVelVal;
    };

    auto applyVoiceLeading = [&](std::array<int, 4>& notes, int count)
    {
        if (!voiceLeadOn || count <= 1)
            return;
        ScaleEngine::voiceLeadChord(notes, count, lastChordCenterMidi);
        int sum = 0;
        for (int k = 0; k < count; ++k)
            sum += notes[static_cast<size_t>(k)];
        lastChordCenterMidi = juce::jlimit(44, 78, sum / count);
    };

    auto updateUiChord = [this](const std::array<int, 4>& notes, int count)
    {
        const int c = juce::jlimit(0, 4, count);
        for (int i = 0; i < 4; ++i)
            uiActiveChordNotes[static_cast<size_t>(i)].store(i < c ? notes[static_cast<size_t>(i)] : -1,
                                                             std::memory_order_relaxed);
        uiActiveChordCount.store(c, std::memory_order_relaxed);
    };

    // --- Live neural transcription -----------------------------------------
    const int liveEngine = apvts.getRawParameterValue(ParameterIDs::engineMode) != nullptr
        ? static_cast<int>(apvts.getRawParameterValue(ParameterIDs::engineMode)->load())
        : 0;

    if (liveEngine != neuralRequestedMode.load(std::memory_order_relaxed))
    {
        neuralRequestedMode.store(liveEngine, std::memory_order_relaxed);
        triggerAsyncUpdate();
    }

    if (neuralStreamer != nullptr && liveEngine != 0)
        neuralStreamer->pushAudio(monoScratch.data(), numSamples);

    const bool neuralNow = liveEngine != 0 && neuralStreamer != nullptr
                        && neuralStreamer->isReady();

    // Leaving neural mode must not leave notes hanging in the host.
    if (neuralTookOver && !neuralNow)
    {
        const int channel = juce::jlimit(1, 16, engineConfig.midiChannel);
        for (int n = 0; n < 128; ++n)
        {
            if (!neuralOpen[static_cast<size_t>(n)])
                continue;

            const int out = neuralOutputNote[static_cast<size_t>(n)] >= 0
                ? neuralOutputNote[static_cast<size_t>(n)]
                : n;
            emitNoteRaw(midiBuffer, channel, out, 0, 0, false);
            neuralOpen[static_cast<size_t>(n)] = false;
            neuralOutputNote[static_cast<size_t>(n)] = -1;

            if (capturingTake)
                captureNeuralNoteOff(out, blockEndSample, ppqAt(blockEndSample));
        }
    }

    neuralTookOver = neuralNow;

    if (neuralTookOver)
        processNeuralMidi(midiBuffer, blockStartSample, numSamples,
                          blockPpq, ppqValid, blockBpm, capturingTake);

    if (srcMode == 0) // Voice (Mono)
    {
        NoteEvent events[32];
        const int numEvents = pipeline.process(monoScratch.data(), numSamples, events, 32);

        for (int i = 0; i < numEvents; ++i)
        {
            const NoteEvent& event = events[i];
            const int channel = event.channel >= 1 && event.channel <= 16 ? event.channel
                                                                          : engineConfig.midiChannel;

            int offset = static_cast<int>(event.eventSample - blockStartSample);
            offset = juce::jlimit(0, juce::jmax(0, numSamples - 1), offset);

            if (event.isNoteOn())
            {
                const int velocity = resolveVelocity(event.velocity);
                const int rawTransposed = juce::jlimit(0, 127, event.note + uiTranspose.load());
                const int rawPc = ((rawTransposed % 12) + 12) % 12;
                observedPitchMask.fetch_or(static_cast<uint16_t>(1u << rawPc), std::memory_order_relaxed);

                // Feed raw unquantized note to KeyDetector so locking a key doesn't bias key detection
                liveKeyDetector.addMidiNote(rawTransposed, 1.0f);
                const auto detected = liveKeyDetector.detect();
                if (detected.valid)
                {
                    uiDetectedKeyRoot.store(detected.rootPc);
                    uiDetectedKeyType.store(static_cast<int>(detected.type));
                    uiDetectedKeyConf.store(detected.confidencePercent);
                    uiDetectedKeyValid.store(true);
                }

                int outRoot = rawTransposed;
                if (scaleLockOn)
                {
                    outRoot = ScaleEngine::quantizeNote(outRoot, scaleRootPc, activeMask,
                                                        stickinessPct, pipeline.getLastCents(),
                                                        lastQuantizedNote);
                    lastQuantizedNote = outRoot;

                    // Auto-Tune style: if quantized pitch matches the currently held note,
                    // keep holding smoothly without retriggering.
                    if (outRoot == activeNote && activeChordCount > 0)
                        continue;
                }

                // Close any previously sounding notes cleanly before starting the new note/chord
                if (activeChordCount > 0)
                {
                    if (capturingTake)
                        captureTakeNoteOff(event.startSample, ppqAt(event.startSample));
                    for (int c = 0; c < activeChordCount; ++c)
                    {
                        const int n = activeChordNotes[static_cast<size_t>(c)];
                        if (n >= 0)
                            emitNote(midiBuffer, activeChannel, n, 0, offset, false);
                    }
                }

                std::array<int, 4> chordNotes { outRoot, -1, -1, -1 };
                const int chordCount = ScaleEngine::expandChord(outRoot, chordModeVal, activeMask, chordNotes);
                applyVoiceLeading(chordNotes, chordCount);

                if (capturingTake)
                    captureTakeNoteOn(chordNotes.data(), chordCount, channel, velocity,
                                      event.startSample, ppqAt(event.startSample));

                for (int c = 0; c < chordCount; ++c)
                    emitNote(midiBuffer, channel, chordNotes[static_cast<size_t>(c)], velocity, offset, true);

                lastNote = outRoot;
                lastChannel = channel;
                activeNote = outRoot;
                activeChannel = channel;
                activeChordNotes = chordNotes;
                activeChordCount = chordCount;
                updateUiChord(chordNotes, chordCount);
                uiLastNote.store(outRoot);
                uiLastVelocity.store(velocity);
                midiFlash.fetch_add(1);
            }
            else if (event.isNoteOff())
            {
                if (capturingTake)
                    captureTakeNoteOff(event.endSample, ppqAt(event.endSample));

                if (activeChordCount > 0)
                {
                    for (int c = 0; c < activeChordCount; ++c)
                    {
                        const int n = activeChordNotes[static_cast<size_t>(c)];
                        if (n >= 0)
                            emitNote(midiBuffer, activeChannel, n, 0, offset, false);
                    }
                    activeChordNotes = { -1, -1, -1, -1 };
                    activeChordCount = 0;
                    activeNote = -1;
                }
                else if (activeNote >= 0)
                {
                    emitNote(midiBuffer, activeChannel, activeNote, 0, offset, false);
                    activeNote = -1;
                }
                updateUiChord({ -1, -1, -1, -1 }, 0);
                lastNote = -1;
                midiFlash.fetch_add(1);
            }
        }
    }
    else if (srcMode == 1) // Instrument mode: Full-band primary + High-band upper voice when bass is active
    {
        double lowSq = 0.0;
        double highSq = 0.0;
        for (int i = 0; i < numSamples; ++i)
        {
            const float x = monoScratch[static_cast<size_t>(i)];
            const float lo = lowBandFilter.processSample(x);
            const float hi = highBandFilter.processSample(x);
            highScratch[static_cast<size_t>(i)] = hi;
            lowSq += static_cast<double>(lo) * lo;
            highSq += static_cast<double>(hi) * hi;
        }
        const float lowRms = static_cast<float>(std::sqrt(lowSq / static_cast<double>(numSamples)));
        const float highRms = static_cast<float>(std::sqrt(highSq / static_cast<double>(numSamples)));

        NoteEvent mainEvents[16];
        NoteEvent highEvents[16];
        const int numMain = pipeline.process(monoScratch.data(), numSamples, mainEvents, 16);
        const int numHigh = highBandPipeline.process(highScratch.data(), numSamples, highEvents, 16);
        const int ch = juce::jlimit(1, 16, engineConfig.midiChannel);
        bool bandChanged = false;
        int latestVel = uiLastVelocity.load();

        for (int i = 0; i < numMain; ++i)
        {
            const auto& ev = mainEvents[i];
            if (ev.isNoteOn())
            {
                const int raw = juce::jlimit(0, 127, ev.note + uiTranspose.load());
                liveKeyDetector.addMidiNote(raw, 1.0f);
                int outN = scaleLockOn
                    ? ScaleEngine::quantizeNote(raw, scaleRootPc, activeMask, stickinessPct,
                                                pipeline.getLastCents(), lastQuantizedLowNote)
                    : raw;
                lastQuantizedLowNote = outN;
                if (outN != activeLowNote)
                {
                    if (activeLowNote >= 0)
                        emitNote(midiBuffer, ch, activeLowNote, 0, 0, false);
                    activeLowNote = outN;
                    latestVel = resolveVelocity(ev.velocity);
                    emitNote(midiBuffer, ch, activeLowNote, latestVel, 0, true);
                    bandChanged = true;
                }
            }
            else if (ev.isNoteOff() && activeLowNote >= 0)
            {
                emitNote(midiBuffer, ch, activeLowNote, 0, 0, false);
                activeLowNote = -1;
                bandChanged = true;
            }
        }

        for (int i = 0; i < numHigh; ++i)
        {
            const auto& ev = highEvents[i];
            if (ev.isNoteOn())
            {
                // Only add secondary upper voice when a low/bass note (< C4) is active
                if (activeLowNote < 0 || activeLowNote >= 60)
                    continue;
                const int raw = juce::jlimit(0, 127, ev.note + uiTranspose.load());
                const int interval = raw - activeLowNote;
                const bool isHarmonic = (interval % 12 == 0) || (interval == 19) || (highRms < lowRms * 0.35f);
                if (isHarmonic)
                    continue;

                liveKeyDetector.addMidiNote(raw, 0.8f);
                int outN = scaleLockOn
                    ? ScaleEngine::quantizeNote(raw, scaleRootPc, activeMask, stickinessPct,
                                                highBandPipeline.getLastCents(), lastQuantizedHighNote)
                    : raw;
                lastQuantizedHighNote = outN;
                if (outN != activeHighNote && outN != activeLowNote)
                {
                    if (activeHighNote >= 0)
                        emitNote(midiBuffer, ch, activeHighNote, 0, 0, false);
                    activeHighNote = outN;
                    latestVel = resolveVelocity(ev.velocity);
                    emitNote(midiBuffer, ch, activeHighNote, latestVel, 0, true);
                    bandChanged = true;
                }
            }
            else if (ev.isNoteOff() && activeHighNote >= 0)
            {
                emitNote(midiBuffer, ch, activeHighNote, 0, 0, false);
                activeHighNote = -1;
                bandChanged = true;
            }
        }

        if (bandChanged)
        {
            const auto detected = liveKeyDetector.detect();
            if (detected.valid)
            {
                uiDetectedKeyRoot.store(detected.rootPc);
                uiDetectedKeyType.store(static_cast<int>(detected.type));
                uiDetectedKeyConf.store(detected.confidencePercent);
                uiDetectedKeyValid.store(true);
            }

            std::array<int, 4> combined { -1, -1, -1, -1 };
            int combinedCount = 0;
            if (activeLowNote >= 0)
                combined[static_cast<size_t>(combinedCount++)] = activeLowNote;
            if (activeHighNote >= 0 && activeHighNote != activeLowNote)
                combined[static_cast<size_t>(combinedCount++)] = activeHighNote;

            if (capturingTake)
            {
                captureTakeNoteOff(blockStartSample, ppqAt(blockStartSample));
                if (combinedCount > 0)
                    captureTakeNoteOn(combined.data(), combinedCount, ch, latestVel,
                                      blockStartSample, ppqAt(blockStartSample));
            }

            activeChordNotes = combined;
            activeChordCount = combinedCount;
            activeNote = combinedCount > 0 ? combined[0] : -1;
            activeChannel = ch;
            updateUiChord(combined, combinedCount);
            if (combinedCount > 0)
            {
                lastNote = combined[0];
                uiLastNote.store(combined[0]);
                uiLastVelocity.store(latestVel);
            }
            midiFlash.fetch_add(1);
        }
    }

    if (srcMode == 2)
    {
        // Poly / Chords mode: feed sliding 4096-sample ring buffer and run PolyphonicDetector
        for (int i = 0; i < numSamples; ++i)
        {
            if (polyRingFill < PolyphonicDetector::kFftSize)
            {
                polyRing[static_cast<size_t>(polyRingFill++)] = monoScratch[static_cast<size_t>(i)];
            }
            else
            {
                std::memmove(polyRing.data(), polyRing.data() + 1,
                             (PolyphonicDetector::kFftSize - 1) * sizeof(float));
                polyRing[PolyphonicDetector::kFftSize - 1] = monoScratch[static_cast<size_t>(i)];
            }
        }
        polyHopAccum += numSamples;

        if (polyRingFill >= PolyphonicDetector::kFftSize && polyHopAccum >= 1024)
        {
            polyHopAccum = 0;
            std::array<int, 4> polyNotes { -1, -1, -1, -1 };
            int polyCount = 0;
            std::array<float, 12> chroma {};
            int polyVel = 96;
            polyDetector.process(polyRing.data(), PolyphonicDetector::kFftSize,
                                 0.004f, ghostCleanupPct, polyNotes, polyCount, chroma, polyVel);

            const int vel = resolveVelocity(
                juce::roundToInt(static_cast<float>(polyVel) * engineConfig.velocitySensitivity));

            liveKeyDetector.addChroma(chroma, 0.25f);
            const auto detected = liveKeyDetector.detect();
            if (detected.valid)
            {
                uiDetectedKeyRoot.store(detected.rootPc);
                uiDetectedKeyType.store(static_cast<int>(detected.type));
                uiDetectedKeyConf.store(detected.confidencePercent);
                uiDetectedKeyValid.store(true);
            }

            if (scaleLockOn && polyCount > 0)
            {
                polyCount = ScaleEngine::quantizeChord(polyNotes, polyCount, scaleRootPc,
                                                       activeMask, stickinessPct);
            }

            // Per-note diffing: keep held chord notes sounding continuously when a counter-melody moves
            bool changed = (polyCount != activeChordCount);
            if (!changed)
            {
                for (int c = 0; c < polyCount; ++c)
                {
                    if (polyNotes[static_cast<size_t>(c)] != activeChordNotes[static_cast<size_t>(c)])
                    {
                        changed = true;
                        break;
                    }
                }
            }

            if (changed)
            {
                const int ch = juce::jlimit(1, 16, engineConfig.midiChannel);
                auto containsNote = [](const std::array<int, 4>& arr, int cnt, int note)
                {
                    for (int k = 0; k < cnt; ++k)
                        if (arr[static_cast<size_t>(k)] == note)
                            return true;
                    return false;
                };

                // Turn off only notes that left
                for (int c = 0; c < activeChordCount; ++c)
                {
                    const int n = activeChordNotes[static_cast<size_t>(c)];
                    if (n >= 0 && !containsNote(polyNotes, polyCount, n))
                        emitNote(midiBuffer, ch, n, 0, 0, false);
                }

                // Turn on only newly added notes
                for (int c = 0; c < polyCount; ++c)
                {
                    const int n = polyNotes[static_cast<size_t>(c)];
                    if (n >= 0 && !containsNote(activeChordNotes, activeChordCount, n))
                        emitNote(midiBuffer, ch, n, vel, 0, true);
                }

                if (capturingTake)
                {
                    if (activeChordCount > 0)
                        captureTakeNoteOff(blockStartSample, ppqAt(blockStartSample));
                    if (polyCount > 0)
                        captureTakeNoteOn(polyNotes.data(), polyCount, ch, vel,
                                          blockStartSample, ppqAt(blockStartSample));
                }

                activeChordNotes = polyNotes;
                activeChordCount = polyCount;
                updateUiChord(polyNotes, polyCount);

                if (polyCount > 0)
                {
                    activeNote = polyNotes[0];
                    activeChannel = ch;
                    uiCurrentNote.store(polyNotes[0]);
                    uiLastNote.store(polyNotes[0]);
                    uiLastVelocity.store(vel);
                    midiFlash.fetch_add(1);
                }
                else
                {
                    activeNote = -1;
                    uiCurrentNote.store(-1);
                }
            }
        }
    }

    uiConfidence.store(srcMode == 1
        ? std::max(pipeline.getLastConfidence(), highBandPipeline.getLastConfidence())
        : pipeline.getLastConfidence());
    if (srcMode == 0)
        uiCurrentNote.store(pipeline.getCurrentNote());
    else if (srcMode == 1)
        uiCurrentNote.store(activeNote);
    uiRms.store(pipeline.getLastRms());
    uiFrequency.store(pipeline.getLastFrequencyHz());
    uiCents.store(pipeline.getLastCents());
    uiNoteOnCount.store(pipeline.getNoteOnCount());
    uiNoteOffCount.store(pipeline.getNoteOffCount());
    uiWindowSize.store(pipeline.getWindowSize());
    uiHopSize.store(pipeline.getHopSize());
    uiSampleRate.store(pipeline.getSampleRate());

    // Run vocal expression extraction and optionally emit MIDI CCs / Pitch Bend
    ExpressionFrame expFrame;
    expressionEngine.process(monoScratch.data(), numSamples,
                             pipeline.isLastVoiced(), pipeline.getLastCents(),
                             pipeline.getLastRms(), expFrame);

    const float expVals[4] = {
        expFrame.amplitude,
        expressionEngine.getNormalizedWarmth(),
        expFrame.brightness,
        expressionEngine.getNormalizedVibrato()
    };

    uiExpAmplitude.store(expVals[0]);
    uiExpWarmth.store(expVals[1]);
    uiExpBrightness.store(expVals[2]);
    uiExpVibrato.store(expVals[3]);

    const int ccMidiVals[4] = {
        juce::jlimit(0, 127, juce::roundToInt(expVals[0] * 127.0f)),
        juce::jlimit(0, 127, juce::roundToInt(expVals[1] * 127.0f)),
        juce::jlimit(0, 127, juce::roundToInt(expVals[2] * 127.0f)),
        juce::jlimit(0, 127, juce::roundToInt(expVals[3] * 127.0f))
    };
    for (int i = 0; i < 4; ++i)
        uiCcValues[static_cast<size_t>(i)].store(ccMidiVals[i]);

    const bool midiOutOn = apvts.getRawParameterValue(ParameterIDs::midiOutEnable) == nullptr
                         || apvts.getRawParameterValue(ParameterIDs::midiOutEnable)->load() >= 0.5f;

    const bool expMidiOn = midiOutOn && apvts.getRawParameterValue(ParameterIDs::expressionEnable) != nullptr
                         && apvts.getRawParameterValue(ParameterIDs::expressionEnable)->load() >= 0.5f;
    if (expMidiOn)
    {
        const char* enableIds[4] = {
            ParameterIDs::cc1Enable, ParameterIDs::cc2Enable,
            ParameterIDs::cc3Enable, ParameterIDs::cc4Enable
        };
        const char* numIds[4] = {
            ParameterIDs::cc1Number, ParameterIDs::cc2Number,
            ParameterIDs::cc3Number, ParameterIDs::cc4Number
        };
        const int ch = juce::jlimit(1, 16, engineConfig.midiChannel);

        for (int i = 0; i < 4; ++i)
        {
            const bool slotOn = apvts.getRawParameterValue(enableIds[i]) != nullptr
                              && apvts.getRawParameterValue(enableIds[i])->load() >= 0.5f;
            if (!slotOn)
                continue;

            const int ccNum = apvts.getRawParameterValue(numIds[i]) != nullptr
                            ? juce::jlimit(1, 127, static_cast<int>(apvts.getRawParameterValue(numIds[i])->load()))
                            : (i + 1);
            const int val = ccMidiVals[i];
            if (val != lastSentCc[static_cast<size_t>(i)])
            {
                lastSentCc[static_cast<size_t>(i)] = val;
                midiBuffer.addEvent(juce::MidiMessage::controllerEvent(ch, ccNum, val), 0);
#if JUCE_STANDALONE_APPLICATION
                if (midiSink != nullptr)
                    midiSink->pushControlChange(ch, ccNum, val);
#endif
            }
        }
    }

    const bool pbOn = midiOutOn && apvts.getRawParameterValue(ParameterIDs::pitchBendEnable) != nullptr
                    && apvts.getRawParameterValue(ParameterIDs::pitchBendEnable)->load() >= 0.5f;
    const bool intelliBendOn = apvts.getRawParameterValue(ParameterIDs::intelliBend) == nullptr
                             || apvts.getRawParameterValue(ParameterIDs::intelliBend)->load() >= 0.5f;
    if (pbOn && activeNote >= 0 && pipeline.isLastVoiced())
    {
        const int pbRange = apvts.getRawParameterValue(ParameterIDs::pitchBendRange) != nullptr
                          ? juce::jlimit(2, 48, static_cast<int>(apvts.getRawParameterValue(ParameterIDs::pitchBendRange)->load()))
                          : 12;
        const float rawCents = pipeline.getLastCents();
        // IntelliBend: anchor pitch bend to center (0) while settled within +/-35 cents of a note
        const float effectiveCents = (intelliBendOn && std::abs(rawCents) < 35.0f) ? 0.0f : rawCents;
        const float semitones = effectiveCents / 100.0f;
        const float norm = juce::jlimit(-1.0f, 1.0f, semitones / static_cast<float>(pbRange));
        const int pb14 = juce::jlimit(0, 16383, 8192 + juce::roundToInt(norm * 8191.0f));
        if (pb14 != lastSentPitchBend)
        {
            lastSentPitchBend = pb14;
            const int ch = juce::jlimit(1, 16, engineConfig.midiChannel);
            midiBuffer.addEvent(juce::MidiMessage::pitchWheel(ch, pb14), 0);
#if JUCE_STANDALONE_APPLICATION
            if (midiSink != nullptr)
                midiSink->pushPitchBend(ch, pb14);
#endif
        }
    }

    // Percussion / Beatbox Triggers (Phase F)
    {
        const int trainIdx = trainingSlotIndex.load(std::memory_order_relaxed);
        const int reqPreviewSlot = previewTriggerSlotRequest.exchange(-1, std::memory_order_relaxed);
        if (reqPreviewSlot >= 0 && reqPreviewSlot < TransientDetector::kNumSlots)
        {
            const int note = transientDetector.slot(reqPreviewSlot).midiNote;
            const int drumCh = 10;
            emitNoteRaw(midiBuffer, drumCh, note, 110, 0, true);
            emitNoteRaw(midiBuffer, drumCh, note, 0, juce::jmax(1, numSamples - 1), false);
            lastTriggeredSlot.store(reqPreviewSlot, std::memory_order_relaxed);
            midiFlash.fetch_add(1);
        }
        else if (trainIdx >= 0 || transientDetector.hasAnyTrainedSlot())
        {
            TriggerHit hit;
            TriggerFeature feat;
            if (transientDetector.process(monoScratch.data(), numSamples,
                                          triggerSensitivity.load(std::memory_order_relaxed),
                                          hit, feat))
            {
                if (trainIdx >= 0 && trainIdx < TransientDetector::kNumSlots)
                {
                    if (transientDetector.slot(trainIdx).addTake(feat))
                        uiTriggerTakeCounts[static_cast<size_t>(trainIdx)].store(
                            transientDetector.slot(trainIdx).takeCount, std::memory_order_relaxed);
                    lastTriggeredSlot.store(trainIdx, std::memory_order_relaxed);
                }
                else if (hit.slotIndex >= 0 && hit.midiNote >= 0)
                {
                    const int drumCh = 10;
                    const int vel = resolveVelocity(hit.velocity);
                    emitNoteRaw(midiBuffer, drumCh, hit.midiNote, vel, 0, true);
                    emitNoteRaw(midiBuffer, drumCh, hit.midiNote, 0, juce::jmax(1, numSamples - 1), false);
                    lastTriggeredSlot.store(hit.slotIndex, std::memory_order_relaxed);
                    midiFlash.fetch_add(1);
                }
            }
        }
    }

    // Optional Built-in 4-Voice Preview Synth (Phase G)
    const bool previewOn = apvts.getRawParameterValue(ParameterIDs::previewAudio) != nullptr
                         && apvts.getRawParameterValue(ParameterIDs::previewAudio)->load() >= 0.5f;
    if (previewOn)
    {
        const double sr = getSampleRate() > 0.0 ? getSampleRate() : 44100.0;
        for (int v = 0; v < 4; ++v)
        {
            const int targetNote = (v < activeChordCount) ? activeChordNotes[static_cast<size_t>(v)] : -1;
            auto& pv = previewVoices[static_cast<size_t>(v)];
            if (targetNote >= 0)
            {
                pv.midiNote = targetNote;
                pv.gate = true;
            }
            else
            {
                pv.gate = false;
            }
        }

        for (int i = 0; i < numSamples; ++i)
        {
            float mix = 0.0f;
            for (auto& pv : previewVoices)
            {
                const float targetEnv = pv.gate ? 1.0f : 0.0f;
                const float coeff = pv.gate ? 0.015f : 0.004f;
                pv.env += coeff * (targetEnv - pv.env);
                if (pv.env > 0.0005f && pv.midiNote >= 0)
                {
                    const double freq = 440.0 * std::pow(2.0, static_cast<double>(pv.midiNote - 69) / 12.0);
                    pv.phase += freq / sr;
                    if (pv.phase >= 1.0)
                        pv.phase -= 1.0;
                    const float sine = std::sin(static_cast<float>(pv.phase * 6.283185307179586));
                    const float tri = 2.0f * std::abs(2.0f * static_cast<float>(pv.phase) - 1.0f) - 1.0f;
                    mix += (0.65f * sine + 0.35f * tri) * pv.env * 0.14f;
                }
            }
            for (int ch = 0; ch < numChannels; ++ch)
                buffer.getWritePointer(ch)[i] += mix;
        }
    }

    const double blockEndPpq = ppqAt(blockEndSample);
    lastBlockEndSample.store(blockEndSample);
    lastBlockEndPpq.store(blockEndPpq);
    audioBlockCounter.fetch_add(1);

    if (takeStopRequest.exchange(false))
    {
        if (takeState.load(std::memory_order_relaxed) == TakeState::recording)
            endTake(blockEndSample, blockEndPpq);
        else if (takeState.load(std::memory_order_relaxed) == TakeState::armed)
            takeState.store(TakeState::idle);
    }

    wasHostPlaying = hostPlaying;
    lastHostPpq = blockPpq;
    lastHostPpqValid = ppqValid;
}

void MelodifyAudioProcessor::handleAsyncUpdate()
{
    startNeuralEngineForCurrentMode();
}

void MelodifyAudioProcessor::startNeuralEngineForCurrentMode()
{
    if (neuralStreamer == nullptr)
        return;

    const int mode = apvts.getRawParameterValue(ParameterIDs::engineMode) != nullptr
        ? static_cast<int>(apvts.getRawParameterValue(ParameterIDs::engineMode)->load())
        : 0;
    neuralRequestedMode.store(mode, std::memory_order_relaxed);

    if (mode == 0)
    {
        neuralStreamer->stop();
        neuralModelState.store(0, std::memory_order_relaxed);
        neuralWindowSec.store(0.0, std::memory_order_relaxed);
        return;
    }

    const auto model = liveBasicPitchModel();
    if (model == juce::File() || !model.existsAsFile())
    {
        neuralStreamer->stop();
        neuralModelState.store(3, std::memory_order_relaxed);
        return;
    }

    neuralModelState.store(1, std::memory_order_relaxed);
    neuralStreamer->start("basic-pitch", model.getFullPathName().toStdString(), "",
                          getSampleRate() > 0.0 ? getSampleRate() : 44100.0);
    neuralWindowSec.store(neuralStreamer->windowSeconds(), std::memory_order_relaxed);
}

void MelodifyAudioProcessor::stopNeuralEngine()
{
    if (neuralStreamer != nullptr)
        neuralStreamer->stop();
    neuralModelState.store(0, std::memory_order_relaxed);
    neuralWindowSec.store(0.0, std::memory_order_relaxed);
}

int MelodifyAudioProcessor::getLiveEngineMode() const noexcept
{
    const auto* p = apvts.getRawParameterValue(ParameterIDs::engineMode);
    return p != nullptr ? static_cast<int>(p->load()) : 0;
}

bool MelodifyAudioProcessor::isNeuralEngineReady() const noexcept
{
    return neuralStreamer != nullptr && neuralStreamer->isReady();
}

bool MelodifyAudioProcessor::isNeuralEngineActive() const noexcept
{
    return getLiveEngineMode() != 0 && isNeuralEngineReady();
}

juce::String MelodifyAudioProcessor::getNeuralStatusText() const
{
    if (getLiveEngineMode() == 0)
        return "DSP detector (low latency)";

    if (neuralStreamer == nullptr)
        return "Neural engine unavailable";

    if (neuralStreamer->isReady())
    {
        const auto window = neuralStreamer->windowSeconds();
        return "Basic Pitch ready - " + juce::String(window, 1) + " s window";
    }

    if (neuralStreamer->hasFailed())
        return juce::String(neuralStreamer->statusMessage());

    if (neuralModelState.load(std::memory_order_relaxed) == 3)
        return "Basic Pitch model not found - install Models/basic_pitch";

    return "Loading Basic Pitch model...";
}

void MelodifyAudioProcessor::processNeuralMidi(juce::MidiBuffer& midiBuffer,
                                               int64_t blockStartSample,
                                               int numSamples,
                                               double blockPpq,
                                               bool ppqValid,
                                               double blockBpm,
                                               bool capturingTake)
{
    if (neuralStreamer == nullptr)
        return;

    neuralEventScratch.clear();
    neuralStreamer->drainEvents(neuralEventScratch);
    if (neuralEventScratch.empty())
        return;

    juce::ignoreUnused(numSamples);

    const int channel = juce::jlimit(1, 16, engineConfig.midiChannel);
    const int transpose = apvts.getRawParameterValue(ParameterIDs::transpose) != nullptr
        ? static_cast<int>(apvts.getRawParameterValue(ParameterIDs::transpose)->load()) : 0;

    const bool scaleLockOn = apvts.getRawParameterValue(ParameterIDs::scaleLock) != nullptr
        && apvts.getRawParameterValue(ParameterIDs::scaleLock)->load() >= 0.5f;
    const int scaleRootPc = apvts.getRawParameterValue(ParameterIDs::scaleRoot) != nullptr
        ? static_cast<int>(apvts.getRawParameterValue(ParameterIDs::scaleRoot)->load()) : 9;
    const auto scaleTypeVal = static_cast<ScaleType>(
        apvts.getRawParameterValue(ParameterIDs::scaleType) != nullptr
            ? static_cast<int>(apvts.getRawParameterValue(ParameterIDs::scaleType)->load()) : 2);
    const uint16_t mask = ScaleEngine::getScaleMask(scaleTypeVal, scaleRootPc,
                                                    customScaleMask.load(std::memory_order_relaxed));
    const int stickiness = apvts.getRawParameterValue(ParameterIDs::scaleStickiness) != nullptr
        ? static_cast<int>(apvts.getRawParameterValue(ParameterIDs::scaleStickiness)->load()) : 70;

    const bool velSensOn = apvts.getRawParameterValue(ParameterIDs::velocityEnable) == nullptr
        || apvts.getRawParameterValue(ParameterIDs::velocityEnable)->load() >= 0.5f;
    const int fixedVel = apvts.getRawParameterValue(ParameterIDs::fixedVelocity) != nullptr
        ? juce::jlimit(1, 127, static_cast<int>(
            apvts.getRawParameterValue(ParameterIDs::fixedVelocity)->load())) : 100;

    auto ppqAt = [&](int64_t sample) -> double
    {
        if (!ppqValid && takeBpm <= 0.0)
            return 0.0;
        if (ppqValid)
            return blockPpq + (static_cast<double>(sample - blockStartSample) / takeSampleRate)
                           * (blockBpm / 60.0);
        return takeStartPpq + (static_cast<double>(sample - takeStartSample) / takeSampleRate)
                           * (takeBpm / 60.0);
    };

    for (const auto& event : neuralEventScratch)
    {
        const int source = juce::jlimit(0, 127, event.note);

        if (event.noteOn)
        {
            if (neuralOpen[static_cast<size_t>(source)])
                continue;

            int out = juce::jlimit(0, 127, source + transpose);
            if (scaleLockOn)
                out = ScaleEngine::quantizeNote(out, scaleRootPc, mask, stickiness, 0.0f, -1);
            out = juce::jlimit(0, 127, out);

            const int velocity = velSensOn
                ? juce::jlimit(1, 127, event.velocity)
                : fixedVel;

            emitNoteRaw(midiBuffer, channel, out, velocity, 0, true);
            neuralOpen[static_cast<size_t>(source)] = true;
            neuralOutputNote[static_cast<size_t>(source)] = out;

            if (capturingTake)
                captureNeuralNoteOn(out, channel, velocity,
                                    juce::jmax(event.sample, takeStartSample),
                                    ppqAt(juce::jmax(event.sample, takeStartSample)));

            liveKeyDetector.addMidiNote(out, 1.0f);
            const auto detected = liveKeyDetector.detect();
            if (detected.valid)
            {
                uiDetectedKeyRoot.store(detected.rootPc);
                uiDetectedKeyType.store(static_cast<int>(detected.type));
                uiDetectedKeyConf.store(detected.confidencePercent);
                uiDetectedKeyValid.store(true);
            }
            const int pc = ((out % 12) + 12) % 12;
            observedPitchMask.fetch_or(static_cast<uint16_t>(1u << pc), std::memory_order_relaxed);

            lastNote = out;
            activeNote = out;
            activeChannel = channel;
            uiLastNote.store(out);
            uiCurrentNote.store(out);
            uiLastVelocity.store(velocity);
            midiFlash.fetch_add(1);
        }
        else
        {
            if (!neuralOpen[static_cast<size_t>(source)])
                continue;

            const int out = neuralOutputNote[static_cast<size_t>(source)] >= 0
                ? neuralOutputNote[static_cast<size_t>(source)]
                : juce::jlimit(0, 127, source + transpose);

            emitNoteRaw(midiBuffer, channel, out, 0, 0, false);
            neuralOpen[static_cast<size_t>(source)] = false;
            neuralOutputNote[static_cast<size_t>(source)] = -1;

            if (capturingTake)
                captureNeuralNoteOff(out, event.sample, ppqAt(event.sample));

            if (out == activeNote)
            {
                activeNote = -1;
                uiCurrentNote.store(-1);
            }
            lastNote = -1;
            midiFlash.fetch_add(1);
        }
    }
}

void MelodifyAudioProcessor::emitNote(juce::MidiBuffer& midiBuffer, int channel,
                                      int note, int velocity, int offset,
                                      bool isNoteOn)
{
    // When a neural engine owns the note stream, the DSP pipeline stays alive
    // for telemetry and calibration but must not double-trigger the host. Note
    // offs always pass through so a mode switch cannot leave a note hanging.
    if (neuralTookOver && isNoteOn)
        return;

    emitNoteRaw(midiBuffer, channel, note, velocity, offset, isNoteOn);
}

void MelodifyAudioProcessor::emitNoteRaw(juce::MidiBuffer& midiBuffer, int channel,
                                         int note, int velocity, int offset,
                                         bool isNoteOn)
{
    if (isNoteOn && apvts.getRawParameterValue(ParameterIDs::midiOutEnable) != nullptr
        && apvts.getRawParameterValue(ParameterIDs::midiOutEnable)->load() < 0.5f)
    {
        return;
    }
    // Transpose is applied exactly once at note-on (see processBlock), and the
    // resulting note/channel are remembered for note-off. Do NOT add it here
    // again: doing so would double-transpose note-ons and make a held note's
    // note-off miss the sounding pitch when the user changes Transpose.
    const int outNote = juce::jlimit(0, 127, note);

    if (isNoteOn)
    {
        midiBuffer.addEvent(juce::MidiMessage::noteOn(channel, outNote,
                                                      static_cast<juce::uint8>(velocity)),
                            offset);
#if JUCE_STANDALONE_APPLICATION
        if (midiSink != nullptr)
            midiSink->pushNoteOn(channel, outNote, velocity);
#endif
    }
    else
    {
        midiBuffer.addEvent(juce::MidiMessage::noteOff(channel, outNote), offset);
#if JUCE_STANDALONE_APPLICATION
        if (midiSink != nullptr)
            midiSink->pushNoteOff(channel, outNote);
#endif
    }
}

void MelodifyAudioProcessor::resetTakeState()
{
    for (auto& note : capturedNotes)
        note = CapturedNote {};

    captureWriteCount = 0;
    captureActiveIndex = -1;
    neuralCaptureIndex.fill(-1);
    takeStartSample = 0;
    takeStartPpq = 0.0;
    takeBpm = 120.0;
    takeBarStartPpq = 0.0;
    takeBeatsPerBar = 4.0;
    takeTimeSigNumerator = 4;
    takeTimeSigDenominator = 4;
    takePpqValid = false;
    takeState.store(TakeState::idle);
    takeReady.store(false);
    takeStartRequest.store(false);
    takeStopRequest.store(false);
    autoCaptureOnSamples.store(0, std::memory_order_relaxed);
    autoCaptureSilenceSamples.store(0, std::memory_order_relaxed);
    takeNoteCount.store(0);
    takeDurationSeconds.store(0.0);
}

void MelodifyAudioProcessor::beginTake(int64_t blockStartSample,
                                       double blockPpq,
                                       double blockBpm,
                                       bool ppqValid,
                                       double barStartPpq,
                                       double beatsPerBar,
                                       int timeSigNumerator,
                                       int timeSigDenominator)
{
    resetTakeState();

    takeSampleRate = getSampleRate() > 0.0 ? getSampleRate() : takeSampleRate;
    takeStartSample = blockStartSample;
    takeStartPpq = blockPpq;
    takeBpm = blockBpm > 0.0 ? blockBpm : 120.0;
    takeBarStartPpq = barStartPpq;
    takeBeatsPerBar = beatsPerBar > 0.0 ? beatsPerBar : 4.0;
    takeTimeSigNumerator = juce::jmax(1, timeSigNumerator);
    takeTimeSigDenominator = juce::jmax(1, timeSigDenominator);
    takePpqValid = ppqValid;
    takeState.store(TakeState::recording);
}

void MelodifyAudioProcessor::endTake(int64_t blockEndSample, double blockEndPpq)
{
    auto expected = TakeState::recording;
    if (!takeState.compare_exchange_strong(expected, TakeState::sealing))
        return;

    if (captureActiveIndex >= 0)
    {
        auto& note = capturedNotes[static_cast<size_t>(captureActiveIndex)];
        note.endSample = juce::jmax(note.startSample, blockEndSample);
        note.endPpq = blockEndPpq;
        note.open = false;
        captureActiveIndex = -1;
    }

    for (auto& index : neuralCaptureIndex)
    {
        if (index >= 0 && index < captureWriteCount)
        {
            auto& note = capturedNotes[static_cast<size_t>(index)];
            note.endSample = juce::jmax(note.startSample, blockEndSample);
            note.endPpq = blockEndPpq;
            note.open = false;
        }
        index = -1;
    }

    takeNoteCount.store(captureWriteCount);

    if (captureWriteCount <= 0)
    {
        takeDurationSeconds.store(0.0);
        takeState.store(TakeState::idle);
        return;
    }

    const auto& first = capturedNotes[0];
    const auto& last = capturedNotes[static_cast<size_t>(captureWriteCount - 1)];
    const double seconds = static_cast<double>(last.endSample - first.startSample)
                         / (takeSampleRate > 0.0 ? takeSampleRate : 44100.0);
    takeDurationSeconds.store(juce::jmax(0.0, seconds));

    publishFinishedTake();
}

void MelodifyAudioProcessor::publishFinishedTake()
{
    finishedImportedAudio = false;
    finishedWriteCount = captureWriteCount;
    for (int i = 0; i < finishedWriteCount; ++i)
        finishedNotes[static_cast<size_t>(i)] = capturedNotes[static_cast<size_t>(i)];

    finishedBpm = takeBpm;
    finishedSampleRate = takeSampleRate;
    finishedBarStartPpq = takeBarStartPpq;
    finishedTakeStartPpq = takeStartPpq;
    finishedTakeStartSample = takeStartSample;
    finishedBeatsPerBar = takeBeatsPerBar;
    finishedTimeSigNumerator = takeTimeSigNumerator;
    finishedTimeSigDenominator = takeTimeSigDenominator;
    finishedPpqValid = takePpqValid;

    takeNoteCount.store(finishedWriteCount);
    takeSerial.fetch_add(1);
    takeReady.store(true);
    takeState.store(TakeState::ready);
}

void MelodifyAudioProcessor::captureTakeNoteOn(const int* chordNotes, int noteCountIn,
                                               int channel, int velocity,
                                               int64_t startSample, double startPpq)
{
    if (neuralTookOver)
        return;

    if (takeState.load(std::memory_order_relaxed) != TakeState::recording)
        return;

    if (captureActiveIndex >= 0)
    {
        auto& previous = capturedNotes[static_cast<size_t>(captureActiveIndex)];
        previous.endSample = juce::jmax(previous.startSample, startSample);
        previous.endPpq = startPpq;
        previous.open = false;
        captureActiveIndex = -1;
    }

    if (captureWriteCount >= kMaxCapturedNotes || chordNotes == nullptr || noteCountIn <= 0)
        return;

    auto& note = capturedNotes[static_cast<size_t>(captureWriteCount)];
    note.noteCount = juce::jlimit(1, 4, noteCountIn);
    for (int c = 0; c < note.noteCount; ++c)
        note.notes[static_cast<size_t>(c)] = juce::jlimit(0, 127, chordNotes[c]);
    for (int c = note.noteCount; c < 4; ++c)
        note.notes[static_cast<size_t>(c)] = -1;

    note.channel = juce::jlimit(1, 16, channel);
    note.velocity = juce::jlimit(1, 127, velocity);
    note.startSample = startSample;
    note.endSample = startSample;
    note.startPpq = startPpq;
    note.endPpq = startPpq;
    note.open = true;

    captureActiveIndex = captureWriteCount;
    ++captureWriteCount;
    takeNoteCount.store(captureWriteCount);
}

void MelodifyAudioProcessor::captureTakeNoteOff(int64_t endSample, double endPpq)
{
    if (neuralTookOver)
        return;

    if (captureActiveIndex < 0)
        return;

    auto& note = capturedNotes[static_cast<size_t>(captureActiveIndex)];
    note.endSample = juce::jmax(note.startSample, endSample);
    note.endPpq = endPpq;
    note.open = false;
    captureActiveIndex = -1;
    takeNoteCount.store(captureWriteCount);
}

void MelodifyAudioProcessor::captureNeuralNoteOn(int note, int channel, int velocity,
                                                 int64_t startSample, double startPpq)
{
    if (takeState.load(std::memory_order_relaxed) != TakeState::recording)
        return;

    note = juce::jlimit(0, 127, note);

    // A repeated detection of the same pitch replaces the previous opening.
    if (neuralCaptureIndex[static_cast<size_t>(note)] >= 0)
        captureNeuralNoteOff(note, startSample, startPpq);

    if (captureWriteCount >= kMaxCapturedNotes)
        return;

    auto& slot = capturedNotes[static_cast<size_t>(captureWriteCount)];
    slot = CapturedNote {};
    slot.notes[0] = note;
    slot.noteCount = 1;
    slot.channel = juce::jlimit(1, 16, channel);
    slot.velocity = juce::jlimit(1, 127, velocity);
    slot.startSample = startSample;
    slot.endSample = startSample;
    slot.startPpq = startPpq;
    slot.endPpq = startPpq;
    slot.open = true;

    neuralCaptureIndex[static_cast<size_t>(note)] = captureWriteCount;
    ++captureWriteCount;
    takeNoteCount.store(captureWriteCount);
}

void MelodifyAudioProcessor::captureNeuralNoteOff(int note, int64_t endSample, double endPpq)
{
    note = juce::jlimit(0, 127, note);
    const int index = neuralCaptureIndex[static_cast<size_t>(note)];
    if (index < 0 || index >= captureWriteCount)
        return;

    auto& slot = capturedNotes[static_cast<size_t>(index)];
    slot.endSample = juce::jmax(slot.startSample, endSample);
    slot.endPpq = endPpq;
    slot.open = false;
    neuralCaptureIndex[static_cast<size_t>(note)] = -1;
}

void MelodifyAudioProcessor::setAutoCaptureEnabled(bool on)
{
    autoCaptureEnabled.store(on, std::memory_order_relaxed);
    autoCaptureOnSamples.store(0, std::memory_order_relaxed);
    autoCaptureSilenceSamples.store(0, std::memory_order_relaxed);
    apvts.state.setProperty(juce::Identifier("melodifyAutoCapture"), on, nullptr);
}

void MelodifyAudioProcessor::startTakeRecording()
{
    const auto state = takeState.load();

    if (state == TakeState::sealing)
        return;

    takeStopRequest.store(false);

    if (state == TakeState::idle || state == TakeState::ready)
        takeStartRequest.store(true);
}

void MelodifyAudioProcessor::stopTakeRecording()
{
    const auto state = takeState.load();

    if (state == TakeState::recording)
    {
        takeStopRequest.store(true);
    }
    else if (state == TakeState::armed || state == TakeState::idle)
    {
        takeStartRequest.store(false);
        takeState.store(TakeState::idle);
    }
}

void MelodifyAudioProcessor::cancelTakeRecording()
{
    takeStartRequest.store(false);

    const auto state = takeState.load();
    if (state == TakeState::armed || state == TakeState::idle)
        takeState.store(TakeState::idle);
    else if (state == TakeState::recording)
        takeStopRequest.store(true);
}

bool MelodifyAudioProcessor::finalizeStalledTake()
{
    if (takeState.load() != TakeState::recording)
        return takeState.load() == TakeState::ready;

    if (audioProcessing.load())
        return false;

    endTake(lastBlockEndSample.load(), lastBlockEndPpq.load());
    return takeState.load() == TakeState::ready;
}

juce::File MelodifyAudioProcessor::writeTakeMidiFile() const
{
    if (takeState.load() != TakeState::ready || !takeReady.load())
        return {};

    const int noteCount = finishedWriteCount;
    if (noteCount <= 0)
        return {};

    constexpr int ticksPerQuarter = 960;
    const double bpm = finishedBpm > 0.0 ? finishedBpm : 120.0;
    const bool usePpq = finishedPpqValid;
    const double sampleRate = finishedSampleRate > 0.0 ? finishedSampleRate : 44100.0;
    const int64_t originSample = finishedImportedAudio ? 0 : finishedTakeStartSample;

    auto beatsFor = [&](double ppq, int64_t sample) -> double
    {
        if (usePpq)
            return ppq - finishedBarStartPpq;

        const double seconds = static_cast<double>(sample - originSample) / sampleRate;
        return seconds * bpm / 60.0;
    };

    std::vector<TakeNote> notes;
    notes.reserve(static_cast<size_t>(noteCount));

    for (int i = 0; i < noteCount; ++i)
    {
        const auto& captured = finishedNotes[static_cast<size_t>(i)];
        TakeNote note;
        note.note = captured.notes[0];
        note.channel = captured.channel;
        note.velocity = captured.velocity;
        note.startBeats = beatsFor(captured.startPpq, captured.startSample);
        note.endBeats = beatsFor(captured.endPpq, captured.endSample);

        if (note.endBeats <= note.startBeats)
            note.endBeats = note.startBeats + 1.0 / ticksPerQuarter;

        notes.push_back(note);
    }

    TakeMusicalizeOptions options;
    options.bpm = bpm;
    options.barStartBeats = usePpq ? finishedBarStartPpq : 0.0;
    options.beatsPerBar = finishedBeatsPerBar;
    options.ticksPerQuarter = ticksPerQuarter;
    // Keep the performed timing intact. Quantization belongs in the editor,
    // where it is explicit and reversible.
    options.enabled = false;
    musicalizeTake(notes, options);

    juce::MidiMessageSequence sequence;
    sequence.addEvent(juce::MidiMessage::tempoMetaEvent(
                          juce::roundToInt(60000000.0 / bpm)), 0);
    sequence.addEvent(juce::MidiMessage::timeSignatureMetaEvent(
                          finishedTimeSigNumerator, finishedTimeSigDenominator), 0);

    for (size_t i = 0; i < notes.size(); ++i)
    {
        const auto& note = notes[i];
        const auto& captured = finishedNotes[i];
        auto startTick = juce::jmax<juce::int64>(
            0, static_cast<juce::int64>(std::llround(note.startBeats * ticksPerQuarter)));
        auto endTick = juce::jmax<juce::int64>(
            0, static_cast<juce::int64>(std::llround(note.endBeats * ticksPerQuarter)));

        if (endTick <= startTick)
            endTick = startTick + 1;

        for (int c = 0; c < captured.noteCount; ++c)
        {
            const int n = captured.notes[static_cast<size_t>(c)];
            if (n < 0)
                continue;
            sequence.addEvent(juce::MidiMessage::noteOn(note.channel, n,
                                                        static_cast<juce::uint8>(note.velocity)),
                              startTick);
            sequence.addEvent(juce::MidiMessage::noteOff(note.channel, n), endTick);
        }
    }

    juce::MidiFile midiFile;
    midiFile.setTicksPerQuarterNote(ticksPerQuarter);
    midiFile.addTrack(sequence);

    auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                   .getChildFile("Melodify");
    if (dir.createDirectory().failed())
        return {};

    // Generate descriptive filename: Melodify-Take-YYYYMMDD-HHMMSS-[firstNote].mid
    const auto now = juce::Time::getCurrentTime();
    const juce::String timestamp = now.formatted("%Y%m%d-%H%M%S");
    juce::String firstNoteName;
    if (noteCount > 0)
    {
        static const char* names[] = {"C", "C#", "D", "D#", "E", "F",
                                      "F#", "G", "G#", "A", "A#", "B"};
        const int n = finishedNotes[0].notes[0];
        if (n >= 0 && n <= 127)
            firstNoteName = "-" + juce::String(names[n % 12]) + juce::String(n / 12 - 1);
    }

    const juce::String baseName = "Melodify-Take-" + timestamp + firstNoteName;
    auto file = dir.getChildFile(baseName + ".mid");
    for (int suffix = 2; file.existsAsFile() && suffix < 1000; ++suffix)
        file = dir.getChildFile(baseName + "-" + juce::String(suffix) + ".mid");

    juce::FileOutputStream out(file);
    if (!out.openedOk())
        return {};

    if (!midiFile.writeTo(out))
        return {};

    out.flush();
    return file;
}

void MelodifyAudioProcessor::updateConfigFromParams()
{
    auto read = [this](const char* id, float fallback) -> float
    {
        if (auto* p = apvts.getRawParameterValue(id))
            return p->load();
        return fallback;
    };

    auto readInt = [this](const char* id, int fallback) -> int
    {
        if (auto* p = apvts.getRawParameterValue(id))
            return p->load();
        return fallback;
    };

    const float newMin = read(ParameterIDs::minFrequency, engineConfig.minFrequencyHz);
    const float newMax = read(ParameterIDs::maxFrequency, engineConfig.maxFrequencyHz);
    const float newConf = read(ParameterIDs::confidenceThreshold, engineConfig.confidenceThreshold);
    const float newYin = read(ParameterIDs::sensitivity, engineConfig.yinThreshold);
    const float newOn = read(ParameterIDs::noteOnThresholdMs, engineConfig.noteOnThresholdMs);
    const float newOff = read(ParameterIDs::noteOffThresholdMs, engineConfig.noteOffThresholdMs);
    const float newMinDur = read(ParameterIDs::minNoteDurationMs, engineConfig.minNoteDurationMs);
    const float newVel = read(ParameterIDs::velocitySensitivity, engineConfig.velocitySensitivity);
    const int newChannel = static_cast<int>(read(ParameterIDs::midiChannel,
                                                static_cast<float>(engineConfig.midiChannel)));
    const int newTranspose = readInt(ParameterIDs::transpose, 0);
    const float newGainDb = read(ParameterIDs::inputGainDb, engineConfig.inputGainDb);
    const float newRefA4 = read(ParameterIDs::referenceTuningHz, engineConfig.referenceA4Hz);
    const float newStickiness = read(ParameterIDs::scaleStickiness, engineConfig.pitchStickiness);

    if (newMin == engineConfig.minFrequencyHz
        && newMax == engineConfig.maxFrequencyHz
        && newConf == engineConfig.confidenceThreshold
        && newYin == engineConfig.yinThreshold
        && newOn == engineConfig.noteOnThresholdMs
        && newOff == engineConfig.noteOffThresholdMs
        && newMinDur == engineConfig.minNoteDurationMs
        && newVel == engineConfig.velocitySensitivity
        && newChannel == engineConfig.midiChannel
        && newTranspose == uiTranspose.load()
        && newGainDb == engineConfig.inputGainDb
        && newRefA4 == engineConfig.referenceA4Hz
        && newStickiness == engineConfig.pitchStickiness)
        return;

    engineConfig.minFrequencyHz = newMin;
    engineConfig.maxFrequencyHz = newMax;
    engineConfig.confidenceThreshold = newConf;
    engineConfig.yinThreshold = newYin;
    engineConfig.noteOnThresholdMs = newOn;
    engineConfig.noteOffThresholdMs = newOff;
    engineConfig.minNoteDurationMs = newMinDur;
    engineConfig.velocitySensitivity = newVel;
    engineConfig.midiChannel = newChannel;
    engineConfig.inputGainDb = newGainDb;
    engineConfig.referenceA4Hz = newRefA4;
    engineConfig.pitchStickiness = newStickiness;
    uiTranspose.store(newTranspose);

    engineConfig.validate();
}

uint16_t MelodifyAudioProcessor::getActiveScaleMask() const noexcept
{
    const int rootPc = apvts.getRawParameterValue(ParameterIDs::scaleRoot) != nullptr
                     ? static_cast<int>(apvts.getRawParameterValue(ParameterIDs::scaleRoot)->load())
                     : 9;
    const auto type = static_cast<ScaleType>(
        apvts.getRawParameterValue(ParameterIDs::scaleType) != nullptr
            ? static_cast<int>(apvts.getRawParameterValue(ParameterIDs::scaleType)->load())
            : 2);
    return ScaleEngine::getScaleMask(type, rootPc, customScaleMask.load());
}

DetectedKey MelodifyAudioProcessor::getDetectedKey() const noexcept
{
    DetectedKey k;
    k.rootPc = uiDetectedKeyRoot.load();
    k.type = static_cast<ScaleType>(uiDetectedKeyType.load());
    k.confidencePercent = uiDetectedKeyConf.load();
    k.valid = uiDetectedKeyValid.load();
    return k;
}

void MelodifyAudioProcessor::clearTriggerSlot(int slotIndex) noexcept
{
    if (slotIndex < 0 || slotIndex >= TransientDetector::kNumSlots)
        return;
    transientDetector.slot(slotIndex).clearTakes();
    uiTriggerTakeCounts[static_cast<size_t>(slotIndex)].store(0);
}

void MelodifyAudioProcessor::setTriggerMidiNote(int slotIndex, int midiNote) noexcept
{
    if (slotIndex < 0 || slotIndex >= TransientDetector::kNumSlots)
        return;
    const int n = juce::jlimit(0, 127, midiNote);
    transientDetector.slot(slotIndex).midiNote = n;
    uiTriggerMidiNotes[static_cast<size_t>(slotIndex)].store(n);
}

void MelodifyAudioProcessor::setTriggerVelSensitive(int slotIndex, bool velSens) noexcept
{
    if (slotIndex < 0 || slotIndex >= TransientDetector::kNumSlots)
        return;
    transientDetector.slot(slotIndex).velocitySensitive = velSens;
    uiTriggerVelSens[static_cast<size_t>(slotIndex)].store(velSens);
}

int MelodifyAudioProcessor::getTriggerTakeCount(int slotIndex) const noexcept
{
    if (slotIndex < 0 || slotIndex >= TransientDetector::kNumSlots)
        return 0;
    return uiTriggerTakeCounts[static_cast<size_t>(slotIndex)].load();
}

int MelodifyAudioProcessor::getTriggerMidiNote(int slotIndex) const noexcept
{
    if (slotIndex < 0 || slotIndex >= TransientDetector::kNumSlots)
        return 36;
    return uiTriggerMidiNotes[static_cast<size_t>(slotIndex)].load();
}

bool MelodifyAudioProcessor::isTriggerVelSensitive(int slotIndex) const noexcept
{
    if (slotIndex < 0 || slotIndex >= TransientDetector::kNumSlots)
        return true;
    return uiTriggerVelSens[static_cast<size_t>(slotIndex)].load();
}

bool MelodifyAudioProcessor::transcribeAudioFile(const juce::File& file)
{
    if (!file.existsAsFile())
    {
        offlineImportState.store(static_cast<int>(OfflineImportState::failed), std::memory_order_release);
        return false;
    }

    offlineImportState.store(static_cast<int>(OfflineImportState::processing), std::memory_order_release);
    uiDetectedKeyValid.store(false, std::memory_order_release);
    { const std::lock_guard<std::mutex> lock(separatedStemMutex); separatedStemFiles.clear(); }
    takeReady.store(false, std::memory_order_release);
    takeState.store(TakeState::idle, std::memory_order_release);

    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
    if (reader == nullptr || reader->lengthInSamples <= 0)
    {
        offlineImportState.store(static_cast<int>(OfflineImportState::failed), std::memory_order_release);
        return false;
    }

    const double sr = reader->sampleRate > 0.0 ? reader->sampleRate : 44100.0;
    const int totalSamples = static_cast<int>(
        std::min<juce::int64>(reader->lengthInSamples, static_cast<juce::int64>(sr * 120.0)));
    const int numCh = juce::jmax(1, static_cast<int>(reader->numChannels));

    juce::AudioBuffer<float> audio(numCh, totalSamples);
    if (!reader->read(&audio, 0, totalSamples, 0, true, true))
    {
        offlineImportState.store(static_cast<int>(OfflineImportState::failed), std::memory_order_release);
        return false;
    }

    std::vector<float> mono(static_cast<size_t>(totalSamples), 0.0f);
    for (int i = 0; i < totalSamples; ++i)
    {
        float sum = 0.0f;
        for (int ch = 0; ch < numCh; ++ch)
            sum += audio.getReadPointer(ch)[i];
        mono[static_cast<size_t>(i)] = sum / static_cast<float>(numCh);
    }

    const int srcMode = apvts.getRawParameterValue(ParameterIDs::sourceMode) != nullptr
                      ? static_cast<int>(apvts.getRawParameterValue(ParameterIDs::sourceMode)->load())
                      : 0;
    const int outCh = apvts.getRawParameterValue(ParameterIDs::midiChannel) != nullptr
                    ? juce::jlimit(1, 16, static_cast<int>(apvts.getRawParameterValue(ParameterIDs::midiChannel)->load()))
                    : 1;
    const float ghostCleanupPct = apvts.getRawParameterValue(ParameterIDs::ghostCleanup) != nullptr
                                ? apvts.getRawParameterValue(ParameterIDs::ghostCleanup)->load()
                                : 50.0f;
    const bool scaleLockOn = apvts.getRawParameterValue(ParameterIDs::scaleLock) != nullptr
                           && apvts.getRawParameterValue(ParameterIDs::scaleLock)->load() >= 0.5f;
    const int scaleRootPc = apvts.getRawParameterValue(ParameterIDs::scaleRoot) != nullptr
                          ? static_cast<int>(apvts.getRawParameterValue(ParameterIDs::scaleRoot)->load())
                          : 9;
    const auto scaleTypeVal = static_cast<ScaleType>(
        apvts.getRawParameterValue(ParameterIDs::scaleType) != nullptr
            ? static_cast<int>(apvts.getRawParameterValue(ParameterIDs::scaleType)->load())
            : 2);
    const uint16_t activeMask = ScaleEngine::getScaleMask(scaleTypeVal, scaleRootPc,
                                                          customScaleMask.load(std::memory_order_relaxed));
    const int stickinessPct = apvts.getRawParameterValue(ParameterIDs::scaleStickiness) != nullptr
                            ? static_cast<int>(apvts.getRawParameterValue(ParameterIDs::scaleStickiness)->load())
                            : 70;
    const bool chordsOn = apvts.getRawParameterValue(ParameterIDs::chordEnable) != nullptr
                        && apvts.getRawParameterValue(ParameterIDs::chordEnable)->load() >= 0.5f;
    const auto chordModeVal = chordsOn
        ? static_cast<ChordMode>(
              apvts.getRawParameterValue(ParameterIDs::chordMode) != nullptr
                  ? static_cast<int>(apvts.getRawParameterValue(ParameterIDs::chordMode)->load())
                  : 1)
        : ChordMode::Off;
    const bool velSensOn = apvts.getRawParameterValue(ParameterIDs::velocityEnable) == nullptr
                         || apvts.getRawParameterValue(ParameterIDs::velocityEnable)->load() >= 0.5f;
    const int fixedVelVal = apvts.getRawParameterValue(ParameterIDs::fixedVelocity) != nullptr
                          ? juce::jlimit(1, 127, static_cast<int>(apvts.getRawParameterValue(ParameterIDs::fixedVelocity)->load()))
                          : 100;
    const bool voiceLeadOn = apvts.getRawParameterValue(ParameterIDs::chordVoiceLead) == nullptr
                           || apvts.getRawParameterValue(ParameterIDs::chordVoiceLead)->load() >= 0.5f;

    auto resolveVelocity = [&](int dynVel) -> int
    {
        return velSensOn ? juce::jlimit(1, 127, dynVel) : fixedVelVal;
    };

    auto applyVoiceLeading = [&](std::array<int, 4>& notes, int count)
    {
        if (!voiceLeadOn || count <= 1)
            return;
        ScaleEngine::voiceLeadChord(notes, count, lastChordCenterMidi);
        int sum = 0;
        for (int k = 0; k < count; ++k)
            sum += notes[static_cast<size_t>(k)];
        lastChordCenterMidi = juce::jlimit(44, 78, sum / count);
    };

    KeyDetector fileKeyDetector;
    std::array<CapturedNote, kMaxCapturedNotes> tempNotes {};
    int tempCount = 0;

    // Neural path: the selected offline model transcribes the whole file in one
    // pass. This is where the piano / guitar models are used - they are far too
    // heavy for the realtime stream.
    bool usedNeural = false;
    bool demucsRequestedButUnavailable = false;
    {
        const int offlineMode = apvts.getRawParameterValue(ParameterIDs::offlineModel) != nullptr
            ? static_cast<int>(apvts.getRawParameterValue(ParameterIDs::offlineModel)->load())
            : 0;

        ModelSpec spec {};
        const auto modelFile = modelForOfflineMode(offlineMode, spec);
        demucsRequestedButUnavailable = offlineMode == 4 && modelFile == juce::File();
        if (modelFile != juce::File())
        {
            auto engine = createNeuralEngine(spec.engine);
            std::string loadErr;
            if (offlineMode == 4 && engine == nullptr)
                demucsRequestedButUnavailable = true;
            if (engine != nullptr && juce::String(spec.engine) == "demucs")
                engine->setAuxModel(findModelsDirectory().getChildFile("basic_pitch/nmp.onnx").getFullPathName().toStdString());
            if (engine != nullptr && engine->load(modelFile.getFullPathName().toStdString(), loadErr))
            {
                NeuralConfig cfg;
                cfg.onsetThreshold = juce::String(spec.engine) == "guitar" ? 0.65f : 0.50f;
                cfg.frameThreshold = 0.35f;
                cfg.minNoteLengthSec = 0.05f;
                cfg.latencyMs = 76.0f;
                cfg.minOnsetStrength = 0.35f;
                engine->configure(cfg);

                std::string err;
                auto notes = engine->transcribe(mono.data(), mono.size(), sr, err);
#ifdef MELODIFY_NEURAL
                if (auto* demucs = dynamic_cast<DemucsEngine*>(engine.get()))
                {
                    const auto& stemAudio = demucs->getLastStemAudio();
                    const auto& stemNames = demucs->getLastStemNames();
                    auto stemDir = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                                       .getChildFile("Melodify Stems");
                    stemDir.createDirectory();
                    juce::Array<juce::File> created;
                    for (size_t si = 0; si < stemAudio.size() && si < stemNames.size(); ++si)
                    {
                        juce::String safeName(stemNames[si]);
                        safeName = safeName.replaceCharacters("/\\:*?\"<>|", "_________");
                        auto stemFile = stemDir.getChildFile(file.getFileNameWithoutExtension()
                            + " - " + safeName + ".wav");
                        std::unique_ptr<juce::OutputStream> stream(stemFile.createOutputStream());
                        if (stream == nullptr) continue;
                        juce::WavAudioFormat wav;
                        auto writer = wav.createWriterFor(stream,
                            juce::AudioFormatWriterOptions().withSampleRate(44100.0)
                                .withChannelLayout(juce::AudioChannelSet::mono()).withBitsPerSample(16));
                        if (writer == nullptr) continue;
                        juce::AudioBuffer<float> stemBuffer(1, static_cast<int>(stemAudio[si].size()));
                        stemBuffer.copyFrom(0, 0, stemAudio[si].data(), stemBuffer.getNumSamples());
                        if (writer->writeFromAudioSampleBuffer(stemBuffer, 0, stemBuffer.getNumSamples()))
                            created.add(stemFile);
                    }
                    const std::lock_guard<std::mutex> lock(separatedStemMutex);
                    separatedStemFiles = created;
                }
#endif

                std::sort(notes.begin(), notes.end(),
                          [](const NeuralNote& a, const NeuralNote& b)
                          {
                              return a.startSample < b.startSample;
                          });

                for (const auto& n : notes)
                {
                    if (tempCount >= kMaxCapturedNotes)
                        break;

                    int out = juce::jlimit(0, 127, n.note + uiTranspose.load());
                    if (scaleLockOn)
                        out = ScaleEngine::quantizeNote(out, scaleRootPc, activeMask,
                                                        stickinessPct, 0.0f, -1);

                    auto& cn = tempNotes[static_cast<size_t>(tempCount++)];
                    cn = CapturedNote {};
                    cn.notes[0] = out;
                    cn.noteCount = 1;
                    cn.channel = outCh;
                    cn.velocity = juce::jlimit(1, 127, n.velocity);
                    cn.startSample = juce::jlimit<int64_t>(0, totalSamples, n.startSample);
                    cn.endSample = juce::jlimit<int64_t>(cn.startSample, totalSamples, n.endSample);
                    cn.open = false;
                    fileKeyDetector.addMidiNote(n.note + uiTranspose.load(), 1.0f);
                }

                usedNeural = tempCount > 0;

                if (!err.empty())
                    std::fprintf(stderr, "melodify: offline %s: %s\n", spec.engine, err.c_str());
            }
            else if (!loadErr.empty())
            {
                std::fprintf(stderr, "melodify: cannot load %s model: %s\n",
                             spec.engine, loadErr.c_str());
            }
            else if (offlineMode == 4)
                demucsRequestedButUnavailable = true;
        }
    }

    if (demucsRequestedButUnavailable)
    {
        offlineImportState.store(static_cast<int>(OfflineImportState::modelUnavailable), std::memory_order_release);
        return false;
    }

    if (!usedNeural)
    {
    if (srcMode == 2) // Polyphonic / Chords transcription
    {
        PolyphonicDetector poly;
        poly.prepare(sr);
        constexpr int hop = 1024;
        std::array<int, 4> prevNotes { -1, -1, -1, -1 };
        int prevCount = 0;
        int openIdx = -1;

        for (int pos = 0; pos + PolyphonicDetector::kFftSize <= totalSamples && tempCount < kMaxCapturedNotes; pos += hop)
        {
            std::array<int, 4> notes { -1, -1, -1, -1 };
            int count = 0;
            std::array<float, 12> chroma {};
            int vel = 96;
            poly.process(mono.data() + pos, PolyphonicDetector::kFftSize, 0.004f,
                         ghostCleanupPct, notes, count, chroma, vel);
            fileKeyDetector.addChroma(chroma, 0.5f);

            if (scaleLockOn && count > 0)
                count = ScaleEngine::quantizeChord(notes, count, scaleRootPc, activeMask, stickinessPct);

            bool same = (count == prevCount);
            if (same)
            {
                for (int c = 0; c < count; ++c)
                {
                    if (notes[static_cast<size_t>(c)] != prevNotes[static_cast<size_t>(c)])
                    {
                        same = false;
                        break;
                    }
                }
            }
            if (same)
                continue;

            if (openIdx >= 0)
            {
                tempNotes[static_cast<size_t>(openIdx)].endSample = pos;
                tempNotes[static_cast<size_t>(openIdx)].open = false;
                openIdx = -1;
            }
            if (count > 0)
            {
                auto& cn = tempNotes[static_cast<size_t>(tempCount)];
                cn.notes = notes;
                cn.noteCount = count;
                cn.channel = outCh;
                cn.velocity = juce::jlimit(1, 127,
                    juce::roundToInt(static_cast<float>(vel) * engineConfig.velocitySensitivity));
                cn.startSample = pos;
                cn.endSample = pos + hop;
                cn.open = true;
                openIdx = tempCount++;
            }
            prevNotes = notes;
            prevCount = count;
        }
        if (openIdx >= 0)
        {
            tempNotes[static_cast<size_t>(openIdx)].endSample = totalSamples;
            tempNotes[static_cast<size_t>(openIdx)].open = false;
        }
    }
    else // Monophonic Voice or Instrument transcription
    {
        const float cleanupNorm = juce::jlimit(-1.0f, 1.0f, (ghostCleanupPct - 50.0f) / 50.0f);
        EngineConfiguration cfg = engineConfig;
        cfg.sampleRate = sr;
        const bool fastVoiceMode = apvts.getRawParameterValue(ParameterIDs::offlineModel) != nullptr
            && static_cast<int>(apvts.getRawParameterValue(ParameterIDs::offlineModel)->load()) == 5;
        if (fastVoiceMode)
        {
            cfg.minFrequencyHz = 65.0f;
            cfg.maxFrequencyHz = 1400.0f;
            cfg.confidenceThreshold = 0.36f;
            cfg.yinThreshold = 0.22f;
            cfg.noteOnThresholdMs = 12.0f;
            cfg.noteOffThresholdMs = 58.0f;
            cfg.minNoteDurationMs = 28.0f;
            cfg.pitchSmoothingMs = 18.0f;
            float peak = 0.0f;
            for (const float sample : mono) peak = std::max(peak, std::abs(sample));
            const float gain = peak > 1.0e-6f ? std::min(16.0f, 0.25f / peak) : 1.0f;
            if (gain > 1.0f)
                for (auto& sample : mono) sample *= gain;
        }
        cfg.noteOnThresholdMs = juce::jlimit(5.0f, 120.0f, cfg.noteOnThresholdMs * (1.0f + 0.55f * cleanupNorm));
        cfg.minNoteDurationMs = juce::jlimit(10.0f, 220.0f, cfg.minNoteDurationMs * (1.0f + 0.65f * cleanupNorm));
        cfg.confidenceThreshold = juce::jlimit(0.05f, 0.95f, cfg.confidenceThreshold + 0.12f * cleanupNorm);
        if (srcMode == 1)
        {
            cfg.minFrequencyHz = 40.0f;
            cfg.maxFrequencyHz = 2000.0f;
            cfg.noteOnThresholdMs = std::min(cfg.noteOnThresholdMs, 15.0f + 12.0f * std::max(0.0f, cleanupNorm));
            cfg.noteOffThresholdMs = std::min(cfg.noteOffThresholdMs, 55.0f);
            cfg.yinThreshold = std::max(cfg.yinThreshold, 0.22f);
        }
        cfg.validate();

        StreamingPitchPipeline offlinePipe;
        offlinePipe.prepare(sr, cfg);

        constexpr int block = 512;
        NoteEvent evs[32];
        int openIdx = -1;
        int lastQ = -1;

        for (int pos = 0; pos < totalSamples && tempCount < kMaxCapturedNotes; pos += block)
        {
            const int chunk = std::min(block, totalSamples - pos);
            const int n = offlinePipe.process(mono.data() + pos, chunk, evs, 32);
            for (int i = 0; i < n && tempCount < kMaxCapturedNotes; ++i)
            {
                if (evs[i].isNoteOn())
                {
                    const int raw = juce::jlimit(0, 127, evs[i].note + uiTranspose.load());
                    fileKeyDetector.addMidiNote(raw, 1.0f);

                    int outRoot = raw;
                    if (scaleLockOn)
                    {
                        outRoot = ScaleEngine::quantizeNote(outRoot, scaleRootPc, activeMask,
                                                            stickinessPct, 0.0f, lastQ);
                        lastQ = outRoot;
                    }

                    std::array<int, 4> chordNotes { outRoot, -1, -1, -1 };
                    const int chordCount = ScaleEngine::expandChord(outRoot, chordModeVal, activeMask, chordNotes);

                    if (openIdx >= 0)
                    {
                        tempNotes[static_cast<size_t>(openIdx)].endSample = evs[i].startSample;
                        tempNotes[static_cast<size_t>(openIdx)].open = false;
                    }
                    auto& cn = tempNotes[static_cast<size_t>(tempCount)];
                    cn.notes = chordNotes;
                    cn.noteCount = chordCount;
                    cn.channel = outCh;
                    cn.velocity = juce::jlimit(1, 127, evs[i].velocity);
                    cn.startSample = evs[i].startSample;
                    cn.endSample = evs[i].startSample;
                    cn.open = true;
                    openIdx = tempCount++;
                }
                else if (evs[i].isNoteOff() && openIdx >= 0)
                {
                    tempNotes[static_cast<size_t>(openIdx)].endSample =
                        juce::jmax(tempNotes[static_cast<size_t>(openIdx)].startSample, evs[i].endSample);
                    tempNotes[static_cast<size_t>(openIdx)].open = false;
                    openIdx = -1;
                }
            }
        }
        if (openIdx >= 0)
        {
            tempNotes[static_cast<size_t>(openIdx)].endSample = totalSamples;
            tempNotes[static_cast<size_t>(openIdx)].open = false;
        }
    }
    } // !usedNeural

    // Dynamic Ghost Note Cleanup post-filter on transcribed notes
    const int selectedOfflineMode = apvts.getRawParameterValue(ParameterIDs::offlineModel) != nullptr
        ? static_cast<int>(apvts.getRawParameterValue(ParameterIDs::offlineModel)->load()) : 0;
    if (tempCount > 0 && ghostCleanupPct > 5.0f && selectedOfflineMode != 5)
    {
        const double minCleanSec = (0.015 + 0.095 * static_cast<double>(ghostCleanupPct) / 100.0);
        const int64_t minCleanSamples = static_cast<int64_t>(minCleanSec * sr);
        const int minVel = static_cast<int>(std::round(static_cast<double>(ghostCleanupPct) * 0.35));
        int kept = 0;
        for (int i = 0; i < tempCount; ++i)
        {
            const auto& cn = tempNotes[static_cast<size_t>(i)];
            const int64_t dur = cn.endSample - cn.startSample;
            if (dur >= minCleanSamples && cn.velocity >= minVel)
                tempNotes[static_cast<size_t>(kept++)] = cn;
        }
        tempCount = kept;
    }

    const auto detected = fileKeyDetector.detect();
    if (detected.valid)
    {
        uiDetectedKeyRoot.store(detected.rootPc);
        uiDetectedKeyType.store(static_cast<int>(detected.type));
        uiDetectedKeyConf.store(detected.confidencePercent);
        uiDetectedKeyValid.store(true);
    }

    if (tempCount <= 0)
    {
        offlineImportState.store(static_cast<int>(OfflineImportState::noNotes), std::memory_order_release);
        return false;
    }

    finishedWriteCount = tempCount;
    for (int i = 0; i < tempCount; ++i)
        finishedNotes[static_cast<size_t>(i)] = tempNotes[static_cast<size_t>(i)];

    finishedSampleRate = sr;
    finishedBpm = hostTempoBpm.load(std::memory_order_relaxed);
    finishedPpqValid = false;
    finishedTakeStartSample = 0;
    finishedTakeStartPpq = 0.0;
    finishedImportedAudio = true;
    takeNoteCount.store(tempCount);
    takeDurationSeconds.store(static_cast<double>(totalSamples) / sr);
    takeSerial.fetch_add(1);
    takeReady.store(true);
    takeState.store(TakeState::ready);
    offlineImportState.store(static_cast<int>(OfflineImportState::complete), std::memory_order_release);
    return true;
}

void MelodifyAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary(*xml, destData);
}

void MelodifyAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(apvts.state.getType()))
        {
            apvts.replaceState(juce::ValueTree::fromXml(*xml));
            const juce::Identifier autoKey("melodifyAutoCapture");
            if (apvts.state.hasProperty(autoKey))
                autoCaptureEnabled.store(static_cast<bool>(apvts.state.getProperty(autoKey)),
                                         std::memory_order_relaxed);
        }
}

juce::AudioProcessorEditor* MelodifyAudioProcessor::createEditor()
{
    return new MelodifyAudioProcessorEditor(*this);
}

} // namespace Melodify

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Melodify::MelodifyAudioProcessor();
}
