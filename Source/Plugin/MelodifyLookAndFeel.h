#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "MelodifyTheme.h"

namespace Melodify
{

/**
 * @brief Custom LookAndFeel for the Melodify hardware aesthetic.
 * Supports all 11 Stitch hardware skins (dark and light finishes).
 */
class MelodifyLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    MelodifyLookAndFeel();
    ~MelodifyLookAndFeel() override = default;

    void setSkin(SkinId skin);
    SkinId getSkin() const noexcept { return currentSkin; }
    const SkinPalette& getPalette() const noexcept { return palette; }

    int getSliderThumbRadius(juce::Slider& slider) override;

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

    void drawComboBox(juce::Graphics&, int width, int height, bool isButtonDown,
                      int buttonX, int buttonY, int buttonW, int buttonH,
                      juce::ComboBox&) override;

    juce::Font getComboBoxFont(juce::ComboBox&) override;

    void drawProgressBar(juce::Graphics&, juce::ProgressBar&,
                         int width, int height, double progress,
                         const juce::String& textToShow) override;

private:
    void applyPaletteColours();

    SkinId currentSkin = SkinId::Titanium;
    SkinPalette palette;
};

} // namespace Melodify
