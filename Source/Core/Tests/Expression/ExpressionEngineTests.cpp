#include <catch2/catch_test_macros.hpp>

#include "Expression/ExpressionEngine.h"

#include <cmath>
#include <vector>

using namespace Melodify;

TEST_CASE("ExpressionEngine tracks amplitude and brightness from audio", "[expression]")
{
    ExpressionEngine engine;
    engine.prepare(48000.0, 20.0f);

    constexpr int n = 512;
    std::vector<float> lowTone(n);
    std::vector<float> highTone(n);

    for (int i = 0; i < n; ++i)
    {
        const double t = static_cast<double>(i) / 48000.0;
        lowTone[static_cast<size_t>(i)]  = 0.3f * static_cast<float>(std::sin(2.0 * M_PI * 150.0 * t));
        highTone[static_cast<size_t>(i)] = 0.3f * static_cast<float>(std::sin(2.0 * M_PI * 1800.0 * t));
    }

    ExpressionFrame lowFrame;
    for (int b = 0; b < 8; ++b)
        engine.process(lowTone.data(), n, true, 0.0f, 0.21f, lowFrame);

    const float lowBright = lowFrame.brightness;
    REQUIRE(lowFrame.amplitude > 0.5f);

    ExpressionFrame highFrame;
    for (int b = 0; b < 16; ++b)
        engine.process(highTone.data(), n, true, 0.0f, 0.21f, highFrame);

    REQUIRE(highFrame.brightness > lowBright);
}

TEST_CASE("ExpressionEngine detects vibrato modulation from oscillating cents", "[expression][vibrato]")
{
    ExpressionEngine engine;
    engine.prepare(48000.0, 20.0f);

    constexpr int n = 512;
    std::vector<float> tone(n, 0.2f);
    ExpressionFrame frame;

    // 5 Hz vibrato oscillating +/- 35 cents
    for (int b = 0; b < 32; ++b)
    {
        const double t = static_cast<double>(b * n) / 48000.0;
        const float cents = 35.0f * static_cast<float>(std::sin(2.0 * M_PI * 5.0 * t));
        engine.process(tone.data(), n, true, cents, 0.2f, frame);
    }

    REQUIRE(frame.vibratoExtent > 15.0f);
    REQUIRE(engine.getNormalizedVibrato() > 0.1f);
}
