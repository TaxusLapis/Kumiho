#include "PoolView.h"
#include "Look.h"

using namespace look;

PoolView::PoolView (PluginPool& p) : pool (p)
{
    scanButton.setButtonText ("Effekte scannen");
    retryButton.setButtonText (utf8 ("Gesperrte erneut prüfen"));
    allOn.setButtonText ("Alle an");
    allOff.setButtonText ("Alle aus");

    scanButton.onClick  = [this] { pool.startScan (false); };
    retryButton.onClick = [this] { pool.startScan (true); };
    allOn.onClick       = [this] { pool.setOn (shown, true); };   // wirkt auf die gefilterte Liste
    allOff.onClick      = [this] { pool.setOn (shown, false); };
    effectsTab.onClick  = [this] { showBlocked (false); };
    blockedTab.onClick  = [this] { showBlocked (true); };

    for (auto* b : { &scanButton, &retryButton, &effectsTab, &blockedTab, &allOn, &allOff })
    {
        style (*b);
        addAndMakeVisible (b);
    }
    effectsTab.setConnectedEdges (juce::Button::ConnectedOnRight);
    blockedTab.setConnectedEdges (juce::Button::ConnectedOnLeft);

    search.setTextToShowWhenEmpty ("Suchen (Name oder Hersteller)", faint);
    search.setColour (juce::TextEditor::backgroundColourId, panel);
    search.setColour (juce::TextEditor::outlineColourId, panel);
    search.setColour (juce::TextEditor::focusedOutlineColourId, fox);
    search.setColour (juce::TextEditor::textColourId, text);
    search.setFont (font (15.0f));
    search.setTitle ("Suchen");
    search.onTextChange = [this] { refresh(); };
    addAndMakeVisible (search);

    list.setRowHeight (26);
    list.setColour (juce::ListBox::backgroundColourId, panel);
    list.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, fox);
    addAndMakeVisible (list);

    pool.addChangeListener (this);
    showBlocked (false);
}

PoolView::~PoolView()
{
    pool.removeChangeListener (this);
}

void PoolView::showBlocked (bool b)
{
    blockedTab.setToggleState (b, juce::dontSendNotification);
    effectsTab.setToggleState (! b, juce::dontSendNotification);
    search.setVisible (! b);
    allOn.setVisible (! b);
    allOff.setVisible (! b);
    retryButton.setVisible (b);
    resized();
    refresh();
}

void PoolView::refresh()
{
    const auto all = pool.effects();
    const auto wanted = search.getText().trim();

    shown.clear();
    for (const auto& d : all)
        if (wanted.isEmpty() || d.name.containsIgnoreCase (wanted) || d.manufacturerName.containsIgnoreCase (wanted))
            shown.push_back (d);
    blocked = pool.blocked();

    const auto on = std::count_if (all.begin(), all.end(), [this] (const auto& d) { return pool.isOn (d); });
    effectsTab.setButtonText ("Effekte (" + juce::String ((int) on) + " von " + juce::String ((int) all.size()) + " an)");
    blockedTab.setButtonText ("Gesperrt (" + juce::String ((int) blocked.size()) + ")");

    const auto p = pool.progress();
    const auto scanning = p.current.isNotEmpty();
    scanButton.setEnabled (! scanning);
    retryButton.setEnabled (! scanning && ! blocked.empty());

    if (pool.error().isNotEmpty())  status = pool.error();
    else if (scanning)              status = utf8 ("Prüfe ") + juce::String (p.done + 1) + " von " + juce::String (p.total) + ": " + p.current;
    else if (all.empty())           status = utf8 ("Noch keine Effekte. Starte mit „Effekte scannen“.");
    else if (blockedTab.getToggleState())
        status = utf8 (blocked.empty() ? "Nichts ist gesperrt." : "Ließen sich nicht sicher öffnen und werden nie gewürfelt.");
    else                            status = utf8 ("Angehakte Effekte dürfen gewürfelt werden.");

    list.updateContent();
    list.repaint();
    repaint();
}

void PoolView::toggleRow (int row)
{
    if (! blockedTab.getToggleState() && juce::isPositiveAndBelow (row, (int) shown.size()))
    {
        const auto d = shown[(size_t) row];
        pool.setOn ({ d }, ! pool.isOn (d));
        refresh();
    }
}

int PoolView::getNumRows() { return (int) (blockedTab.getToggleState() ? blocked.size() : shown.size()); }

juce::String PoolView::getNameForRow (int row)
{
    if (! juce::isPositiveAndBelow (row, getNumRows()))
        return {};
    if (blockedTab.getToggleState())
        return blocked[(size_t) row].name + ": " + blocked[(size_t) row].reason;
    const auto& d = shown[(size_t) row];
    return d.name + (pool.isOn (d) ? ", an" : ", aus");
}

void PoolView::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected)
{
    if (! juce::isPositiveAndBelow (row, getNumRows()))
        return;

    if (selected)
        g.fillAll (text.withAlpha (0.08f));

    auto area = juce::Rectangle<int> (width, height).reduced (10, 0);
    g.setFont (font (15.0f));

    if (blockedTab.getToggleState())
    {
        const auto& b = blocked[(size_t) row];
        g.setColour (fox);
        g.drawText (b.reason, area.removeFromRight (170), juce::Justification::centredRight);
        g.setColour (text);
        g.drawText (b.name, area, juce::Justification::centredLeft);
        return;
    }

    const auto& d = shown[(size_t) row];
    const auto on = pool.isOn (d);
    const auto tick = area.removeFromLeft (16).withSizeKeepingCentre (14, 14).toFloat();
    g.setColour (on ? fox : faint);
    g.drawRoundedRectangle (tick, 3.0f, 1.5f);
    if (on)
        g.fillRoundedRectangle (tick.reduced (3.5f), 1.5f);

    area.removeFromLeft (10);
    g.setColour (faint);
    g.drawText (d.manufacturerName, area.removeFromRight (area.getWidth() * 2 / 5), juce::Justification::centredRight);
    g.setColour (on ? text : faint);
    g.drawText (d.name, area, juce::Justification::centredLeft);
}

void PoolView::paint (juce::Graphics& g)
{
    g.fillAll (background);
    g.setColour (faint);
    g.setFont (font (14.0f));
    g.drawText (status, getLocalBounds().reduced (16, 8).removeFromTop (32).withTrimmedRight (170), juce::Justification::centredLeft);
}

void PoolView::resized()
{
    auto area = getLocalBounds().reduced (16, 8);
    scanButton.setBounds (area.removeFromTop (32).removeFromRight (160));
    area.removeFromTop (8);

    auto tabs = area.removeFromTop (28);
    effectsTab.setBounds (tabs.removeFromLeft (190));
    blockedTab.setBounds (tabs.removeFromLeft (120));
    retryButton.setBounds (tabs.withLeft (tabs.getRight() - 200));
    allOff.setBounds (tabs.removeFromRight (80));
    tabs.removeFromRight (6);
    allOn.setBounds (tabs.removeFromRight (80));
    area.removeFromTop (8);

    if (search.isVisible())
    {
        search.setBounds (area.removeFromTop (28));
        area.removeFromTop (8);
    }
    list.setBounds (area);
}
