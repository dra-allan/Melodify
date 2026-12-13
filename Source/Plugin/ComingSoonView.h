#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "MelodifyLookAndFeel.h"
#include "MelodifyTheme.h"

namespace Melodify
{

/**
 * @brief Themed placeholder panel for tabs whose Core DSP is scheduled in Phases C-F.
 */
class ComingSoonView final : public juce::Component
{
public:
    ComingSoonView(const MelodifyLookAndFeel& lnf,
                   juce::String titleIn,
                   juce::String phaseBadgeIn,
                   juce::String summaryIn,
                   juce::StringArray plannedItemsIn)
        : lookAndFeel(lnf),
          title(std::move(titleIn)),
          phaseBadge(std::move(phaseBadgeIn)),
          summary(std::move(summaryIn)),
          plannedItems(std::move(plannedItemsIn))
    {
    }

    void paint(juce::Graphics& g) override
    {
        const auto& pal = lookAndFeel.getPalette();
        const auto outer = getLocalBounds().reduced(14);
        Ui::drawPanel(g, outer, pal.panel, pal.hairline);

        auto inner = outer.reduced(24, 20);
        Ui::drawPanelHeader(g, inner, title, pal.accent, phaseBadge, false, pal);

        inner.removeFromTop(34);
        Ui::drawText(g, summary, inner.removeFromTop(24),
                     juce::Justification::centredLeft, Ui::sansFont(13.5f), pal.textDim);
        inner.removeFromTop(14);

        auto well = inner;
        Ui::drawPanel(g, well, pal.well, pal.hairline, 8.0f);
        auto listArea = well.reduced(20, 18);

        Ui::drawText(g, "STITCH DESIGN ELEMENTS SCHEDULED FOR THIS SCREEN",
                     listArea.removeFromTop(18),
                     juce::Justification::centredLeft,
                     Ui::tracked(Ui::monoFont(9.0f), 0.14f), pal.oledAccent);
        listArea.removeFromTop(10);

        for (const auto& item : plannedItems)
        {
            auto row = listArea.removeFromTop(28);
            g.setColour(pal.oledAccent);
            g.fillEllipse(static_cast<float>(row.getX()),
                          static_cast<float>(row.getCentreY()) - 2.5f, 5.0f, 5.0f);
            Ui::drawText(g, item, row.withTrimmedLeft(16),
                         juce::Justification::centredLeft,
                         Ui::sansFont(12.5f), pal.wellText);
        }
    }

private:
    const MelodifyLookAndFeel& lookAndFeel;
    juce::String title;
    juce::String phaseBadge;
    juce::String summary;
    juce::StringArray plannedItems;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ComingSoonView)
};

} // namespace Melodify
