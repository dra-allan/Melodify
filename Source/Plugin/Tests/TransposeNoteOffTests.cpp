#include <catch2/catch_test_macros.hpp>

#include "MelodifyAudioProcessor.h"
#include "MelodifyParameters.h"

#include <cmath>

namespace
{

using namespace Melodify;

constexpr double kSampleRate = 44100.0;
constexpr int kBlockSize = 512;
constexpr double kToneHz = 220.0;

struct CapturedNote
{
    bool found = false;
    int note = -1;
    int channel = 0;
};

// Wraps a real MelodifyAudioProcessor and feeds it synthetic blocks, capturing
// the circled MIDI it emits. This exercises the actual note-on/note-off path
// rather than a mock.
struct Harness
{
    MelodifyAudioProcessor processor;
    juce::AudioBuffer<float> buffer{ 1, kBlockSize };
    juce::MidiBuffer midi;
    double sampleIndex = 0.0;

    Harness()
    {
        processor.prepareToPlay(kSampleRate, kBlockSize);
    }

    void setTranspose(int semitones)
    {
        if (auto* p = processor.getAPVTS().getParameter(ParameterIDs::transpose))
            p->setValueNotifyingHost(
                p->getNormalisableRange().convertTo0to1(static_cast<float>(semitones)));
    }

    void fillTone()
    {
        auto* d = buffer.getWritePointer(0);
        for (int i = 0; i < kBlockSize; ++i)
        {
            const double t = (sampleIndex + i) / kSampleRate;
            d[i] = 0.5f * static_cast<float>(std::sin(2.0 * M_PI * kToneHz * t));
        }
        sampleIndex += kBlockSize;
    }

    void fillSilence()
    {
        buffer.clear();
        sampleIndex += kBlockSize;
    }

    CapturedNote processBlockFor(bool wantNoteOn)
    {
        midi.clear();
        processor.processBlock(buffer, midi);

        CapturedNote result;
        for (const auto meta : midi)
        {
            const auto message = meta.getMessage();
            if (message.isNoteOn() == wantNoteOn)
            {
                result.found = true;
                result.note = message.getNoteNumber();
                result.channel = message.getChannel();
                break;
            }
        }
        return result;
    }
};

CapturedNote runToneUntilNoteOn(Harness& harness)
{
    // Up to ~2.3 s of tone; a clean 220 Hz note should fire well before that.
    for (int block = 0; block < 200; ++block)
    {
        harness.fillTone();
        if (const auto noteOn = harness.processBlockFor(true); noteOn.found)
            return noteOn;
    }
    return {};
}

} // namespace

TEST_CASE("Changing transpose while a note is held keeps its note-off pitch",
          "[transpose]")
{
    Harness harness;
    const auto noteOn = runToneUntilNoteOn(harness);
    REQUIRE(noteOn.found);

    // Change transpose while the note is still sounding.
    harness.setTranspose(12);

    CapturedNote noteOff;
    for (int block = 0; block < 200 && !noteOff.found; ++block)
    {
        harness.fillSilence();
        noteOff = harness.processBlockFor(false);
    }

    REQUIRE(noteOff.found);
    REQUIRE(noteOff.note == noteOn.note);
    REQUIRE(noteOff.channel == noteOn.channel);
}

TEST_CASE("Stopping after a held note emits the sounding note's note-off",
          "[transpose]")
{
    Harness harness;
    const auto noteOn = runToneUntilNoteOn(harness);
    REQUIRE(noteOn.found);

    // A host stop / device change calls releaseResources while the note is held,
    // then the next block (if any) must flush the same sounding note.
    harness.setTranspose(-12);
    harness.processor.releaseResources();

    harness.fillSilence();
    const auto noteOff = harness.processBlockFor(false);

    REQUIRE(noteOff.found);
    REQUIRE(noteOff.note == noteOn.note);
    REQUIRE(noteOff.channel == noteOn.channel);
}
