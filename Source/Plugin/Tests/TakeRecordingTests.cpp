#include <catch2/catch_test_macros.hpp>

#include "MelodifyAudioProcessor.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <regex>
#include <vector>

namespace
{

using namespace Melodify;

constexpr double kSampleRate = 44100.0;
constexpr int kBlockSize = 512;

struct FakePlayHead final : juce::AudioPlayHead
{
    bool playing = true;
    double ppq = 0.0;
    double bpm = 120.0;

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo position;
        position.setIsPlaying(playing);
        position.setPpqPosition(ppq);
        position.setBpm(bpm);

        TimeSignature signature;
        signature.numerator = 4;
        signature.denominator = 4;
        position.setTimeSignature(signature);
        position.setPpqPositionOfLastBarStart(0.0);
        return position;
    }
};

struct Harness
{
    MelodifyAudioProcessor processor;
    FakePlayHead playHead;
    juce::AudioBuffer<float> buffer{ 1, kBlockSize };
    juce::MidiBuffer midi;
    double sampleIndex = 0.0;
    bool usesPlayHead = false;

    Harness()
    {
        processor.prepareToPlay(kSampleRate, kBlockSize);
    }

    void attachPlayHead(bool playing = true)
    {
        playHead.playing = playing;
        playHead.ppq = 0.0;
        processor.setPlayHeadForTesting(&playHead);
        usesPlayHead = true;
    }

    void fillTone(double hz)
    {
        auto* d = buffer.getWritePointer(0);
        for (int i = 0; i < kBlockSize; ++i)
        {
            const double t = (sampleIndex + i) / kSampleRate;
            d[i] = 0.5f * static_cast<float>(std::sin(2.0 * M_PI * hz * t));
        }
        sampleIndex += kBlockSize;
    }

    void fillSilence()
    {
        buffer.clear();
        sampleIndex += kBlockSize;
    }

    void process()
    {
        if (usesPlayHead)
            playHead.ppq = (sampleIndex - kBlockSize) / kSampleRate * (playHead.bpm / 60.0);

        midi.clear();
        processor.processBlock(buffer, midi);
    }

    bool processUntilNoteOn(double hz, int maxBlocks)
    {
        for (int block = 0; block < maxBlocks; ++block)
        {
            fillTone(hz);
            process();

            for (const auto meta : midi)
                if (meta.getMessage().isNoteOn())
                    return true;
        }
        return false;
    }

    bool processUntilNoteOff(int maxBlocks)
    {
        for (int block = 0; block < maxBlocks; ++block)
        {
            fillSilence();
            process();

            for (const auto meta : midi)
                if (meta.getMessage().isNoteOff())
                    return true;
        }
        return false;
    }
};

struct NoteSpan
{
    juce::int64 startTick = 0;
    juce::int64 endTick = 0;
};

std::vector<NoteSpan> readNoteSpans(const juce::File& file)
{
    std::vector<NoteSpan> spans;

    juce::FileInputStream input(file);
    REQUIRE(input.openedOk());

    juce::MidiFile midiFile;
    REQUIRE(midiFile.readFrom(input));
    REQUIRE(midiFile.getNumTracks() > 0);

    const auto* track = midiFile.getTrack(0);
    REQUIRE(track != nullptr);

    std::map<int, juce::int64> openNotes;
    for (int i = 0; i < track->getNumEvents(); ++i)
    {
        const auto* event = track->getEventPointer(i);
        const auto message = event->message;
        const auto tick = event->message.getTimeStamp();

        if (message.isNoteOn())
        {
            openNotes[message.getNoteNumber()] = static_cast<juce::int64>(tick);
        }
        else if (message.isNoteOff())
        {
            const auto found = openNotes.find(message.getNoteNumber());
            if (found != openNotes.end())
            {
                spans.push_back({ found->second, static_cast<juce::int64>(tick) });
                openNotes.erase(found);
            }
        }
    }

    return spans;
}

} // namespace

TEST_CASE("A recorded take exports a MIDI clip with real note timing and durations",
          "[take]")
{
    Harness harness;
    harness.processor.startTakeRecording();

    REQUIRE(harness.processUntilNoteOn(220.0, 220));

    // Hold the first note long enough to get a measurable duration.
    for (int i = 0; i < 24; ++i)
    {
        harness.fillTone(220.0);
        harness.process();
    }

    REQUIRE(harness.processUntilNoteOff(220));

    // A short rest, then a second, different pitch.
    for (int i = 0; i < 12; ++i)
    {
        harness.fillSilence();
        harness.process();
    }

    REQUIRE(harness.processUntilNoteOn(330.0, 220));

    harness.processor.stopTakeRecording();

    // The stop request is applied on the next audio block.
    harness.fillSilence();
    harness.process();
    REQUIRE_FALSE(harness.processor.isTakeRecording());
    REQUIRE(harness.processor.getTakeNoteCount() == 2);

    const auto file = harness.processor.writeTakeMidiFile();
    REQUIRE(file.existsAsFile());

    auto spans = readNoteSpans(file);
    REQUIRE(spans.size() == 2);

    std::sort(spans.begin(), spans.end(),
              [](const NoteSpan& a, const NoteSpan& b) { return a.startTick < b.startTick; });

    // The clip is trimmed to the first note, so it starts at tick 0.
    REQUIRE(spans[0].startTick == 0);
    REQUIRE(spans[1].startTick > spans[0].startTick);
    REQUIRE(spans[0].endTick > spans[0].startTick);
    REQUIRE(spans[1].endTick > spans[1].startTick);

    file.deleteFile();
}

