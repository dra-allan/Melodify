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
    const float end = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    // Full-sweep track behind the value arc.
    juce::Path track;
    track.addCentredArc(centre.x, centre.y, radius, radius, 0.0f,
                        rotaryStartAngle, rotaryEndAngle, true);
    g.setColour(panelHigh);
    g.strokePath(track, juce::PathStrokeType(4.0f,
                  juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Value arc from start to the current position.
    juce::Path value;
    value.addCentredArc(centre.x, centre.y, radius, radius, 0.0f,
                        rotaryStartAngle, end, true);
    g.setColour(accent);
    g.strokePath(value, juce::PathStrokeType(4.0f,
                  juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Recessed knob body.
    const float bodyR = radius - 12.0f;
    juce::ColourGradient bodyGrad(juce::Colour(0xFF33363F), centre.x, centre.y - bodyR,
                                  juce::Colour(0xFF1B1D23), centre.x, centre.y + bodyR, false);
    g.setGradientFill(bodyGrad);
    g.fillEllipse(centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);
    g.setColour(outline);
    g.drawEllipse(centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.5f);

    // Pointer line.
    const float pOuter = bodyR - 3.0f;
    const float pInner = bodyR * 0.34f;
    g.setColour(accentBright);
    g.drawLine(centre.x + std::cos(end) * pInner, centre.y + std::sin(end) * pInner,
               centre.x + std::cos(end) * pOuter, centre.y + std::sin(end) * pOuter, 2.5f);

    // Centre cap.
    g.setColour(juce::Colour(0xFF2A2D34));
    g.fillEllipse(centre.x - 3.0f, centre.y - 3.0f, 6.0f, 6.0f);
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

    // Custom gate slider: draws a prominent vertical marker line across full height.
    if (slider.getName() == "gate")
    {
        const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                                   static_cast<float>(width),
                                                   static_cast<float>(height));
        const float markerX = bounds.getX() + sliderPos * bounds.getWidth();

        // Draw the marker line (wider, bright) - this IS the thumb.
        g.setColour(accentBright);
        g.fillRect(juce::Rectangle<float>(markerX - 2.0f, bounds.getY(), 4.0f, bounds.getHeight()));
        g.setColour(accentBright.withAlpha(0.3f));
        g.fillRect(juce::Rectangle<float>(markerX - 6.0f, bounds.getY(), 12.0f, bounds.getHeight()));

        return;
    }

    const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                               static_cast<float>(width),
                                               static_cast<float>(height)).reduced(4.0f);
    const float trackHeight = 6.0f;
    const bool horizontal = (style == juce::Slider::LinearHorizontal);

    const auto trackBounds = horizontal
        ? juce::Rectangle<float>(bounds.getX(), bounds.getCentreY() - trackHeight * 0.5f,
                                 bounds.getWidth(), trackHeight)
        : juce::Rectangle<float>(bounds.getCentreX() - trackHeight * 0.5f, bounds.getY(),
                                 trackHeight, bounds.getHeight());

    g.setColour(panelLow);
    g.fillRoundedRectangle(trackBounds, 3.0f);
    g.setColour(outline);
    g.drawRoundedRectangle(trackBounds, 3.0f, 1.0f);

    auto fillBounds = trackBounds;
    if (horizontal)
        fillBounds.setWidth(trackBounds.getWidth() * sliderPos);
    else
        fillBounds.setHeight(trackBounds.getHeight() * sliderPos);

    g.setColour(accent);
    g.fillRoundedRectangle(fillBounds, 3.0f);

    const float thumbSize = 16.0f;
    const auto thumbBounds = horizontal
        ? juce::Rectangle<float>(bounds.getX() + sliderPos * bounds.getWidth() - thumbSize * 0.5f,
                                 bounds.getCentreY() - thumbSize * 0.5f, thumbSize, thumbSize)
        : juce::Rectangle<float>(bounds.getCentreX() - thumbSize * 0.5f,
                                 bounds.getY() + (1.0f - sliderPos) * bounds.getHeight() - thumbSize * 0.5f,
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
