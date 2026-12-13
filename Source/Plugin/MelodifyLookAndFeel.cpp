#include "MelodifyLookAndFeel.h"

#include <cmath>

namespace Melodify
{

MelodifyLookAndFeel::MelodifyLookAndFeel()
    : palette(getSkinPalette(SkinId::Titanium))
{
    applyPaletteColours();
}

void MelodifyLookAndFeel::setSkin(SkinId skin)
{
    currentSkin = skin;
    palette = getSkinPalette(skin);
    applyPaletteColours();
}

void MelodifyLookAndFeel::applyPaletteColours()
{
    setColour(juce::ResizableWindow::backgroundColourId, palette.bg);
    setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    setColour(juce::Label::textColourId, palette.text);
    setColour(juce::Label::outlineColourId, palette.hairline);

    setColour(juce::TextButton::buttonColourId, palette.panelHigh);
    setColour(juce::TextButton::buttonOnColourId, palette.accent);
    setColour(juce::TextButton::textColourOffId, palette.text);
    setColour(juce::TextButton::textColourOnId, palette.onAccent);

    setColour(juce::Slider::backgroundColourId, palette.panel);
    setColour(juce::Slider::trackColourId, palette.panelLow);
    setColour(juce::Slider::thumbColourId, palette.accentBright);
    setColour(juce::Slider::rotarySliderFillColourId, palette.accent);
    setColour(juce::Slider::rotarySliderOutlineColourId, palette.hairline);

    setColour(juce::ProgressBar::backgroundColourId, palette.panelLow);
    setColour(juce::ProgressBar::foregroundColourId, palette.accent);

    setColour(juce::ComboBox::backgroundColourId, palette.panelHigh);
    setColour(juce::ComboBox::textColourId, palette.text);
    setColour(juce::ComboBox::outlineColourId, palette.hairline);
    setColour(juce::ComboBox::arrowColourId, palette.accentBright);

    setColour(juce::PopupMenu::backgroundColourId, palette.panelHigh);
    setColour(juce::PopupMenu::textColourId, palette.text);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, palette.accent);
    setColour(juce::PopupMenu::highlightedTextColourId, palette.onAccent);

    setColour(juce::TooltipWindow::backgroundColourId, palette.panel);
    setColour(juce::TooltipWindow::textColourId, palette.text);
}

