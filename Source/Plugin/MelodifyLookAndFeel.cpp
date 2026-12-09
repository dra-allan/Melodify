#include "MelodifyLookAndFeel.h"

namespace Melodify
{

MelodifyLookAndFeel::MelodifyLookAndFeel()
{
    setColour(juce::ResizableWindow::backgroundColourId, background);
    setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    setColour(juce::Label::textColourId, text);
    setColour(juce::Label::outlineColourId, outline);
    setColour(juce::TextButton::buttonColourId, panel);
    setColour(juce::TextButton::textColourOffId, text);
    setColour(juce::TextButton::textColourOnId, onAccent);
    setColour(juce::Slider::backgroundColourId, panel);
    setColour(juce::Slider::trackColourId, panelLow);
    setColour(juce::Slider::thumbColourId, accent);
    setColour(juce::Slider::rotarySliderFillColourId, accent);
    setColour(juce::Slider::rotarySliderOutlineColourId, outline);
    setColour(juce::ProgressBar::backgroundColourId, panelLow);
    setColour(juce::ProgressBar::foregroundColourId, accent);
    setColour(juce::ComboBox::backgroundColourId, panel);
    setColour(juce::ComboBox::textColourId, text);
    setColour(juce::ComboBox::outlineColourId, outline);
    setColour(juce::ComboBox::arrowColourId, accent);
    setColour(juce::PopupMenu::backgroundColourId, panel);
    setColour(juce::PopupMenu::textColourId, text);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, panelHigh);
    setColour(juce::PopupMenu::highlightedTextColourId, onAccent);
    setColour(juce::TooltipWindow::backgroundColourId, panel);
    setColour(juce::TooltipWindow::textColourId, text);
}

int MelodifyLookAndFeel::getSliderThumbRadius(juce::Slider& slider)
{
    // The gate marker is drawn against the full-width meter, so its value range
    // must also use the full width instead of reserving space for a circular thumb.
    if (slider.getName() == "gate")
        return 0;

    return LookAndFeel_V4::getSliderThumbRadius(slider);
}

void MelodifyLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                           float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                                           juce::Slider& slider)
{
    juce::ignoreUnused(slider);

    const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                               static_cast<float>(width),
                                               static_cast<float>(height)).reduced(6.0f);
    const auto centre = bounds.getCentre();
    const float radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float position = juce::jlimit(0.0f, 1.0f, sliderPos);
    const float end = rotaryStartAngle + position * (rotaryEndAngle - rotaryStartAngle);

    // Fine scale marks make the small 0.10-0.20 control easier to read.
    for (int i = 0; i <= 10; ++i)
    {
        const float p = static_cast<float>(i) / 10.0f;
        const float angle = rotaryStartAngle + p * (rotaryEndAngle - rotaryStartAngle);
        const float inner = radius + 1.0f;
        const float outer = radius + ((i % 5) == 0 ? 5.0f : 3.0f);
        g.setColour(p <= position ? accent.withAlpha(0.8f) : panelHigh.brighter(0.12f));
        g.drawLine(centre.x + std::cos(angle) * inner,
                   centre.y + std::sin(angle) * inner,
                   centre.x + std::cos(angle) * outer,
                   centre.y + std::sin(angle) * outer,
                   (i % 5) == 0 ? 1.5f : 1.0f);
    }

    // Recessed sweep track and live value arc.
    juce::Path track;
    track.addCentredArc(centre.x, centre.y, radius, radius, 0.0f,
                        rotaryStartAngle, rotaryEndAngle, true);
    g.setColour(panelHigh);
    g.strokePath(track, juce::PathStrokeType(4.5f,
                  juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    juce::Path value;
    value.addCentredArc(centre.x, centre.y, radius, radius, 0.0f,
                        rotaryStartAngle, end, true);
    g.setColour(accent);
    g.strokePath(value, juce::PathStrokeType(4.5f,
                  juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // LED at the arc tip, sharing the same angle as the knob pointer below so
    // the indicator and the lit arc always move together in lockstep.
    {
        const float ledX = centre.x + std::cos(end) * radius;
        const float ledY = centre.y + std::sin(end) * radius;
        g.setColour(accent.withAlpha(0.28f));
        g.fillEllipse(ledX - 5.5f, ledY - 5.5f, 11.0f, 11.0f);
        g.setColour(accentBright);
        g.fillEllipse(ledX - 2.75f, ledY - 2.75f, 5.5f, 5.5f);
    }

    // Machined knob body with a subtle top-to-bottom highlight.
    const float bodyR = juce::jmax(8.0f, radius - 13.0f);
    juce::ColourGradient bodyGrad(juce::Colour(0xFF383B45), centre.x, centre.y - bodyR,
                                  juce::Colour(0xFF191B21), centre.x, centre.y + bodyR, false);
    g.setGradientFill(bodyGrad);
    g.fillEllipse(centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);
    g.setColour(juce::Colour(0xFF555A66).withAlpha(0.72f));
    g.drawEllipse(centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.2f);

    // Pointer has a rounded end and remains visible against the recessed body.
    const float pointerOuter = bodyR - 3.0f;
    const float pointerInner = bodyR * 0.32f;
    g.setColour(accentBright);
    g.drawLine(centre.x + std::cos(end) * pointerInner,
               centre.y + std::sin(end) * pointerInner,
               centre.x + std::cos(end) * pointerOuter,
               centre.y + std::sin(end) * pointerOuter, 2.8f);

    // Centre cap and highlight complete the hardware-style control.
    g.setColour(juce::Colour(0xFF24272F));
    g.fillEllipse(centre.x - 4.0f, centre.y - 4.0f, 8.0f, 8.0f);
    g.setColour(juce::Colour(0xFF777D89).withAlpha(0.7f));
    g.drawEllipse(centre.x - 4.0f, centre.y - 4.0f, 8.0f, 8.0f, 0.8f);
}

void MelodifyLookAndFeel::drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                                           float sliderPos, float minSliderPos, float maxSliderPos,
                                           const juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (style != juce::Slider::LinearHorizontal && style != juce::Slider::LinearVertical)
    {
        LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, sliderPos,
                                         minSliderPos, maxSliderPos, style, slider);
        return;
    }

    juce::ignoreUnused(sliderPos, minSliderPos, maxSliderPos);

    const float proportion = juce::jlimit(0.0f, 1.0f,
        static_cast<float>(slider.valueToProportionOfLength(slider.getValue())));

    // Gate hit target covers the full meter, but the visible handle is compact
    // and aligned with the 8 px confidence fill at y + 22 in the editor.
    if (slider.getName() == "gate")
    {
        const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                                   static_cast<float>(width),
                                                   static_cast<float>(height));
        const float markerX = bounds.getX() + proportion * bounds.getWidth();
        const float barCentreY = bounds.getY() + 26.0f;

        g.setColour(accent.withAlpha(0.18f));
        g.fillRoundedRectangle(markerX - 5.0f, barCentreY - 10.0f, 10.0f, 20.0f, 4.0f);

        g.setColour(accentBright);
        g.fillRoundedRectangle(markerX - 1.25f, barCentreY - 10.0f, 2.5f, 20.0f, 1.25f);
        g.fillRoundedRectangle(markerX - 3.5f, barCentreY - 10.0f, 7.0f, 4.0f, 2.0f);
        return;
    }

    const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                               static_cast<float>(width),
                                               static_cast<float>(height)).reduced(4.0f);
    const float trackHeight = 6.0f;
    const float thumbSize = 16.0f;
    const float thumbRadius = thumbSize * 0.5f;
    const bool horizontal = (style == juce::Slider::LinearHorizontal);

    // Reserve thumb travel at both ends. JUCE's sliderPos argument is a pixel
    // coordinate, not a 0..1 fraction; use the slider's actual value proportion
    // to keep the track, fill and thumb in the same coordinate system.
    const auto trackBounds = horizontal
        ? juce::Rectangle<float>(bounds.getX() + thumbRadius,
                                 bounds.getCentreY() - trackHeight * 0.5f,
                                 juce::jmax(0.0f, bounds.getWidth() - thumbSize), trackHeight)
        : juce::Rectangle<float>(bounds.getCentreX() - trackHeight * 0.5f,
                                 bounds.getY() + thumbRadius, trackHeight,
                                 juce::jmax(0.0f, bounds.getHeight() - thumbSize));

    g.setColour(panelLow);
    g.fillRoundedRectangle(trackBounds, 3.0f);
    g.setColour(outline);
    g.drawRoundedRectangle(trackBounds, 3.0f, 1.0f);

    auto fillBounds = trackBounds;
    if (horizontal)
        fillBounds.setWidth(trackBounds.getWidth() * proportion);
    else
    {
        const float fillHeight = trackBounds.getHeight() * proportion;
        fillBounds.setY(trackBounds.getBottom() - fillHeight);
        fillBounds.setHeight(fillHeight);
    }

    if (fillBounds.getWidth() > 0.0f && fillBounds.getHeight() > 0.0f)
    {
        g.setColour(accent);
        g.fillRoundedRectangle(fillBounds, 3.0f);
    }

    const auto thumbBounds = horizontal
        ? juce::Rectangle<float>(trackBounds.getX() + proportion * trackBounds.getWidth() - thumbRadius,
                                 bounds.getCentreY() - thumbRadius, thumbSize, thumbSize)
        : juce::Rectangle<float>(bounds.getCentreX() - thumbRadius,
                                 trackBounds.getBottom() - proportion * trackBounds.getHeight() - thumbRadius,
                                 thumbSize, thumbSize);

    g.setColour(accentBright);
    g.fillEllipse(thumbBounds);
    g.setColour(outline);
    g.drawEllipse(thumbBounds, 1.5f);
}

