#pragma once

#include "PluginPool.h"

// Scan starten, Effekte suchen und an- oder abwählen, gesperrte Dateien ansehen.
class PoolView final : public juce::Component,
                       private juce::ListBoxModel,
                       private juce::ChangeListener
{
public:
    explicit PoolView (PluginPool&);
    ~PoolView() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    void showBlocked (bool);

private:
    int getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override { toggleRow (row); }
    void returnKeyPressed (int row) override { toggleRow (row); }
    juce::String getNameForRow (int row) override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }

    void refresh();
    void toggleRow (int row);

    PluginPool& pool;
    std::vector<juce::PluginDescription> shown;   // Effekte, die zur Suche passen
    std::vector<PluginPool::Blocked> blocked;

    juce::TextButton scanButton, retryButton, effectsTab, blockedTab, allOn, allOff;
    juce::TextEditor search;
    juce::ListBox list { {}, this };
    juce::String status;
};
