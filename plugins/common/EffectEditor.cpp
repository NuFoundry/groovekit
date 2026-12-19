#include "EffectEditor.h"

namespace gkp
{

namespace
{
    constexpr int width = 820, height = 520, padSize = 400;
}

PadEffectEditor::PadEffectEditor (PresetProcessor& p, const juce::String& name, const juce::String& sub, juce::Colour a,
                                  std::vector<KnobSpec> knobSpecs, std::vector<ToggleSpec> toggleSpecs, std::vector<ChoiceSpec> choiceSpecs,
                                  std::vector<juce::String> params, const juce::String& x, const juce::String& y)
    : PadEffectEditor (p, name, sub, a, std::vector<Page> { Page { {}, std::move (knobSpecs), std::move (toggleSpecs), std::move (choiceSpecs) } },
                       std::move (params), x, y)
{
}

PadEffectEditor::PadEffectEditor (PresetProcessor& p, const juce::String& name, const juce::String& sub, juce::Colour a,
                                  std::vector<Page> pageSpecs, std::vector<juce::String> params, const juce::String& x, const juce::String& y)
    : AudioProcessorEditor (p), owner (p), theme (Theme::dark (a)), accent (a), title (name), subtitle (sub), look (theme), presets (p, theme),
      padParams (std::move (params)), xId (x), yId (y)
{
    setLookAndFeel (&look);
    addAndMakeVisible (presets);
    auto& state = owner.state;

    for (auto& spec : pageSpecs)
    {
        auto& page = pages.emplace_back();
        page.name = spec.name;

        for (auto& k : spec.knobs)
            addChildComponent (*page.knobs.emplace_back (std::make_unique<Knob> (state, k.id, k.label, accent, theme, k.bipolar)));

        for (auto& t : spec.toggles)
        {
            auto& button = page.toggles.emplace_back (std::make_unique<juce::TextButton> (t.label));
            button->setClickingTogglesState (true);
            page.toggleAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, t.id, *button));
            addChildComponent (*button);
        }

        for (auto& c : spec.choices)
        {
            addChildComponent (*page.choices.emplace_back (std::make_unique<ChoiceBox> (state, c.id, c.labels)));
            page.captions.add (c.caption);
        }
    }

    if (pages.size() > 1)
    {
        for (size_t i = 0; i < pages.size(); ++i)
        {
            auto& tab = tabs.emplace_back (std::make_unique<juce::TextButton> (pages[i].name));
            tab->setClickingTogglesState (true);
            tab->setRadioGroupId (0x7ab5);
            tab->onClick = [this, i] { showPage (i); };
            addAndMakeVisible (*tab);
        }

        tabs.front()->setToggleState (true, juce::dontSendNotification);
    }

    juce::StringArray padNames;

    for (auto& id : padParams)
        padNames.add (state.getParameter (id)->getName (24));

    xChoice = std::make_unique<ChoiceBox> (state, xId, padNames);
    yChoice = std::make_unique<ChoiceBox> (state, yId, padNames);
    addAndMakeVisible (*xChoice);
    addAndMakeVisible (*yChoice);

    rebuildPad();
    showPage (0);
    setSize (width, height);
    startTimerHz (30);
}

void PadEffectEditor::showPage (size_t index)
{
    currentPage = std::min (index, pages.size() - 1);

    for (size_t i = 0; i < pages.size(); ++i)
    {
        const auto on = i == currentPage;
        for (auto& k : pages[i].knobs) k->setVisible (on);
        for (auto& t : pages[i].toggles) t->setVisible (on);
        for (auto& c : pages[i].choices) c->setVisible (on);
    }

    resized();
    repaint();
}

PadEffectEditor::~PadEffectEditor()
{
    setLookAndFeel (nullptr);
}

void PadEffectEditor::rebuildPad()
{
    const auto x = juce::jlimit (0, static_cast<int> (padParams.size()) - 1, juce::roundToInt (get (xId)));
    const auto y = juce::jlimit (0, static_cast<int> (padParams.size()) - 1, juce::roundToInt (get (yId)));

    if (x == padX && y == padY && pad != nullptr)
        return;

    padX = x;
    padY = y;
    pad = std::make_unique<XYPad> (*owner.state.getParameter (padParams[static_cast<size_t> (x)]), *owner.state.getParameter (padParams[static_cast<size_t> (y)]), accent, theme);
    pad->background = [this] (juce::Graphics& g, juce::Rectangle<float> area) { drawPad (g, area); };
    addAndMakeVisible (*pad);
    pad->setBounds (padArea);
}

