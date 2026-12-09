#include "MelodifyAudioProcessor.h"
#include "MelodifyAudioProcessorEditor.h"
#include "Takes/TakeMusicalizer.h"

#include <algorithm>
#include <cmath>

namespace Melodify
{

MelodifyAudioProcessor::MelodifyAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "MelodifyParams", createParameterLayout())
{
#if JUCE_STANDALONE_APPLICATION
    midiSink = std::make_unique<StandaloneMidiSink>("Melodify MIDI Out");
#endif
}

MelodifyAudioProcessor::~MelodifyAudioProcessor()
{
#if JUCE_STANDALONE_APPLICATION
    // Sends a final note-off + All Notes Off, stops the drain thread, closes the port.
    midiSink.reset();
#endif
}

void MelodifyAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    engineConfig = EngineConfiguration{};
    engineConfig.sampleRate = sampleRate;
    updateConfigFromParams();

    pipeline.prepare(sampleRate, engineConfig);

    // Preallocate for a generous max block so the audio thread never reallocates.
    monoScratch.assign(static_cast<size_t>(juce::jmax(samplesPerBlock, 8192)), 0.0f);

    lastNote = -1;
    lastChannel = engineConfig.midiChannel;
    activeNote = -1;
    activeChannel = engineConfig.midiChannel;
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
}

void MelodifyAudioProcessor::releaseResources()
{
#if JUCE_STANDALONE_APPLICATION
    // Device stop / audio device change: ask the drain thread to release any
    // held note (non-blocking; never called on the audio thread).
    if (midiSink != nullptr)
        midiSink->requestFlush(activeNote, activeChannel);
#endif
    // Make the next block (if audio restarts) also emit the note-off to the host.
    pendingNoteOff = true;
}