int MelodifyLookAndFeel::getSliderThumbRadius(juce::Slider& slider)
{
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

    for (int i = 0; i <= 10; ++i)
    {
        const float p = static_cast<float>(i) / 10.0f;
        const float angle = rotaryStartAngle + p * (rotaryEndAngle - rotaryStartAngle);
        const float inner = radius + 1.0f;
        const float outer = radius + ((i % 5) == 0 ? 5.0f : 3.0f);
        g.setColour(p <= position ? palette.accent.withAlpha(0.85f)
                                  : palette.hairline.brighter(0.15f));
        g.drawLine(centre.x + std::cos(angle) * inner,
                   centre.y + std::sin(angle) * inner,
                   centre.x + std::cos(angle) * outer,
                   centre.y + std::sin(angle) * outer,
                   (i % 5) == 0 ? 1.5f : 1.0f);
    }

    juce::Path track;
    track.addCentredArc(centre.x, centre.y, radius, radius, 0.0f,
                        rotaryStartAngle, rotaryEndAngle, true);
    g.setColour(palette.well);
    g.strokePath(track, juce::PathStrokeType(4.5f,
                  juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    juce::Path value;
    value.addCentredArc(centre.x, centre.y, radius, radius, 0.0f,
                        rotaryStartAngle, end, true);
    g.setColour(palette.accent);
    g.strokePath(value, juce::PathStrokeType(4.5f,
                  juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    {
        const float ledX = centre.x + std::cos(end) * radius;
        const float ledY = centre.y + std::sin(end) * radius;
        g.setColour(palette.accent.withAlpha(0.28f));
        g.fillEllipse(ledX - 5.5f, ledY - 5.5f, 11.0f, 11.0f);
        g.setColour(palette.oledAccent);
        g.fillEllipse(ledX - 2.75f, ledY - 2.75f, 5.5f, 5.5f);
    }

    const float bodyR = juce::jmax(8.0f, radius - 13.0f);
    // Recessed outer well shadow
    g.setColour(juce::Colours::black.withAlpha(0.32f));
    g.fillEllipse(centre.x - bodyR - 1.5f, centre.y - bodyR - 1.0f, (bodyR + 1.5f) * 2.0f, (bodyR + 1.5f) * 2.0f);

    // Machined metallic knob body derived from active palette
    const auto knobTop = palette.isLight ? palette.panelHigh.darker(0.18f) : palette.panelHigh.brighter(0.14f);
    const auto knobBot = palette.isLight ? palette.panelLow.darker(0.35f) : palette.panelLow.darker(0.28f);
    juce::ColourGradient bodyGrad(knobTop, centre.x, centre.y - bodyR,
                                  knobBot, centre.x, centre.y + bodyR, false);
    g.setGradientFill(bodyGrad);
    g.fillEllipse(centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);
    g.setColour(palette.hairline.brighter(0.20f));
    g.drawEllipse(centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.2f);

    // Knurled perimeter ticks on physical knob skirt
    g.setColour(palette.text.withAlpha(0.14f));
    for (int k = 0; k < 24; ++k)
    {
        const float ka = static_cast<float>(k) * juce::MathConstants<float>::twoPi / 24.0f;
        g.drawLine(centre.x + std::cos(ka) * (bodyR - 2.2f),
                   centre.y + std::sin(ka) * (bodyR - 2.2f),
                   centre.x + std::cos(ka) * (bodyR - 0.3f),
                   centre.y + std::sin(ka) * (bodyR - 0.3f), 0.9f);
    }

    const float pointerOuter = bodyR - 3.0f;
    const float pointerInner = bodyR * 0.32f;
    g.setColour(palette.oledAccent);
    g.drawLine(centre.x + std::cos(end) * pointerInner,
               centre.y + std::sin(end) * pointerInner,
               centre.x + std::cos(end) * pointerOuter,
               centre.y + std::sin(end) * pointerOuter, 2.8f);

    g.setColour(palette.well);
    g.fillEllipse(centre.x - 4.0f, centre.y - 4.0f, 8.0f, 8.0f);
    g.setColour(palette.hairline.brighter(0.25f));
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

    if (slider.getName() == "gate")
    {
        const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                                   static_cast<float>(width),
                                                   static_cast<float>(height));
        const float markerX = bounds.getX() + proportion * bounds.getWidth();
        const float barCentreY = bounds.getY() + 26.0f;

        g.setColour(palette.oledAccent.withAlpha(0.22f));
        g.fillRoundedRectangle(markerX - 5.0f, barCentreY - 10.0f, 10.0f, 20.0f, 4.0f);

        g.setColour(palette.oledAccent);
        g.fillRoundedRectangle(markerX - 1.25f, barCentreY - 10.0f, 2.5f, 20.0f, 1.25f);
        g.fillRoundedRectangle(markerX - 3.5f, barCentreY - 10.0f, 7.0f, 4.0f, 2.0f);
        return;
    }

    const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                               static_cast<float>(width),
                                               static_cast<float>(height)).reduced(2.0f);
    const float trackThickness = 5.0f;
    const float thumbW = 12.0f;
    const float thumbH = 18.0f;
    const bool horizontal = (style == juce::Slider::LinearHorizontal);

    const auto trackBounds = horizontal
        ? juce::Rectangle<float>(bounds.getX() + thumbW * 0.5f,
                                 bounds.getCentreY() - trackThickness * 0.5f,
                                 juce::jmax(0.0f, bounds.getWidth() - thumbW), trackThickness)
        : juce::Rectangle<float>(bounds.getCentreX() - trackThickness * 0.5f,
                                 bounds.getY() + thumbW * 0.5f, trackThickness,
                                 juce::jmax(0.0f, bounds.getHeight() - thumbW));

    // Recessed anodized track slot
    g.setColour(palette.well);
    g.fillRoundedRectangle(trackBounds, 2.5f);
    g.setColour(juce::Colours::white.withAlpha(palette.isLight ? 0.35f : 0.08f));
    g.drawLine(trackBounds.getX() + 2.0f, trackBounds.getBottom() + 0.5f,
               trackBounds.getRight() - 2.0f, trackBounds.getBottom() + 0.5f, 1.0f);
    g.setColour(palette.hairline);
    g.drawRoundedRectangle(trackBounds, 2.5f, 1.0f);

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
        g.setColour(palette.accent);
        g.fillRoundedRectangle(fillBounds.reduced(0.5f), 2.0f);
    }

    // Machined metallic fader cap (Stitch hardware look)
    const auto thumbBounds = horizontal
        ? juce::Rectangle<float>(trackBounds.getX() + proportion * trackBounds.getWidth() - thumbW * 0.5f,
                                 bounds.getCentreY() - thumbH * 0.5f, thumbW, thumbH)
        : juce::Rectangle<float>(bounds.getCentreX() - thumbH * 0.5f,
                                 trackBounds.getBottom() - proportion * trackBounds.getHeight() - thumbW * 0.5f,
                                 thumbH, thumbW);

    const auto capTop = palette.isLight ? palette.panelHigh : palette.panelHigh.brighter(0.35f);
    const auto capMid = palette.isLight ? palette.panel : palette.panelHigh;
    const auto capBot = palette.isLight ? palette.panelLow.darker(0.22f) : palette.panelLow.darker(0.25f);
    juce::ColourGradient capGrad(capTop, thumbBounds.getX(), thumbBounds.getY(),
                                 capBot, thumbBounds.getX(), thumbBounds.getBottom(), false);
    capGrad.addColour(0.48, capMid);
    capGrad.addColour(0.52, capBot.brighter(0.08f));
    g.setGradientFill(capGrad);
    g.fillRoundedRectangle(thumbBounds, 3.0f);

    g.setColour(palette.hairline);
    g.drawRoundedRectangle(thumbBounds, 3.0f, 1.2f);
    g.setColour(juce::Colours::white.withAlpha(0.32f));
    g.drawLine(thumbBounds.getX() + 2.0f, thumbBounds.getY() + 1.2f,
               thumbBounds.getRight() - 2.0f, thumbBounds.getY() + 1.2f, 1.0f);

    // Center indicator line on fader cap
    g.setColour(palette.accentBright);
    if (horizontal)
        g.drawLine(thumbBounds.getCentreX(), thumbBounds.getY() + 3.0f,
                   thumbBounds.getCentreX(), thumbBounds.getBottom() - 3.0f, 1.6f);
    else
        g.drawLine(thumbBounds.getX() + 3.0f, thumbBounds.getCentreY(),
                   thumbBounds.getRight() - 3.0f, thumbBounds.getCentreY(), 1.6f);
}

void MelodifyLookAndFeel::drawLabel(juce::Graphics& g, juce::Label& label)
{
    const auto col = label.isColourSpecified(juce::Label::textColourId)
        ? label.findColour(juce::Label::textColourId)
        : palette.text;
    g.setColour(col);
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

    auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
    const bool active = button.getToggleState();

    juce::Colour base = active ? palette.accent : palette.panelHigh;
    if (!button.isEnabled())
        base = palette.panelLow;
    else if (shouldDrawButtonAsDown)
        base = base.darker(0.18f);
    else if (shouldDrawButtonAsHighlighted)
        base = base.brighter(0.08f);

    g.setColour(base);
    g.fillRoundedRectangle(bounds, 6.0f);

    g.setColour(active ? palette.accentBright : palette.hairline);
    g.drawRoundedRectangle(bounds, 6.0f, 1.0f);
}

void MelodifyLookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& button,
                                         bool shouldDrawButtonAsHighlighted,
                                         bool shouldDrawButtonAsDown)
{
    juce::ignoreUnused(shouldDrawButtonAsHighlighted, shouldDrawButtonAsDown);

    auto bounds = button.getLocalBounds().toFloat().reduced(4.0f, 2.0f);
    juce::Colour col = button.getToggleState() ? palette.onAccent : palette.text;
    if (!button.isEnabled())
        col = palette.outline;

    g.setColour(col);
    g.setFont(Ui::sansFont(11.5f, juce::Font::bold));
    g.drawFittedText(button.getButtonText(), bounds.toNearestInt(),
                     juce::Justification::centred, 1);
}

