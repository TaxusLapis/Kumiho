#pragma once

#include "PluginProcessor.h"
#include "PoolView.h"

// Ein Platz in der Kettenleiste. Klick öffnet das Fenster des Effekts.
class SlotButton final : public juce::Button
{
public:
    explicit SlotButton (int indexToShow) : Button ({}), index (indexToShow) {}
    void show (const Slot*);   // nullptr = leerer Platz

private:
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

    const int index;
    juce::String name, problem;
};

// Kettenleiste mit neun Plätzen, Würfelknopf und Grenzen.
class ChainView final : public juce::Component,
                        private juce::ChangeListener
{
public:
    explicit ChainView (KumihoProcessor&);
    ~ChainView() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void refresh();

    KumihoProcessor& processor;
    juce::OwnedArray<SlotButton> buttons;
    juce::TextButton rollButton;
    juce::Slider maxLength, maxRepeats;
    juce::AudioProcessorValueTreeState::SliderAttachment lengthAttachment, repeatsAttachment;
    juce::Label lengthLabel, repeatsLabel, status;
};

class KumihoEditor final : public juce::AudioProcessorEditor
{
public:
    explicit KumihoEditor (KumihoProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;
    void showPool (bool);

private:
    ChainView chainView;
    PoolView poolView;
    juce::TextButton chainTab, poolTab;
    juce::TooltipWindow tooltips { this };
};