void MelodifyLookAndFeel::drawLabel(juce::Graphics& g, juce::Label& label)
{
    g.setColour(label.findColour(juce::Label::textColourId));
    g.setFont(label.getFont());
    g.drawFittedText(label.getText(), label.getLocalBounds(), label.getJustificationType(),
                     juce::jmax(1, static_cast<int>(label.getHeight() / label.getFont().getHeight())));
}

void MelodifyLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button,
                                               const juce::Colour& backgroundColour,
                                               bool shouldDrawButtonAsHighlighted,
                                               bool shouldDrawButtonAsDown)
{
    juce::ignoreUnused(backgroundColour);

    auto bounds = button.getLocalBounds().toFloat().reduced(1.0f);

    juce::Colour base = button.getToggleState() ? accent : panel;
    if (shouldDrawButtonAsDown)
        base = base.darker(0.2f);
    else if (shouldDrawButtonAsHighlighted)
        base = base.brighter(0.1f);

    g.setColour(base);
    g.fillRoundedRectangle(bounds, 6.0f);

    g.setColour(outline);
    g.drawRoundedRectangle(bounds, 6.0f, 1.0f);

    if (shouldDrawButtonAsHighlighted && !shouldDrawButtonAsDown)
    {
        g.setColour(juce::Colours::white.withAlpha(0.1f));
        g.fillRoundedRectangle(bounds.reduced(1.0f), 5.0f);
    }
}

void MelodifyLookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& button,
                                         bool shouldDrawButtonAsHighlighted,
                                         bool shouldDrawButtonAsDown)
{
    juce::ignoreUnused(shouldDrawButtonAsHighlighted, shouldDrawButtonAsDown);

    auto bounds = button.getLocalBounds().toFloat().reduced(2.0f);
    g.setColour(button.getToggleState() ? onAccent : text);
    g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    g.drawFittedText(button.getButtonText(), bounds.toNearestInt(),
                     juce::Justification::centred, 1);
}

void MelodifyLookAndFeel::drawProgressBar(juce::Graphics& g, juce::ProgressBar& progressBar,
                                          int width, int height, double progress,
                                          const juce::String& textToShow)
{
    juce::ignoreUnused(progressBar, textToShow);

    auto bounds = juce::Rectangle<float>(0.0f, 0.0f,
                                         static_cast<float>(width),
                                         static_cast<float>(height)).reduced(2.0f);

    g.setColour(panelLow);
    g.fillRoundedRectangle(bounds, 3.0f);
    g.setColour(outline);
    g.drawRoundedRectangle(bounds, 3.0f, 1.0f);

    if (progress > 0.0)
    {
        auto fillBounds = bounds.withWidth(static_cast<float>(bounds.getWidth() * progress));
        g.setColour(accent);
        g.fillRoundedRectangle(fillBounds, 3.0f);
    }
}

} // namespace Melodify
