#include <catch2/catch_test_macros.hpp>

#include "Harmony/ScaleEngine.h"

#include <array>

using namespace Melodify;

TEST_CASE("ScaleEngine builds expected pitch-class masks", "[harmony][scale]")
{
    // C Major: C(0), D(2), E(4), F(5), G(7), A(9), B(11)
    const uint16_t cMaj = ScaleEngine::getScaleMask(ScaleType::Major, 0);
    REQUIRE(ScaleEngine::countNotesInMask(cMaj) == 7);
    REQUIRE((cMaj & (1u << 0)) != 0);
    REQUIRE((cMaj & (1u << 1)) == 0);
    REQUIRE((cMaj & (1u << 4)) != 0);
    REQUIRE((cMaj & (1u << 11)) != 0);

    // A Minor (relative of C Major) has the exact same 7 pitch classes
    const uint16_t aMin = ScaleEngine::getScaleMask(ScaleType::Minor, 9);
    REQUIRE(aMin == cMaj);
}

TEST_CASE("ScaleEngine quantizes out-of-scale notes to nearest scale degree", "[harmony][quantize]")
{
    const uint16_t cMaj = ScaleEngine::getScaleMask(ScaleType::Major, 0);

    // C4 (60) is already in C Major
    REQUIRE(ScaleEngine::quantizeNote(60, 0, cMaj, 0, 0.0f) == 60);

    // C#4 (61) is equidistant between C4 (60) and D4 (62); centsDeviation breaks the tie
    REQUIRE(ScaleEngine::quantizeNote(61, 0, cMaj, 0, 15.0f) == 62);
    REQUIRE(ScaleEngine::quantizeNote(61, 0, cMaj, 0, -15.0f) == 60);

    // Stickiness holds previous quantized note across 1-semitone boundary
    REQUIRE(ScaleEngine::quantizeNote(61, 0, cMaj, 80, 15.0f, 60) == 60);
}

TEST_CASE("ScaleEngine suggests matching scales from observed pitch classes", "[harmony][suggest]")
{
    // Observe A, C, D, E, G (A Pentatonic Minor)
    const uint16_t obs = static_cast<uint16_t>(
        (1u << 9) | (1u << 0) | (1u << 2) | (1u << 4) | (1u << 7));

    std::array<ScaleMatch, 4> matches {};
    REQUIRE(ScaleEngine::suggestScales(obs, matches) == 4);
    REQUIRE(matches[0].matchPercent == 100);
    REQUIRE(ScaleEngine::countNotesInMask(matches[0].mask) == 5);
    // Relative pair: both C Major Pentatonic (0) and A Minor Pentatonic (9) match 100%
    const bool hasAMinPent = (matches[0].rootPc == 9 && matches[0].type == ScaleType::PentatonicMinor)
                          || (matches[1].rootPc == 9 && matches[1].type == ScaleType::PentatonicMinor);
    const bool hasCMajPent = (matches[0].rootPc == 0 && matches[0].type == ScaleType::PentatonicMajor)
                          || (matches[1].rootPc == 0 && matches[1].type == ScaleType::PentatonicMajor);
    REQUIRE(hasAMinPent);
    REQUIRE(hasCMajPent);
}

TEST_CASE("ScaleEngine expands diatonic triads and 7ths in A Minor", "[harmony][chords]")
{
    const uint16_t aMin = ScaleEngine::getScaleMask(ScaleType::Minor, 9);
    std::array<int, 4> notes {};

    // A3 (57) -> A3 (57), C4 (60), E4 (64)
    REQUIRE(ScaleEngine::expandChord(57, ChordMode::Triads, aMin, notes) == 3);
    REQUIRE(notes[0] == 57);
    REQUIRE(notes[1] == 60);
    REQUIRE(notes[2] == 64);

    // C4 (60) -> C4 (60), E4 (64), G4 (67), B4 (71)
    REQUIRE(ScaleEngine::expandChord(60, ChordMode::Sevenths, aMin, notes) == 4);
    REQUIRE(notes[0] == 60);
    REQUIRE(notes[1] == 64);
    REQUIRE(notes[2] == 67);
    REQUIRE(notes[3] == 71);

    // Off returns just the root note
    REQUIRE(ScaleEngine::expandChord(60, ChordMode::Off, aMin, notes) == 1);
    REQUIRE(notes[0] == 60);
}
