#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <array>

namespace Melodify
{

enum class SkinId
{
    Titanium = 0,
    Silver,
    Brass,
    Pearl,
    Gunmetal,
    Olive,
    Graphite,
    Arctic,
    Sandstone,
    Plum,
    Sunset,
    Analog,
    Count
};

struct SkinPalette
{
    SkinId id = SkinId::Titanium;
    const char* key = "titanium";
    const char* name = "Anodized Titanium";
    bool isLight = false;

    juce::Colour bg;
    juce::Colour chassisTop;
    juce::Colour chassisBottom;
    juce::Colour header;
    juce::Colour tabStrip;
    juce::Colour footer;
    juce::Colour panel;
    juce::Colour panelLow;
    juce::Colour panelHigh;
    juce::Colour well;
    juce::Colour control;
    juce::Colour hairline;
    juce::Colour hairlineSoft;

    juce::Colour text;
    juce::Colour textDim;
    juce::Colour outline;
    juce::Colour wellText;
    juce::Colour wellTextDim;

    juce::Colour accent;
    juce::Colour accentBright;
    juce::Colour onAccent;
    juce::Colour oledAccent;
    juce::Colour accentDeep;

    juce::Colour green;
    juce::Colour red;
    juce::Colour off;
};

const SkinPalette& getSkinPalette(SkinId skin) noexcept;
const std::array<SkinPalette, static_cast<size_t>(SkinId::Count)>& getAllSkinPalettes() noexcept;
SkinId skinFromKey(const juce::String& key) noexcept;
SkinId skinFromIndex(int index) noexcept;

namespace Ui
{
juce::Font displayFont(float height);
juce::Font sansFont(float height, int style = juce::Font::plain);
juce::Font monoFont(float height, int style = juce::Font::plain);
juce::Font tracked(const juce::Font& font, float kerning);

juce::String infin();
juce::String dash();
juce::String noteName(int midiNote);
juce::String formatCents(float value);

void drawText(juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area,
              juce::Justification justification, const juce::Font& font, juce::Colour colour);

void hairline(juce::Graphics& g, int x1, int x2, int y, juce::Colour colour);

void drawPanel(juce::Graphics& g, juce::Rectangle<int> r, juce::Colour fill,
               juce::Colour border, float cornerRadius = 10.0f);

void drawPanelHeader(juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title,
                     juce::Colour dotColour, const juce::String& badge, bool badgeLed,
                     const SkinPalette& palette);

void drawRow(juce::Graphics& g, juce::Rectangle<int> r, const juce::String& caption,
             const juce::String& value, const SkinPalette& palette);

void drawMeterBar(juce::Graphics& g, juce::Rectangle<int> r, float value,
                  const SkinPalette& palette);

void drawLed(juce::Graphics& g, float cx, float cy, bool on, const SkinPalette& palette,
             float radius = 4.0f, juce::Colour onColour = juce::Colour());

void drawBrandMark(juce::Graphics& g, juce::Rectangle<int> r, const SkinPalette& palette);

void drawScrew(juce::Graphics& g, float cx, float cy, const SkinPalette& palette);

void drawBrushedTexture(juce::Graphics& g, juce::Rectangle<int> bounds, const SkinPalette& palette);
} // namespace Ui

} // namespace Melodify
