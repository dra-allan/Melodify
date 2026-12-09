#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace Melodify
{

/**
 * @brief Custom LookAndFeel for the Melodify hardware aesthetic.
 * Dark charcoal, lavender accents, hardware corners.
 */
class MelodifyLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    MelodifyLookAndFeel();
    ~MelodifyLookAndFeel() override = default;

    int getSliderThumbRadius(juce::Slider& slider) override;

    inline static const juce::Colour background     = juce::Colour(0xFF0E0F12);
    inline static const juce::Colour panel          = juce::Colour(0xFF24262B);
    inline static const juce::Colour panelLow       = juce::Colour(0xFF1D1E23);
    inline static const juce::Colour panelHigh      = juce::Colour(0xFF2E3138);
    inline static const juce::Colour accent         = juce::Colour(0xFFA78BFA);
    inline static const juce::Colour accentBright   = juce::Colour(0xFFCEBDFF);
    inline static const juce::Colour onAccent       = juce::Colour(0xFF381385);
    inline static const juce::Colour text           = juce::Colour(0xFFEAECEF);
    inline static const juce::Colour textMuted      = juce::Colour(0xFFB0B5C0);
    inline static const juce::Colour outline        = juce::Colour(0xFF3E424D);
    inline static const juce::Colour outlineVariant = juce::Colour(0xFF464952);
    inline static const juce::Colour listening      = juce::Colour(0xFF22C55E);
    inline static const juce::Colour muted          = juce::Colour(0xFFEF4444);
    inline static const juce::Colour warning        = juce::Colour(0xFFF59E0B);

    void drawRotarySlider(juce::Graphics&, int x, int y, int width, int height,
                          float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                          juce::Slider&) override;

    void drawLinearSlider(juce::Graphics&, int x, int y, int width, int height,
                          float sliderPos, float minSliderPos, float maxSliderPos,
                          juce::Slider::SliderStyle, juce::Slider&) override;

    void drawLabel(juce::Graphics&, juce::Label&) override;

    void drawButtonBackground(juce::Graphics&, juce::Button&,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override;

    void drawButtonText(juce::Graphics&, juce::TextButton&,
                        bool shouldDrawButtonAsHighlighted,
                        bool shouldDrawButtonAsDown) override;

    void drawProgressBar(juce::Graphics&, juce::ProgressBar&,
                         int width, int height, double progress,
                         const juce::String& textToShow) override;
};

} // namespace Melodify