TEST_CASE("Transport stop finalises the take without another REC press", "[take][transport]")
{
    Harness harness;
    harness.attachPlayHead(true);
    harness.processor.startTakeRecording();

    REQUIRE(harness.processUntilNoteOn(220.0, 220));

    for (int i = 0; i < 12; ++i)
    {
        harness.fillTone(220.0);
        harness.process();
    }

    harness.playHead.playing = false;
    harness.fillSilence();
    harness.process();

    REQUIRE_FALSE(harness.processor.isTakeRecording());
    REQUIRE(harness.processor.isTakeReady());
    REQUIRE(harness.processor.getTakeNoteCount() == 1);

    const auto file = harness.processor.writeTakeMidiFile();
    REQUIRE(file.existsAsFile());
    REQUIRE(!readNoteSpans(file).empty());
    file.deleteFile();
}

TEST_CASE("REC arms while stopped and starts with the transport", "[take][transport]")
{
    Harness harness;
    harness.attachPlayHead(false);
    harness.processor.startTakeRecording();

    harness.fillSilence();
    harness.process();

    REQUIRE(harness.processor.isTakeArmed());
    REQUIRE_FALSE(harness.processor.isTakeRecording());

    harness.playHead.playing = true;
    REQUIRE(harness.processUntilNoteOn(220.0, 220));
    REQUIRE(harness.processor.isTakeRecording());

    harness.processor.stopTakeRecording();
    harness.fillSilence();
    harness.process();

    REQUIRE(harness.processor.isTakeReady());
    REQUIRE(harness.processor.getTakeNoteCount() == 1);
}

TEST_CASE("A stalled take can be sealed from the message thread", "[take][transport]")
{
    Harness harness;
    harness.attachPlayHead(true);
    harness.processor.startTakeRecording();

    REQUIRE(harness.processUntilNoteOn(220.0, 220));
    REQUIRE(harness.processor.finalizeStalledTake());

    REQUIRE(harness.processor.isTakeReady());
    REQUIRE(harness.processor.getTakeNoteCount() == 1);

    const auto file = harness.processor.writeTakeMidiFile();
    REQUIRE(file.existsAsFile());
    file.deleteFile();
}

TEST_CASE("Take MIDI files use YYYYMMDD-HHMMSS naming and avoid same-second collisions",
          "[take][filename]")
{
    auto recordOneA3Take = []() -> juce::File
    {
        Harness harness;
        harness.processor.startTakeRecording();
        REQUIRE(harness.processUntilNoteOn(220.0, 220));
        for (int i = 0; i < 8; ++i)
        {
            harness.fillTone(220.0);
            harness.process();
        }
        harness.processor.stopTakeRecording();
        harness.fillSilence();
        harness.process();
        REQUIRE(harness.processor.isTakeReady());
        return harness.processor.writeTakeMidiFile();
    };

    const auto file1 = recordOneA3Take();
    const auto file2 = recordOneA3Take();

    REQUIRE(file1.existsAsFile());
    REQUIRE(file2.existsAsFile());
    REQUIRE(file1 != file2);

    const std::regex pattern("^Melodify-Take-\\d{8}-\\d{6}-A3(-\\d+)?\\.mid$");
    REQUIRE(std::regex_match(file1.getFileName().toStdString(), pattern));
    REQUIRE(std::regex_match(file2.getFileName().toStdString(), pattern));

    file1.deleteFile();
    file2.deleteFile();
}

TEST_CASE("Recorded take exports full chords when Chords are enabled", "[take][chords]")
{
    Harness harness;
    auto& apvts = harness.processor.getAPVTS();
    if (auto* p = apvts.getParameter(ParameterIDs::chordEnable))
        p->setValueNotifyingHost(1.0f);
    if (auto* p = apvts.getParameter(ParameterIDs::chordMode))
        p->setValueNotifyingHost(p->convertTo0to1(1.0f)); // Triads

    harness.processor.startTakeRecording();
    REQUIRE(harness.processUntilNoteOn(220.0, 220));
    for (int i = 0; i < 8; ++i)
    {
        harness.fillTone(220.0);
        harness.process();
    }
    harness.processor.stopTakeRecording();
    harness.fillSilence();
    harness.process();

    REQUIRE(harness.processor.isTakeReady());
    const auto file = harness.processor.writeTakeMidiFile();
    REQUIRE(file.existsAsFile());

    const auto spans = readNoteSpans(file);
    REQUIRE(spans.size() == 3); // A3 triad = 3 notes exported
    file.deleteFile();
}
