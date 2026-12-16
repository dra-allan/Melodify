#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

#include "MelodifyParameters.h"
#include "Events/EngineConfiguration.h"
#include "Expression/ExpressionEngine.h"
#include "Harmony/KeyDetector.h"
#include "Harmony/ScaleEngine.h"
#include "Percussion/TransientDetector.h"
#include "Pitch/PolyphonicDetector.h"
#include "Streaming/StreamingPitchPipeline.h"
#include "Neural/NeuralStreamer.h"

#if JUCE_STANDALONE_APPLICATION
 #include "StandaloneMidiSink.h"
#endif

namespace Melodify
{

/**
 * @brief Melodify audio processor.
 *
 * Wraps the MelodifyCore YIN detector and note state machine in a JUCE
 * AudioProcessor. Mono-sums the incoming audio, runs it through the pitch
 * pipeline on the audio thread, and emits MIDI note on/off messages.
 */
class MelodifyAudioProcessor final : public juce::AudioProcessor,
                                    private juce::AsyncUpdater
{
public:
    MelodifyAudioProcessor();
    ~MelodifyAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Melodify"; }

    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    juce::AudioProcessorValueTreeState& getAPVTS() { return apvts; }
    double getHostTempoBpm() const noexcept { return hostTempoBpm.load(std::memory_order_relaxed); }
    double getFinishedTakeBpm() const noexcept { return finishedBpm > 0.0 ? finishedBpm : 120.0; }

    // --- UI accessors (message thread) ---
    int   getCurrentNote()       const noexcept { return uiCurrentNote.load(); }
    int   getLastNote()          const noexcept { return uiLastNote.load(); }
    float getCurrentConfidence() const noexcept { return uiConfidence.load(); }
    float getInputLevel()        const noexcept { return uiRms.load(); }
    float getFrequencyHz()       const noexcept { return uiFrequency.load(); }
    float getCents()             const noexcept { return uiCents.load(); }
    int   getLastVelocity()      const noexcept { return uiLastVelocity.load(); }
    int   getNoteOnCount()       const noexcept { return uiNoteOnCount.load(); }
    int   getNoteOffCount()      const noexcept { return uiNoteOffCount.load(); }
    int   getWindowSize()        const noexcept { return uiWindowSize.load(); }
    int   getHopSize()           const noexcept { return uiHopSize.load(); }
    double getSampleRateHz()     const noexcept { return uiSampleRate.load(); }
    int   getTranspose()         const noexcept { return uiTranspose.load(); }
    int   consumeMidiFlash()           noexcept { return midiFlash.exchange(0); }

    /// Copy currently sounding chord/note voices (up to 4) and return voice count (0..4).
    int getActiveChordNotes(std::array<int, 4>& outNotes) const noexcept
    {
        for (int i = 0; i < 4; ++i)
            outNotes[static_cast<size_t>(i)] = uiActiveChordNotes[static_cast<size_t>(i)].load(std::memory_order_relaxed);
        return uiActiveChordCount.load(std::memory_order_relaxed);
    }

    // --- Harmony / Scale API (message thread <-> audio thread) ---
    void setCustomScaleMask(uint16_t mask) noexcept { customScaleMask.store(static_cast<uint16_t>(mask & 0x0FFFu)); }
    uint16_t getCustomScaleMask() const noexcept { return customScaleMask.load(); }
    uint16_t getActiveScaleMask() const noexcept;
    uint16_t getObservedPitchMask() const noexcept { return observedPitchMask.load(); }
    void resetObservedPitchMask() noexcept { observedPitchMask.store(0); }

    // --- Expression telemetry (message thread) ---
    float getExpAmplitude()  const noexcept { return uiExpAmplitude.load(); }
    float getExpWarmth()     const noexcept { return uiExpWarmth.load(); }
    float getExpBrightness() const noexcept { return uiExpBrightness.load(); }
    float getExpVibrato()    const noexcept { return uiExpVibrato.load(); }
    int   getCcValue(int slot) const noexcept
    {
        return (slot >= 0 && slot < 4) ? uiCcValues[static_cast<size_t>(slot)].load() : 0;
    }

    // --- Record-take capture (message thread API) ---
    enum class TakeState { idle, armed, recording, sealing, ready };

    void startTakeRecording();
    void stopTakeRecording();
    void cancelTakeRecording();
    bool finalizeStalledTake();

    /// Auto Capture: when enabled, a take starts as soon as input audio rises
    /// above the trigger floor and seals itself after the input goes quiet.
    void setAutoCaptureEnabled(bool on);
    bool isAutoCaptureEnabled() const noexcept
    {
        return autoCaptureEnabled.load(std::memory_order_relaxed);
    }

    TakeState getTakeState() const noexcept { return takeState.load(); }
    bool isTakeRecording() const noexcept { return takeState.load() == TakeState::recording; }
    bool isTakeArmed() const noexcept { return takeState.load() == TakeState::armed; }
    bool isTakeStartPending() const noexcept { return takeStartRequest.load(); }
    bool isTakeReady() const noexcept { return takeState.load() == TakeState::ready && takeReady.load(); }

    uint64_t getTakeSerial() const noexcept { return takeSerial.load(); }
    int getTakeNoteCount() const noexcept { return takeNoteCount.load(); }
    double getTakeDurationSeconds() const noexcept { return takeDurationSeconds.load(); }
    uint64_t getAudioBlockCounter() const noexcept { return audioBlockCounter.load(); }

    /// Test hook: the host normally sets this protected AudioProcessor field.
    void setPlayHeadForTesting(juce::AudioPlayHead* playHeadIn) noexcept
    {
        playHead.store(playHeadIn);
    }

    /// Build the finished take as a standard MIDI file. Call on the message
    /// thread after recording has stopped. Returns an empty File on failure.
    juce::File writeTakeMidiFile() const;

    /// Transcribe an audio file into a ready-to-drag MIDI take. This is the
    /// worker entry point; use queueAudioFileTranscription from the UI.
    bool transcribeAudioFile(const juce::File& file);

    enum class OfflineImportState { idle, processing, complete, noNotes, failed, modelUnavailable };
    bool queueAudioFileTranscription(const juce::File& file);
    struct EditableTakeNote { int pitch = 60, velocity = 80; double startSeconds = 0.0, durationSeconds = 0.1; };
    std::vector<EditableTakeNote> copyEditableTakeNotes() const;
    bool editTakeNote(int index, const EditableTakeNote& note);
    bool exportTakeMidi(const juce::File& destination) const;
    juce::Array<juce::File> getSeparatedStemFiles() const;
    OfflineImportState getOfflineImportState() const noexcept
    {
        return static_cast<OfflineImportState>(offlineImportState.load(std::memory_order_acquire));
    }

    // --- Neural engine status (message thread) ---
    int getLiveEngineMode() const noexcept;
    bool isNeuralEngineReady() const noexcept;
    bool isNeuralEngineActive() const noexcept;
    juce::String getNeuralStatusText() const;

    // --- Auto Key Detector (message thread) ---
    DetectedKey getDetectedKey() const noexcept;
    void resetKeyDetector() noexcept { keyResetRequested.store(true); }

    // --- Percussion & Triggers API (message thread <-> audio thread) ---
    void startTriggerTraining(int slotIndex) noexcept { trainingSlotIndex.store(slotIndex); }
    void stopTriggerTraining() noexcept { trainingSlotIndex.store(-1); }
    int  getTrainingSlot() const noexcept { return trainingSlotIndex.load(); }
    void clearTriggerSlot(int slotIndex) noexcept;
    void setTriggerMidiNote(int slotIndex, int midiNote) noexcept;
    void setTriggerVelSensitive(int slotIndex, bool velSens) noexcept;
    void setTriggerSensitivity(float sens) noexcept { triggerSensitivity.store(juce::jlimit(0.0f, 1.0f, sens)); }
    float getTriggerSensitivity() const noexcept { return triggerSensitivity.load(); }
    void previewTriggerPad(int slotIndex) noexcept { previewTriggerSlotRequest.store(slotIndex); }
    int  getTriggerTakeCount(int slotIndex) const noexcept;
    int  getTriggerMidiNote(int slotIndex) const noexcept;
    bool isTriggerVelSensitive(int slotIndex) const noexcept;
    int  consumeLastTriggeredSlot() noexcept { return lastTriggeredSlot.exchange(-1); }

private:
    void updateConfigFromParams();

    // --- Neural live transcription ---
    void handleAsyncUpdate() override;
    void startNeuralEngineForCurrentMode();
    void stopNeuralEngine();
    void processNeuralMidi(juce::MidiBuffer& midiBuffer, int64_t blockStartSample,
                           int numSamples, double blockPpq, bool ppqValid,
                           double blockBpm, bool capturingTake);
    void captureNeuralNoteOn(int note, int channel, int velocity,
                             int64_t startSample, double startPpq);
    void captureNeuralNoteOff(int note, int64_t endSample, double endPpq);

    void emitNote(juce::MidiBuffer& midiBuffer, int channel, int note,
                  int velocity, int offset, bool isNoteOn);
    void emitNoteRaw(juce::MidiBuffer& midiBuffer, int channel, int note,
                     int velocity, int offset, bool isNoteOn);

    struct CapturedNote
    {
        std::array<int, 4> notes { 60, -1, -1, -1 };
        int noteCount = 1;
        int channel = 1;
        int velocity = 64;
        int64_t startSample = 0;
        int64_t endSample = 0;
        double startPpq = 0.0;
        double endPpq = 0.0;
        bool open = false;
    };

    static constexpr int kMaxCapturedNotes = 4096;

    void resetTakeState();
    void beginTake(int64_t blockStartSample, double blockPpq, double blockBpm, bool ppqValid,
                   double barStartPpq, double beatsPerBar, int timeSigNumerator,
                   int timeSigDenominator);
    void endTake(int64_t blockEndSample, double blockEndPpq);
    void publishFinishedTake();
    void captureTakeNoteOn(const int* chordNotes, int noteCount, int channel, int velocity,
                           int64_t startSample, double startPpq);
    void captureTakeNoteOff(int64_t endSample, double endPpq);

    juce::AudioProcessorValueTreeState apvts;

    StreamingPitchPipeline pipeline;
    StreamingPitchPipeline highBandPipeline;
    PolyphonicDetector polyDetector;
    ExpressionEngine expressionEngine;
    KeyDetector liveKeyDetector;
    TransientDetector transientDetector;
    EngineConfiguration engineConfig;
    EngineConfiguration highBandConfig;

    // --- Neural live transcription ---
    std::unique_ptr<NeuralStreamer> neuralStreamer;
    std::atomic<int> neuralRequestedMode { 0 };
    std::atomic<int> neuralModelState { 0 };   // 0 off, 1 loading, 2 ready, 3 failed
    std::atomic<double> neuralWindowSec { 0.0 };
    std::vector<NeuralEvent> neuralEventScratch;
    std::array<bool, 128> neuralOpen {};
    std::array<int, 128> neuralOutputNote {};
    std::array<int, 128> neuralCaptureIndex {};
    bool neuralTookOver = false;

    struct PreviewVoice
    {
        int midiNote = -1;
        double phase = 0.0;
        float env = 0.0f;
        bool gate = false;
    };
    std::array<PreviewVoice, 4> previewVoices {};
    int lastChordCenterMidi = 60;

    std::atomic<int>   trainingSlotIndex { -1 };
    std::atomic<int>   lastTriggeredSlot { -1 };
    std::atomic<int>   previewTriggerSlotRequest { -1 };
    std::atomic<float> triggerSensitivity { 0.55f };
    std::array<std::atomic<int>, TransientDetector::kNumSlots> uiTriggerTakeCounts {};
    std::array<std::atomic<int>, TransientDetector::kNumSlots> uiTriggerMidiNotes {};
    std::array<std::atomic<bool>, TransientDetector::kNumSlots> uiTriggerVelSens {};

    struct BiquadState
    {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;

        void reset() noexcept { z1 = 0.0f; z2 = 0.0f; }
        void setLowPass(double sr, float cutoffHz, float q = 0.70710678f) noexcept;
        void setHighPass(double sr, float cutoffHz, float q = 0.70710678f) noexcept;
        float processSample(float x) noexcept
        {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    BiquadState lowBandFilter;
    BiquadState highBandFilter;

    std::vector<float> monoScratch;   // per-block mono downmix
    std::vector<float> lowScratch;    // dual-band low-pass buffer
    std::vector<float> highScratch;   // dual-band high-pass buffer
    std::array<float, PolyphonicDetector::kFftSize> polyRing {};
    int polyRingFill = 0;
    int polyHopAccum = 0;

    std::atomic<int>    uiCurrentNote{-1};
    std::atomic<int>    uiLastNote{-1};
    std::atomic<float>  uiConfidence{0.0f};
    std::atomic<float>  uiRms{0.0f};
    std::atomic<float>  uiFrequency{0.0f};
    std::atomic<float>  uiCents{0.0f};
    std::atomic<int>    uiLastVelocity{0};
    std::atomic<int>    uiNoteOnCount{0};
    std::atomic<int>    uiNoteOffCount{0};
    std::atomic<int>    uiWindowSize{0};
    std::atomic<int>    uiHopSize{0};
    std::atomic<double> uiSampleRate{0.0};
    std::atomic<int>    uiTranspose{0};
    std::atomic<int>    midiFlash{0};
    std::array<std::atomic<int>, 4> uiActiveChordNotes { { {-1}, {-1}, {-1}, {-1} } };
    std::atomic<int>    uiActiveChordCount{0};

    int lastNote = -1;
    int lastChannel = 1;
    int activeNote = -1;      // transposed/quantized root note currently sounding
    int activeChannel = 1;    // its channel
    std::array<int, 4> activeChordNotes { -1, -1, -1, -1 };
    int activeChordCount = 0;
    int lastQuantizedNote = -1;
    int activeLowNote = -1;
    int activeHighNote = -1;
    int lastQuantizedLowNote = -1;
    int lastQuantizedHighNote = -1;
    int silenceSamplesAccum = 0;
    bool pendingNoteOff = false;

    std::atomic<uint16_t> customScaleMask { 0x0AD5u }; // default A Minor mask
    std::atomic<uint16_t> observedPitchMask { 0 };

    std::atomic<int>  uiDetectedKeyRoot  { 9 };
    std::atomic<int>  uiDetectedKeyType  { static_cast<int>(ScaleType::Minor) };
    std::atomic<int>  uiDetectedKeyConf  { 0 };
    std::atomic<bool> uiDetectedKeyValid { false };
    std::atomic<bool> keyResetRequested  { false };

    std::atomic<float> uiExpAmplitude  { 0.0f };
    std::atomic<float> uiExpWarmth     { 0.5f };
    std::atomic<float> uiExpBrightness { 0.0f };
    std::atomic<float> uiExpVibrato    { 0.0f };
    std::array<std::atomic<int>, 4> uiCcValues {};
    std::array<int, 4> lastSentCc { -1, -1, -1, -1 };
    int lastSentPitchBend = -1;

    // Record-take capture. Audio-thread writers use the plain fields; the
    // message thread only reads them after the take is sealed.
    std::array<CapturedNote, kMaxCapturedNotes> capturedNotes {};
    std::array<CapturedNote, kMaxCapturedNotes> finishedNotes {};
    int captureWriteCount = 0;
    int captureActiveIndex = -1;
    int finishedWriteCount = 0;
    int64_t takeStartSample = 0;
    double takeStartPpq = 0.0;
    double takeBpm = 120.0;
    double takeSampleRate = 44100.0;
    double takeBarStartPpq = 0.0;
    double takeBeatsPerBar = 4.0;
    int takeTimeSigNumerator = 4;
    int takeTimeSigDenominator = 4;
    bool takePpqValid = false;

    double finishedBpm = 120.0;
    std::atomic<double> hostTempoBpm { 120.0 };
    double finishedSampleRate = 44100.0;
    double finishedBarStartPpq = 0.0;
    double finishedTakeStartPpq = 0.0;
    int64_t finishedTakeStartSample = 0;
    double finishedBeatsPerBar = 4.0;
    int finishedTimeSigNumerator = 4;
    int finishedTimeSigDenominator = 4;
    bool finishedPpqValid = false;
    bool finishedImportedAudio = false;

    std::atomic<TakeState> takeState { TakeState::idle };
    std::atomic<bool> takeReady { false };
    std::atomic<int> offlineImportState { static_cast<int>(OfflineImportState::idle) };
    juce::Array<juce::File> separatedStemFiles;
    mutable std::mutex separatedStemMutex;
    juce::ThreadPool offlineTranscriptionPool { 1 };
    std::atomic<bool> takeStartRequest { false };
    std::atomic<bool> takeStopRequest { false };

    // --- Auto Capture ---
    std::atomic<bool> autoCaptureEnabled { false };
    std::atomic<int64_t> autoCaptureOnSamples { 0 };
    std::atomic<int64_t> autoCaptureSilenceSamples { 0 };
    static constexpr float kAutoCaptureThresholdDb = -45.0f;
    std::atomic<uint64_t> takeSerial { 0 };
    std::atomic<int> takeNoteCount { 0 };
    std::atomic<double> takeDurationSeconds { 0.0 };

    bool wasHostPlaying = false;
    bool lastHostPpqValid = false;
    double lastHostPpq = 0.0;
    std::atomic<bool> audioProcessing { false };
    std::atomic<uint64_t> audioBlockCounter { 0 };
    std::atomic<int64_t> lastBlockEndSample { 0 };
    std::atomic<double> lastBlockEndPpq { 0.0 };

#if JUCE_STANDALONE_APPLICATION
    std::unique_ptr<StandaloneMidiSink> midiSink;
#endif

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MelodifyAudioProcessor)
};

} // namespace Melodify