void MelodifyLookAndFeel::drawComboBox(juce::Graphics& g, int width, int height, bool isButtonDown,
                                       int buttonX, int buttonY, int buttonW, int buttonH,
                                       juce::ComboBox& box)
{
    juce::ignoreUnused(isButtonDown, buttonX, buttonY, buttonW, buttonH);
    const auto bounds = juce::Rectangle<float>(0.0f, 0.0f,
                                               static_cast<float>(width),
                                               static_cast<float>(height)).reduced(0.5f);

    g.setColour(palette.panelHigh);
    g.fillRoundedRectangle(bounds, 6.0f);
    g.setColour(box.hasKeyboardFocus(true) ? palette.accent : palette.hairline);
    g.drawRoundedRectangle(bounds, 6.0f, 1.0f);

    const float cx = static_cast<float>(width) - 12.0f;
    const float cy = static_cast<float>(height) * 0.5f;
    juce::Path arrow;
    arrow.addTriangle(cx - 3.5f, cy - 2.0f, cx + 3.5f, cy - 2.0f, cx, cy + 2.5f);
    g.setColour(palette.textDim);
    g.fillPath(arrow);
}

juce::Font MelodifyLookAndFeel::getComboBoxFont(juce::ComboBox&)
{
    return Ui::sansFont(11.5f, juce::Font::plain);
}

void MelodifyLookAndFeel::drawProgressBar(juce::Graphics& g, juce::ProgressBar& progressBar,
                                          int width, int height, double progress,
                                          const juce::String& textToShow)
{
    juce::ignoreUnused(progressBar, textToShow);

    auto bounds = juce::Rectangle<float>(0.0f, 0.0f,
                                         static_cast<float>(width),
                                         static_cast<float>(height)).reduced(2.0f);

    g.setColour(palette.well);
    g.fillRoundedRectangle(bounds, 3.0f);
    g.setColour(palette.hairline);
    g.drawRoundedRectangle(bounds, 3.0f, 1.0f);

    if (progress > 0.0)
    {
        auto fillBounds = bounds.withWidth(static_cast<float>(bounds.getWidth() * juce::jlimit(0.0, 1.0, progress)));
        g.setColour(palette.accent);
        g.fillRoundedRectangle(fillBounds, 3.0f);
    }
}

} // namespace Melodify