void MelodifyAudioProcessor::reset()
{
    pipeline.reset();
    uiCurrentNote.store(-1);
    uiLastNote.store(-1);
    uiConfidence.store(0.0f);
    uiRms.store(0.0f);
    uiFrequency.store(0.0f);
    uiCents.store(0.0f);
    uiLastVelocity.store(0);
    uiNoteOnCount.store(0);
    uiNoteOffCount.store(0);
    activeNote = -1;
    pendingNoteOff = true;
    resetTakeState();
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

    if (pendingNoteOff)
    {
        if (activeNote >= 0)
            emitNote(midiBuffer, activeChannel, activeNote, 0, 0, false);
        pendingNoteOff = false;
        activeNote = -1;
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

    updateConfigFromParams();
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

    NoteEvent events[32];
    const int numEvents = pipeline.process(monoScratch.data(), numSamples, events, 32);
    const bool capturingTake = takeState.load(std::memory_order_relaxed) == TakeState::recording;

    for (int i = 0; i < numEvents; ++i)
    {
        const NoteEvent& event = events[i];
        const int channel = event.channel >= 1 && event.channel <= 16 ? event.channel
                                                                      : engineConfig.midiChannel;

        int offset = static_cast<int>(event.eventSample - blockStartSample);
        offset = juce::jlimit(0, juce::jmax(0, numSamples - 1), offset);

        if (event.isNoteOn())
        {
            const int velocity = juce::jlimit(1, 127, event.velocity);
            const int transposed = juce::jlimit(0, 127, event.note + uiTranspose.load());

            if (capturingTake)
                captureTakeNoteOn(transposed, channel, velocity,
                                  event.startSample, ppqAt(event.startSample));

            emitNote(midiBuffer, channel, transposed, velocity, offset, true);
            lastNote = event.note;
            lastChannel = channel;
            activeNote = transposed;
            activeChannel = channel;
            uiLastNote.store(event.note);
            uiLastVelocity.store(velocity);
            midiFlash.fetch_add(1);
        }
        else if (event.isNoteOff())
        {
            if (capturingTake)
                captureTakeNoteOff(event.endSample, ppqAt(event.endSample));

            if (activeNote >= 0)
            {
                emitNote(midiBuffer, activeChannel, activeNote, 0, offset, false);
                activeNote = -1;
            }
            lastNote = -1;
            midiFlash.fetch_add(1);
        }
    }

    uiConfidence.store(pipeline.getLastConfidence());
    uiCurrentNote.store(pipeline.getCurrentNote());
    uiRms.store(pipeline.getLastRms());
    uiFrequency.store(pipeline.getLastFrequencyHz());
    uiCents.store(pipeline.getLastCents());
    uiNoteOnCount.store(pipeline.getNoteOnCount());
    uiNoteOffCount.store(pipeline.getNoteOffCount());
    uiWindowSize.store(pipeline.getWindowSize());
    uiHopSize.store(pipeline.getHopSize());
    uiSampleRate.store(pipeline.getSampleRate());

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

void MelodifyAudioProcessor::emitNote(juce::MidiBuffer& midiBuffer, int channel,
                                      int note, int velocity, int offset,
                                      bool isNoteOn)
{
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
    finishedWriteCount = captureWriteCount;
    for (int i = 0; i < finishedWriteCount; ++i)
        finishedNotes[static_cast<size_t>(i)] = capturedNotes[static_cast<size_t>(i)];

    finishedBpm = takeBpm;
    finishedSampleRate = takeSampleRate;
    finishedBarStartPpq = takeBarStartPpq;
    finishedBeatsPerBar = takeBeatsPerBar;
    finishedTimeSigNumerator = takeTimeSigNumerator;
    finishedTimeSigDenominator = takeTimeSigDenominator;
    finishedPpqValid = takePpqValid;

    takeNoteCount.store(finishedWriteCount);
    takeSerial.fetch_add(1);
    takeReady.store(true);
    takeState.store(TakeState::ready);
}

void MelodifyAudioProcessor::captureTakeNoteOn(int noteNumber, int channel, int velocity,
                                               int64_t startSample, double startPpq)
{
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

    if (captureWriteCount >= kMaxCapturedNotes)
        return;

    auto& note = capturedNotes[static_cast<size_t>(captureWriteCount)];
    note.note = juce::jlimit(0, 127, noteNumber);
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
    if (captureActiveIndex < 0)
        return;

    auto& note = capturedNotes[static_cast<size_t>(captureActiveIndex)];
    note.endSample = juce::jmax(note.startSample, endSample);
    note.endPpq = endPpq;
    note.open = false;
    captureActiveIndex = -1;
    takeNoteCount.store(captureWriteCount);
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
    const auto& firstNote = finishedNotes[0];
    const int64_t originSample = firstNote.startSample;

    auto beatsFor = [&](double ppq, int64_t sample) -> double
    {
        if (usePpq)
            return ppq;

        const double seconds = static_cast<double>(sample - originSample) / sampleRate;
        return seconds * bpm / 60.0;
    };

    std::vector<TakeNote> notes;
    notes.reserve(static_cast<size_t>(noteCount));

    for (int i = 0; i < noteCount; ++i)
    {
        const auto& captured = finishedNotes[static_cast<size_t>(i)];
        TakeNote note;
        note.note = captured.note;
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
    musicalizeTake(notes, options);

    juce::MidiMessageSequence sequence;
    sequence.addEvent(juce::MidiMessage::tempoMetaEvent(
                          juce::roundToInt(60000000.0 / bpm)), 0);
    sequence.addEvent(juce::MidiMessage::timeSignatureMetaEvent(
                          finishedTimeSigNumerator, finishedTimeSigDenominator), 0);

    for (const auto& note : notes)
    {
        auto startTick = juce::jmax<juce::int64>(
            0, static_cast<juce::int64>(std::llround(note.startBeats * ticksPerQuarter)));
        auto endTick = juce::jmax<juce::int64>(
            0, static_cast<juce::int64>(std::llround(note.endBeats * ticksPerQuarter)));

        if (endTick <= startTick)
            endTick = startTick + 1;

        sequence.addEvent(juce::MidiMessage::noteOn(note.channel, note.note,
                                                    static_cast<juce::uint8>(note.velocity)),
                          startTick);
        sequence.addEvent(juce::MidiMessage::noteOff(note.channel, note.note), endTick);
    }

    juce::MidiFile midiFile;
    midiFile.setTicksPerQuarterNote(ticksPerQuarter);
    midiFile.addTrack(sequence);

    auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                   .getChildFile("Melodify");
    if (dir.createDirectory().failed())
        return {};

    // Generate descriptive filename: Melodify-Take-YYYYMMDD-HHMMSS-[firstNote].mid
    auto now = juce::Time::getCurrentTime();
    juce::String timestamp = now.toString(true, true, false, false)
                                  .replace(":", "")
                                  .replace("-", "")
                                  .replace(" ", "-");
    juce::String firstNoteName = "";
    if (noteCount > 0)
    {
        static const char* names[] = {"C", "C#", "D", "D#", "E", "F",
                                      "F#", "G", "G#", "A", "A#", "B"};
        int n = finishedNotes[0].note;
        if (n >= 0 && n <= 127)
            firstNoteName = "-" + juce::String(names[n % 12]) + juce::String(n / 12 - 1);
    }
    juce::String filename = "Melodify-Take-" + timestamp + firstNoteName + ".mid";

    auto file = dir.getChildFile(filename);
    file.deleteFile();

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
        && newGainDb == engineConfig.inputGainDb)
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
    uiTranspose.store(newTranspose);

    engineConfig.validate();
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
            apvts.replaceState(juce::ValueTree::fromXml(*xml));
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
