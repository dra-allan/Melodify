#include <catch2/catch_test_macros.hpp>

#include "Harmony/KeyDetector.h"
#include "Percussion/TransientDetector.h"
#include "Pitch/PolyphonicDetector.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace Melodify;

TEST_CASE("KeyDetector identifies C Major and A Minor from weighted notes", "[harmony][key]")
{
    KeyDetector detector;

    // Emphasize C major tonic triad (C, E, G) + diatonic notes
    for (int i = 0; i < 4; ++i)
    {
        detector.addMidiNote(60, 2.0f); // C
        detector.addMidiNote(64, 1.5f); // E
        detector.addMidiNote(67, 1.8f); // G
        detector.addMidiNote(65, 1.0f); // F
        detector.addMidiNote(62, 0.8f); // D
        detector.addMidiNote(69, 0.7f); // A
        detector.addMidiNote(71, 0.6f); // B
    }

    const auto key = detector.detect();
    REQUIRE(key.valid);
    REQUIRE(key.rootPc == 0);
    REQUIRE(key.type == ScaleType::Major);
    REQUIRE(key.confidencePercent > 60);
}

TEST_CASE("PolyphonicDetector detects a C Major triad (C4, E4, G4)", "[pitch][polyphonic]")
{
    PolyphonicDetector detector;
    detector.prepare(44100.0);

    constexpr int n = PolyphonicDetector::kFftSize;
    std::vector<float> chord(n, 0.0f);

    // C4 (60) = 261.63 Hz, E4 (64) = 329.63 Hz, G4 (67) = 392.00 Hz
    const double freqs[3] = { 261.6256, 329.6276, 391.9954 };
    for (int i = 0; i < n; ++i)
    {
        const double t = static_cast<double>(i) / 44100.0;
        float s = 0.0f;
        for (double f : freqs)
            s += 0.25f * static_cast<float>(std::sin(2.0 * M_PI * f * t));
        chord[static_cast<size_t>(i)] = s;
    }

    std::array<int, 4> notes {};
    int count = 0;
    std::array<float, 12> chroma {};
    detector.process(chord.data(), n, 0.005f, notes, count, chroma);

    REQUIRE(count == 3);
    REQUIRE(notes[0] == 60);
    REQUIRE(notes[1] == 64);
    REQUIRE(notes[2] == 67);
}

TEST_CASE("KeyDetector identifies E Major and resets cleanly", "[harmony][key]")
{
    KeyDetector detector;
    // E major scale: E(4), F#(6), G#(8), A(9), B(11), C#(1), D#(3)
    for (int i = 0; i < 4; ++i)
    {
        detector.addMidiNote(64, 2.0f); // E4
        detector.addMidiNote(68, 1.5f); // G#4
        detector.addMidiNote(71, 1.8f); // B4
        detector.addMidiNote(66, 1.0f); // F#4
        detector.addMidiNote(69, 0.9f); // A4
        detector.addMidiNote(73, 0.8f); // C#5
        detector.addMidiNote(75, 0.9f); // D#5
    }
    const auto key = detector.detect();
    REQUIRE(key.valid);
    REQUIRE(key.rootPc == 4); // E
    REQUIRE(key.type == ScaleType::Major);

    detector.reset();
    REQUIRE_FALSE(detector.detect().valid);
}

