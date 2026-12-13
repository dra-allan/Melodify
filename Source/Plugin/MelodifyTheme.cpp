#include "MelodifyTheme.h"

namespace Melodify
{

namespace
{
SkinPalette makeDarkSkin(SkinId id, const char* key, const char* name,
                         juce::uint32 chassisTop, juce::uint32 chassisBottom,
                         juce::uint32 panel, juce::uint32 panelLow, juce::uint32 panelHigh,
                         juce::uint32 well, juce::uint32 border,
                         juce::uint32 text, juce::uint32 textMuted,
                         juce::uint32 accent, juce::uint32 accentBright,
                         juce::uint32 onAccent, juce::uint32 oledAccent)
{
    SkinPalette p;
    p.id = id;
    p.key = key;
    p.name = name;
    p.isLight = false;

    p.bg            = juce::Colour(0xFF0E0F12);
    p.chassisTop    = juce::Colour(chassisTop);
    p.chassisBottom = juce::Colour(chassisBottom);
    p.header        = juce::Colour(panel);
    p.tabStrip      = juce::Colour(panelLow).darker(0.12f);
    p.footer        = juce::Colour(panel).darker(0.15f);
    p.panel         = juce::Colour(panelLow);
    p.panelLow      = juce::Colour(panelLow);
    p.panelHigh     = juce::Colour(panelHigh);
    p.well          = juce::Colour(well);
    p.control       = juce::Colour(panelHigh);
    p.hairline      = juce::Colour(border);
    p.hairlineSoft  = juce::Colour(border).withAlpha(0.65f);

    p.text          = juce::Colour(text);
    p.textDim       = juce::Colour(textMuted);
    p.outline       = juce::Colour(textMuted).withAlpha(0.78f);
    p.wellText      = juce::Colour(0xFFEAECEF);
    p.wellTextDim   = juce::Colour(0xFFB9BFC9);

    p.accent        = juce::Colour(accent);
    p.accentBright  = juce::Colour(accentBright);
    p.onAccent      = juce::Colour(onAccent);
    p.oledAccent    = juce::Colour(oledAccent);
    p.accentDeep    = juce::Colour(accent).darker(0.38f);

    p.green         = juce::Colour(0xFF22C55E);
    p.red           = juce::Colour(0xFFEF4444);
    p.off           = juce::Colour(0xFF4A4E57);
    return p;
}

SkinPalette makeLightSkin(SkinId id, const char* key, const char* name,
                          juce::uint32 chassisTop, juce::uint32 chassisBottom,
                          juce::uint32 panel, juce::uint32 panelLow, juce::uint32 panelHigh,
                          juce::uint32 well, juce::uint32 border,
                          juce::uint32 text, juce::uint32 textMuted,
                          juce::uint32 accent, juce::uint32 accentBright,
                          juce::uint32 onAccent, juce::uint32 oledAccent)
{
    SkinPalette p = makeDarkSkin(id, key, name,
                                 chassisTop, chassisBottom,
                                 panel, panelLow, panelHigh,
                                 well, border,
                                 text, textMuted,
                                 accent, accentBright,
                                 onAccent, oledAccent);
    p.isLight = true;
    p.tabStrip     = juce::Colour(panelLow);
    p.footer       = juce::Colour(panel);
    p.panel        = juce::Colour(panel);
    p.outline      = juce::Colour(textMuted);
    p.hairlineSoft = juce::Colour(border).withAlpha(0.7f);
    p.off          = juce::Colour(0xFF8C93A0);
    return p;
}

const std::array<SkinPalette, static_cast<size_t>(SkinId::Count)>& buildPalettes()
{
    static const std::array<SkinPalette, static_cast<size_t>(SkinId::Count)> palettes = {
        makeDarkSkin(SkinId::Titanium, "titanium", "Anodized Titanium",
                     0xFF2A2C32, 0xFF1D1F24, 0xFF24262B, 0xFF1D1E23, 0xFF2E3138,
                     0xFF111216, 0xFF3E424D, 0xFFEAECEF, 0xFFB9BFC9,
                     0xFFA78BFA, 0xFFCEBDFF, 0xFF381385, 0xFFCEBDFF),

        makeLightSkin(SkinId::Silver, "silver", "Brushed Silver",
                      0xFFD0D5DE, 0xFF8C93A0, 0xFFD7DCE4, 0xFFC6CCD6, 0xFFE7EBF2,
                      0xFF161920, 0xFF9AA2B0, 0xFF15181E, 0xFF454D5C,
                      0xFF0284C7, 0xFF0369A1, 0xFFFFFFFF, 0xFF38BDF8),

        makeDarkSkin(SkinId::Brass, "brass", "Warm Brass",
                     0xFF6E5B3A, 0xFF3B301E, 0xFF2B2317, 0xFF211B11, 0xFF382E1E,
                     0xFF14100A, 0xFF5E4D34, 0xFFF7F0E4, 0xFFCBBDAA,
                     0xFFF59E0B, 0xFFFBBF24, 0xFF291800, 0xFFFBBF24),

        makeLightSkin(SkinId::Pearl, "pearl", "Studio Pearl",
                      0xFFF4F6F9, 0xFFC5CBD6, 0xFFECEEF2, 0xFFDFE3EA, 0xFFF7F8FA,
                      0xFF16151C, 0xFFB6BDC9, 0xFF16181D, 0xFF4B5260,
                      0xFF7C3AED, 0xFF6D28D9, 0xFFFFFFFF, 0xFFA78BFA),

        makeDarkSkin(SkinId::Gunmetal, "gunmetal", "Gunmetal Steel",
                     0xFF39485C, 0xFF1B232E, 0xFF1E2733, 0xFF171E28, 0xFF283444,
                     0xFF0E131A, 0xFF405269, 0xFFEAF2FA, 0xFFB0C0D4,
                     0xFF0EA5E9, 0xFF38BDF8, 0xFF082F49, 0xFF38BDF8),

        makeDarkSkin(SkinId::Olive, "olive", "Military Olive",
                     0xFF424733, 0xFF21241A, 0xFF23261B, 0xFF1B1D14, 0xFF2E3223,
                     0xFF11130D, 0xFF4B523B, 0xFFF0F4E8, 0xFFBCC4AC,
                     0xFF84CC16, 0xFFA3E635, 0xFF1A2E05, 0xFFA3E635),

        makeDarkSkin(SkinId::Graphite, "graphite", "Carbon Graphite",
                     0xFF34363C, 0xFF18191C, 0xFF1F2024, 0xFF17181B, 0xFF2A2C31,
                     0xFF0F1012, 0xFF44474F, 0xFFF2F3F5, 0xFFB6BAC2,
                     0xFFEAB308, 0xFFFACC15, 0xFF271F00, 0xFFFACC15),

        makeLightSkin(SkinId::Arctic, "arctic", "Arctic Frost",
                      0xFFDCE8F0, 0xFF99B0C0, 0xFFD8E4EC, 0xFFC6D5DF, 0xFFE8F0F5,
                      0xFF101920, 0xFF96AAB8, 0xFF101A21, 0xFF3F5261,
                      0xFF0891B2, 0xFF0E7490, 0xFFFFFFFF, 0xFF22D3EE),

        makeLightSkin(SkinId::Sandstone, "sandstone", "Desert Sandstone",
                      0xFFE2D8C9, 0xFFA69783, 0xFFDFD5C7, 0xFFCFC3B2, 0xFFECE4D8,
                      0xFF1A1510, 0xFFA69885, 0xFF1E1812, 0xFF544739,
                      0xFFC2410C, 0xFF9A3412, 0xFFFFFFFF, 0xFFFB923C),

        makeDarkSkin(SkinId::Plum, "plum", "Deep Plum",
                     0xFF493159, 0xFF211629, 0xFF25192D, 0xFF1C1322, 0xFF33223E,
                     0xFF110B15, 0xFF553B66, 0xFFF7EEFC, 0xFFCAB6D6,
                     0xFFD946EF, 0xFFE879F9, 0xFFFFFFFF, 0xFFE879F9),

        makeDarkSkin(SkinId::Sunset, "sunset", "Sunset Amber",
                     0xFF4D362B, 0xFF241914, 0xFF291E19, 0xFF1F1612, 0xFF382821,
                     0xFF130D0B, 0xFF5E4337, 0xFFFCF2ED, 0xFFD4BEB4,
                     0xFFF97316, 0xFFFB923C, 0xFFFFFFFF, 0xFFFB923C),

        makeDarkSkin(SkinId::Analog, "analog", "Vintage Analog",
                     0xFF4A3525, 0xFF21160E, 0xFF2D2118, 0xFF221811, 0xFF3C2C20,
                     0xFF1B130B, 0xFF6B5039, 0xFFF7EAD7, 0xFFD4BE9E,
                     0xFFD97706, 0xFFF59E0B, 0xFF1F1202, 0xFFFBBF24)
    };
    return palettes;
}
} // namespace

const std::array<SkinPalette, static_cast<size_t>(SkinId::Count)>& getAllSkinPalettes() noexcept
{
    return buildPalettes();
}

const SkinPalette& getSkinPalette(SkinId skin) noexcept
{
    const auto idx = static_cast<size_t>(skin);
    const auto& all = buildPalettes();
    return all[idx < all.size() ? idx : 0];
}

SkinId skinFromKey(const juce::String& key) noexcept
{
    const auto& all = buildPalettes();
    for (const auto& palette : all)
    {
        if (key.equalsIgnoreCase(palette.key))
            return palette.id;
    }
    return SkinId::Titanium;
}

SkinId skinFromIndex(int index) noexcept
{
    if (index < 0 || index >= static_cast<int>(SkinId::Count))
        return SkinId::Titanium;
    return static_cast<SkinId>(index);
}

namespace Ui
{

juce::Font displayFont(float height)
{
    return juce::Font(juce::FontOptions("Avenir Next", height, juce::Font::bold));
}

juce::Font sansFont(float height, int style)
{
    return juce::Font(juce::FontOptions("Helvetica Neue", height, style));
}

juce::Font monoFont(float height, int style)
{
    return juce::Font(juce::FontOptions("Menlo", height, style));
}

juce::Font tracked(const juce::Font& font, float kerning)
{
    return font.withExtraKerningFactor(kerning);
}

juce::String infin() { return juce::String::fromUTF8("\xe2\x88\x9e"); }
juce::String dash()  { return juce::String::fromUTF8("\xe2\x80\x94"); }

juce::String noteName(int midiNote)
{
    static const char* names[] = {"C", "C#", "D", "D#", "E", "F",
                                  "F#", "G", "G#", "A", "A#", "B"};
    if (midiNote < 0 || midiNote > 127)
        return dash();
    return juce::String(names[midiNote % 12]) + juce::String(midiNote / 12 - 1);
}

juce::String formatCents(float value)
{
    const auto prefix = value >= 0.0f ? juce::String("+") : juce::String();
    return prefix + juce::String(value, 1) + " ct";
}

void drawText(juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area,
              juce::Justification justification, const juce::Font& font, juce::Colour colour)
{
    g.setFont(font);
    g.setColour(colour);
    g.drawText(text, area, justification, false);
}

void hairline(juce::Graphics& g, int x1, int x2, int y, juce::Colour colour)
{
    g.setColour(colour);
    g.drawLine(static_cast<float>(x1), static_cast<float>(y),
               static_cast<float>(x2), static_cast<float>(y), 1.0f);
}

void drawBrushedTexture(juce::Graphics& g, juce::Rectangle<int> bounds, const SkinPalette& palette)
{
    static juce::Image grainTile;
    if (grainTile.isNull())
    {
        constexpr int tw = 128;
        constexpr int th = 128;
        grainTile = juce::Image(juce::Image::ARGB, tw, th, true);
        juce::uint32 seed = 0x9E3779B9u;
        auto nextRand = [&]() -> float
        {
            seed = seed * 1664525u + 1013904223u;
            return static_cast<float>((seed >> 16) & 0xFFu) / 255.0f;
        };

        for (int y = 0; y < th; ++y)
        {
            // Horizontal brushed metal streak + fine micro-grain
            const float rowBias = (nextRand() - 0.5f) * 0.7f;
            for (int x = 0; x < tw; ++x)
            {
                const float micro = (nextRand() - 0.5f) * 0.35f;
                const float v = std::clamp(0.5f + rowBias + micro, 0.0f, 1.0f);
                const juce::uint8 lum = static_cast<juce::uint8>(v * 255.0f);
                const juce::uint8 alpha = static_cast<juce::uint8>(std::abs(v - 0.5f) * 44.0f);
                grainTile.setPixelAt(x, y, juce::Colour::fromRGBA(lum, lum, lum, alpha));
            }
        }
    }

    juce::Graphics::ScopedSaveState state(g);
    g.reduceClipRegion(bounds);
    g.setOpacity(palette.isLight ? 0.35f : 0.28f);
    for (int y = bounds.getY(); y < bounds.getBottom(); y += grainTile.getHeight())
        for (int x = bounds.getX(); x < bounds.getRight(); x += grainTile.getWidth())
            g.drawImageAt(grainTile, x, y);
}

void drawPanel(juce::Graphics& g, juce::Rectangle<int> r, juce::Colour fill,
               juce::Colour border, float cornerRadius)
{
    const auto rf = r.toFloat();
    // Subtle recessed outer shadow
    g.setColour(juce::Colours::black.withAlpha(0.18f));
    g.fillRoundedRectangle(rf.translated(0.0f, 1.5f), cornerRadius);

    // Subtle vertical anodized gradient on panel surface
    juce::ColourGradient grad(fill.brighter(0.04f), rf.getX(), rf.getY(),
                              fill.darker(0.05f), rf.getX(), rf.getBottom(), false);
    g.setGradientFill(grad);
    g.fillRoundedRectangle(rf, cornerRadius);

    // Crisp outer border
    g.setColour(border);
    g.drawRoundedRectangle(rf, cornerRadius, 1.0f);

    // Machined top specular bevel & bottom inner shadow
    g.setColour(juce::Colours::white.withAlpha(0.08f));
    g.drawLine(rf.getX() + cornerRadius, rf.getY() + 1.0f,
               rf.getRight() - cornerRadius, rf.getY() + 1.0f, 1.0f);
    g.setColour(juce::Colours::black.withAlpha(0.16f));
    g.drawLine(rf.getX() + cornerRadius, rf.getBottom() - 1.0f,
               rf.getRight() - cornerRadius, rf.getBottom() - 1.0f, 1.0f);
}

void drawPanelHeader(juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title,
                     juce::Colour dotColour, const juce::String& badge, bool badgeLed,
                     const SkinPalette& palette)
{
    const float cy = static_cast<float>(r.getY() + 7);
    g.setColour(dotColour);
    g.fillEllipse(static_cast<float>(r.getX()), cy - 3.0f, 6.0f, 6.0f);

    drawText(g, title, {r.getX() + 12, r.getY(), r.getWidth() - 12, 18},
             juce::Justification::centredLeft, sansFont(13.5f, juce::Font::bold), palette.text);

    auto badgeArea = juce::Rectangle<int>(r.getRight() - 90, r.getY(), 90, 18);
    if (badge.isNotEmpty())
        drawText(g, badge, badgeArea, juce::Justification::centredRight,
                 tracked(monoFont(8.5f), 0.12f), palette.outline);

    if (badgeLed)
    {
        const float lx = static_cast<float>(r.getRight() - 66);
        g.setColour(palette.green.withAlpha(0.16f));
        g.fillEllipse(lx - 6.0f, cy - 6.0f, 12.0f, 12.0f);
        g.setColour(palette.green);
        g.fillEllipse(lx - 2.5f, cy - 2.5f, 5.0f, 5.0f);
    }
}

void drawRow(juce::Graphics& g, juce::Rectangle<int> r, const juce::String& caption,
             const juce::String& value, const SkinPalette& palette)
{
    drawText(g, caption, r, juce::Justification::centredLeft,
             tracked(monoFont(8.5f), 0.12f), palette.outline);
    drawText(g, value, r, juce::Justification::centredRight,
             monoFont(11.5f), palette.text);
}

void drawMeterBar(juce::Graphics& g, juce::Rectangle<int> r, float value,
                  const SkinPalette& palette)
{
    const auto rf = r.toFloat();
    g.setColour(palette.well);
    g.fillRoundedRectangle(rf, 3.0f);
    g.setColour(palette.hairline);
    g.drawRoundedRectangle(rf, 3.0f, 1.0f);

    value = juce::jlimit(0.0f, 1.0f, value);
    const auto inner = rf.reduced(2.0f, 2.0f);
    const int numSegs = juce::jmax(8, static_cast<int>(inner.getWidth() / 6.0f));
    const float gap = 1.5f;
    const float segW = (inner.getWidth() - gap * static_cast<float>(numSegs - 1))
                     / static_cast<float>(numSegs);
    const int litSegs = juce::roundToInt(value * static_cast<float>(numSegs));

    for (int i = 0; i < numSegs; ++i)
    {
        const float sx = inner.getX() + static_cast<float>(i) * (segW + gap);
        const auto seg = juce::Rectangle<float>(sx, inner.getY(), segW, inner.getHeight());
        if (i < litSegs)
        {
            const float t = static_cast<float>(i) / static_cast<float>(juce::jmax(1, numSegs - 1));
            g.setColour(palette.accentDeep.interpolatedWith(palette.oledAccent, t));
            g.fillRoundedRectangle(seg, 1.0f);
        }
        else
        {
            g.setColour(palette.well.brighter(0.08f));
            g.fillRoundedRectangle(seg, 1.0f);
        }
    }
}

void drawLed(juce::Graphics& g, float cx, float cy, bool on, const SkinPalette& palette,
             float radius, juce::Colour onColour)
{
    const auto active = onColour.isTransparent() ? palette.green : onColour;
    if (on)
    {
        g.setColour(active.withAlpha(0.18f));
        g.fillEllipse(cx - radius * 1.8f, cy - radius * 1.8f, radius * 3.6f, radius * 3.6f);
    }
    g.setColour(on ? active : palette.off);
    g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
    g.setColour(on ? active.brighter(0.45f) : palette.hairline);
    g.drawEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f, 1.0f);
}

void drawBrandMark(juce::Graphics& g, juce::Rectangle<int> r, const SkinPalette& palette)
{
    g.setColour(palette.accent);
    g.fillRoundedRectangle(r.toFloat(), 8.0f);

    const float cx = static_cast<float>(r.getCentreX());
    const float cy = static_cast<float>(r.getCentreY());
    const float heights[3] = {9.0f, 15.0f, 11.0f};
    const float w = 3.0f, gap = 3.5f;

    g.setColour(palette.onAccent);
    for (int i = 0; i < 3; ++i)
    {
        const float x = cx + static_cast<float>(i - 1) * (w + gap) - w * 0.5f;
        g.fillRoundedRectangle(x, cy - heights[i] * 0.5f, w, heights[i], 1.5f);
    }
}

void drawScrew(juce::Graphics& g, float cx, float cy, const SkinPalette& palette)
{
    const float r = 4.2f;
    // Recessed socket shadow
    g.setColour(juce::Colours::black.withAlpha(0.35f));
    g.fillEllipse(cx - r - 0.6f, cy - r - 0.4f, (r + 0.6f) * 2.0f, (r + 0.6f) * 2.0f);

    // Metallic screw head gradient
    juce::ColourGradient grad(palette.panelHigh.brighter(0.25f), cx - r, cy - r,
                              palette.panelLow.darker(0.25f), cx + r, cy + r, false);
    g.setGradientFill(grad);
    g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);

    g.setColour(palette.hairline);
    g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, 0.9f);

    // Phillips slot
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.drawLine(cx - 2.3f, cy, cx + 2.3f, cy, 1.1f);
    g.drawLine(cx, cy - 2.3f, cx, cy + 2.3f, 1.1f);
}

} // namespace Ui

} // namespace Melodify
