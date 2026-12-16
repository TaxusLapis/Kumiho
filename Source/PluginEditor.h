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

// Eine Wildheitsstufe. Die gewählte zeigt ihr wütendes Bild.
class StageButton final : public juce::Button
{
public:
    StageButton (const juce::String& name, const juce::Image& calmImage, const juce::Image& threatImage)
        : Button (name), calm (calmImage), threat (threatImage) {}

private:
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

    const juce::Image calm, threat;
};

// Kettenleiste mit neun Plätzen, Würfelknöpfe, Wildheit und Grenzen.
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
    juce::OwnedArray<StageButton> stages;
    juce::ParameterAttachment stageAttachment;
    juce::TextButton rollButton, parametersButton;
    juce::Slider maxLength, maxRepeats, strength;
    juce::AudioProcessorValueTreeState::SliderAttachment lengthAttachment, repeatsAttachment, strengthAttachment;
    juce::Label lengthLabel, repeatsLabel, strengthLabel, status;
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