void PadEffectEditor::timerCallback()
{
    rebuildPad();
    repaint();
}

void PadEffectEditor::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto header = r.removeFromTop (40);
    header.removeFromLeft (250);
    presets.setBounds (header.removeFromLeft (300).withSizeKeepingCentre (300, 28));
    r.removeFromTop (10);

    auto left = r.removeFromLeft (padSize);
    auto assign = left.removeFromBottom (26);
    xChoice->setBounds (assign.removeFromLeft (assign.getWidth() / 2 - 4));
    assign.removeFromRight (0);
    yChoice->setBounds (assign.withTrimmedLeft (8));
    left.removeFromBottom (6);
    statusArea = left.removeFromBottom (18);
    padArea = left;

    if (pad != nullptr)
        pad->setBounds (padArea);

    r.removeFromLeft (12);
    controlsArea = r;
    auto grid = r;

    if (! tabs.empty())
    {
        auto line = grid.removeFromTop (24);
        const auto tabWidth = line.getWidth() / static_cast<int> (tabs.size());

        for (auto& tab : tabs)
            tab->setBounds (line.removeFromLeft (tabWidth).reduced (2, 0));

        grid.removeFromTop (8);
    }

    if (pages.empty())
        return;

    // The knobs in a grid, then the choices three to a line under their captions, then the toggles.
    auto& page = pages[currentPage];
    const int columns = 4, cell = grid.getWidth() / columns, rowHeight = tabs.empty() ? 64 : 58;
    int i = 0;

    for (auto& k : page.knobs)
    {
        k->setBounds (grid.getX() + (i % columns) * cell, grid.getY() + (i / columns) * rowHeight, cell, rowHeight);
        ++i;
    }

    auto below = grid.withTop (grid.getY() + ((i + columns - 1) / columns) * rowHeight + 6);
    captionAreas.clear();

    if (! page.choices.empty())
    {
        const auto hasCaptions = std::any_of (page.captions.begin(), page.captions.end(), [] (auto& c) { return c.isNotEmpty(); });
        const int perLine = std::min (3, static_cast<int> (page.choices.size()));
        const int choiceWidth = std::min (150, (grid.getWidth() - 8 * (perLine - 1)) / perLine);

        for (size_t c = 0; c < page.choices.size(); c += static_cast<size_t> (perLine))
        {
            auto line = below.removeFromTop (hasCaptions ? 38 : 24);

            for (size_t j = c; j < std::min (page.choices.size(), c + static_cast<size_t> (perLine)); ++j)
            {
                auto cellArea = line.removeFromLeft (choiceWidth);
                line.removeFromLeft (8);

                if (hasCaptions)
                    captionAreas.emplace_back (cellArea.removeFromTop (14), page.captions[static_cast<int> (j)]);

                page.choices[j]->setBounds (cellArea);
            }

            below.removeFromTop (8);
        }
    }

    auto line = below.removeFromTop (24);

    for (auto& t : page.toggles)
    {
        if (line.getWidth() < 90)
        {
            below.removeFromTop (6);
            line = below.removeFromTop (24);
        }

        t->setBounds (line.removeFromLeft (90));
        line.removeFromLeft (8);
    }
}

void PadEffectEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme.bg);
    g.setColour (accent);
    g.fillRoundedRectangle (12, 14, 6, 22, 3);
    g.setColour (theme.fg);
    g.setFont (font (20, true));
    g.drawText (title.toUpperCase(), 26, 8, 230, 24, juce::Justification::centredLeft);
    g.setColour (theme.faint);
    g.setFont (font (10));
    g.drawText (subtitle, 27, 32, 230, 14, juce::Justification::centredLeft);

    g.setColour (theme.panel);
    g.fillRoundedRectangle (controlsArea.toFloat().expanded (6, 4), 8);

    g.setColour (theme.faint);
    g.setFont (font (9));

    for (auto& [area, caption] : captionAreas)
        g.drawText (caption, area, juce::Justification::bottomLeft);

    drawStatus (g, statusArea);
}

} // namespace gkp
