#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

#include "MelodifyParameters.h"
#include "Events/EngineConfiguration.h"
#include "Streaming/StreamingPitchPipeline.h"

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
class MelodifyAudioProcessor final : public juce::AudioProcessor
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

    // --- Record-take capture (message thread API) ---
    enum class TakeState { idle, armed, recording, sealing, ready };

    void startTakeRecording();
    void stopTakeRecording();
    void cancelTakeRecording();
    bool finalizeStalledTake();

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

private:
    void updateConfigFromParams();

    struct CapturedNote
    {
        int note = 60;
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
    void captureTakeNoteOn(int note, int channel, int velocity,
                           int64_t startSample, double startPpq);
    void captureTakeNoteOff(int64_t endSample, double endPpq);

    // Adds the message to the host buffer and, in the standalone build, pushes a
    // preallocated copy to the virtual MIDI sink (lock-free, no allocation).
    void emitNote(juce::MidiBuffer& midiBuffer, int channel, int note,
                  int velocity, int offset, bool isNoteOn);

    juce::AudioProcessorValueTreeState apvts;

    StreamingPitchPipeline pipeline;
    EngineConfiguration engineConfig;

    std::vector<float> monoScratch;   // per-block mono downmix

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

    int lastNote = -1;
    int lastChannel = 1;
    int activeNote = -1;      // transposed note currently sounding
    int activeChannel = 1;    // its channel
    bool pendingNoteOff = false;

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
    double finishedSampleRate = 44100.0;
    double finishedBarStartPpq = 0.0;
    double finishedBeatsPerBar = 4.0;
    int finishedTimeSigNumerator = 4;
    int finishedTimeSigDenominator = 4;
    bool finishedPpqValid = false;

    std::atomic<TakeState> takeState { TakeState::idle };
    std::atomic<bool> takeReady { false };
    std::atomic<bool> takeStartRequest { false };
    std::atomic<bool> takeStopRequest { false };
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