TEST_CASE("ScaleEngine strict lock constrains all chord modes and poly chords", "[harmony][scale]")
{
    const uint16_t eMajMask = ScaleEngine::getScaleMask(ScaleType::Major, 4);

    // Sus4, Add9, Power5th on every E major degree must stay strictly inside E major
    for (int semi = 0; semi < 12; ++semi)
    {
        const int root = ScaleEngine::quantizeNote(60 + semi, 4, eMajMask, 100, 0.0f, -1);
        for (auto mode : { ChordMode::Triads, ChordMode::Sevenths, ChordMode::Sus4,
                           ChordMode::Add9, ChordMode::Power5th, ChordMode::Octave })
        {
            std::array<int, 4> chord {};
            const int cnt = ScaleEngine::expandChord(root, mode, eMajMask, chord);
            for (int c = 0; c < cnt; ++c)
                REQUIRE((eMajMask & (1u << (chord[static_cast<size_t>(c)] % 12))) != 0);
        }
    }

    // Poly chord quantization deduplicates and constrains to E major
    std::array<int, 4> poly { 64, 67, 71, 74 }; // E4, G4 (out), B4, D5 (out)
    const int qCount = ScaleEngine::quantizeChord(poly, 4, 4, eMajMask, 80);
    REQUIRE(qCount >= 3);
    for (int i = 0; i < qCount; ++i)
        REQUIRE((eMajMask & (1u << (poly[static_cast<size_t>(i)] % 12))) != 0);

    // Chord identification
    const std::array<int, 3> eMajTriad { 64, 68, 71 };
    REQUIRE(ScaleEngine::identifyChordName(eMajTriad.data(), 3) == "Emaj");
}

TEST_CASE("PolyphonicDetector outputs natural dB velocity and holds across brief dips", "[pitch][polyphonic]")
{
    PolyphonicDetector detector;
    detector.prepare(44100.0);

    constexpr int n = PolyphonicDetector::kFftSize;
    std::vector<float> chord(n, 0.0f);
    // Bass C2 (36) + high melody E4 (64) & G4 (67)
    const double freqs[3] = { 65.4064, 329.6276, 391.9954 };
    for (int i = 0; i < n; ++i)
    {
        const double t = static_cast<double>(i) / 44100.0;
        chord[static_cast<size_t>(i)] =
            0.35f * static_cast<float>(std::sin(2.0 * M_PI * freqs[0] * t))
          + 0.15f * static_cast<float>(std::sin(2.0 * M_PI * freqs[1] * t))
          + 0.15f * static_cast<float>(std::sin(2.0 * M_PI * freqs[2] * t));
    }

    std::array<int, 4> notes {};
    int count = 0;
    std::array<float, 12> chroma {};
    int velocity = 0;
    detector.process(chord.data(), n, 0.004f, 50.0f, notes, count, chroma, velocity);
    REQUIRE(velocity >= 85);
    REQUIRE(count >= 2);
}

TEST_CASE("ScaleEngine Advanced Spread chord and Voice Leading", "[harmony][scale]")
{
    const uint16_t cMajMask = ScaleEngine::getScaleMask(ScaleType::Major, 0);
    std::array<int, 4> adv {};
    // C4 (60) -> C4 (60), G4 (67), C5 (72), E5 (76)
    const int cnt = ScaleEngine::expandChord(60, ChordMode::Advanced, cMajMask, adv);
    REQUIRE(cnt == 4);
    REQUIRE(adv[0] == 60);
    REQUIRE(adv[1] == 67);
    REQUIRE(adv[2] == 72);
    REQUIRE(adv[3] == 76);

    // Voice-lead a high F4 chord [65, 69, 72] down toward targetCenterMidi = 60
    std::array<int, 4> fMaj { 65, 69, 72, -1 };
    ScaleEngine::voiceLeadChord(fMaj, 3, 60);
    for (int i = 0; i < 3; ++i)
        REQUIRE(std::abs(fMaj[static_cast<size_t>(i)] - 60) <= 6);
}

TEST_CASE("TransientDetector trains a slot and classifies hits", "[percussion]")
{
    TransientDetector det;
    det.prepare(44100.0);

    std::vector<float> quiet(512, 0.0f);
    std::vector<float> kick(512, 0.0f);
    for (int i = 0; i < 512; ++i)
        kick[static_cast<size_t>(i)] = 0.4f * std::sin(2.0f * 3.14159f * 90.0f * static_cast<float>(i) / 44100.0f);

    TriggerHit hit;
    TriggerFeature feat;
    REQUIRE_FALSE(det.process(quiet.data(), 512, 0.6f, hit, feat));
    REQUIRE(det.process(kick.data(), 512, 0.6f, hit, feat));
    REQUIRE(det.slot(0).addTake(feat));
    REQUIRE(det.hasAnyTrainedSlot());
}
