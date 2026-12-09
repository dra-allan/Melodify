#include <catch2/catch_test_macros.hpp>

#include "Takes/TakeMusicalizer.h"

#include <cmath>
#include <vector>

namespace
{
using namespace Melodify;

bool near(double actual, double expected, double tolerance = 1.0e-6)
{
    return std::abs(actual - expected) <= tolerance;
}

TakeNote note(int pitch, double start, double end)
{
    TakeNote n;
    n.note = pitch;
    n.startBeats = start;
    n.endBeats = end;
    return n;
}
} // namespace

TEST_CASE("Light quantisation pulls near-grid starts partway", "[take][musicalize]")
{
    TakeMusicalizeOptions options;
    options.bpm = 120.0;
    options.gridBeats = 0.25;
    options.quantizeToleranceMs = 45.0;

    std::vector<TakeNote> notes{
        note(60, 0.00, 0.50),
        note(64, 0.58, 0.80),
    };

    musicalizeTake(notes, options);

    REQUIRE(near(notes[0].startBeats, 0.0));
    // nearest grid is 0.50; 0.08 beats away, pulled by 45%.
    REQUIRE(near(notes[1].startBeats, 0.544));
}

TEST_CASE("Notes outside the tolerance keep their groove", "[take][musicalize]")
{
    TakeMusicalizeOptions options;
    options.bpm = 120.0;
    options.gridBeats = 0.25;
    options.quantizeToleranceMs = 45.0;

    std::vector<TakeNote> notes{
        note(60, 0.00, 0.50),
        note(64, 0.62, 0.80),
    };

    musicalizeTake(notes, options);

    REQUIRE(near(notes[1].startBeats, 0.62));
}

TEST_CASE("Downbeats pull harder than subdivisions", "[take][musicalize]")
{
    TakeMusicalizeOptions options;
    options.bpm = 120.0;
    options.gridBeats = 0.25;
    options.quantizeToleranceMs = 45.0;

    std::vector<TakeNote> notes{
        note(60, 0.08, 0.50),
        note(64, 1.33, 1.50),
    };

    musicalizeTake(notes, options);

    // The first note sits 0.08 beats before bar 1 and is pulled 90%; the
    // second sits 0.08 beats after 1.25 and is pulled only 45%.
    REQUIRE(near(notes[0].startBeats, 0.0));
    REQUIRE(near(notes[1].startBeats, 1.286));
}

TEST_CASE("Close notes become legato and short tails get a minimum length", "[take][musicalize]")
{
    TakeMusicalizeOptions options;
    options.bpm = 120.0;
    options.quantizeToleranceMs = 0.0;

    std::vector<TakeNote> notes{
        note(60, 0.00, 0.20),
        note(64, 0.30, 0.35),
        note(67, 0.70, 0.72),
    };

    musicalizeTake(notes, options);

    REQUIRE(near(notes[0].endBeats, notes[1].startBeats));
    REQUIRE(near(notes[1].endBeats, 0.54));
    REQUIRE(near(notes[2].endBeats, 0.94));
}

TEST_CASE("Repeated pitches keep one tick between notes", "[take][musicalize]")
{
    TakeMusicalizeOptions options;
    options.bpm = 120.0;
    options.quantizeToleranceMs = 0.0;
    options.ticksPerQuarter = 960;

    std::vector<TakeNote> notes{
        note(60, 0.00, 0.20),
        note(60, 0.30, 0.50),
    };

    musicalizeTake(notes, options);

    REQUIRE(near(notes[0].endBeats, 0.30 - 1.0 / 960.0));
    REQUIRE(near(notes[1].startBeats, 0.30));
}

TEST_CASE("The final note does not chop off immediately", "[take][musicalize]")
{
    TakeMusicalizeOptions options;
    options.bpm = 120.0;
    options.quantizeToleranceMs = 0.0;

    std::vector<TakeNote> notes{ note(60, 0.00, 0.05) };

    musicalizeTake(notes, options);

    REQUIRE(near(notes[0].endBeats, 0.24));
}
