#pragma once

#include "PluginProcessor.h"
#include "PoolView.h"
#include "Look.h"

// Ein Platz in der Kettenleiste. Klick öffnet das Fenster des Effekts.
class SlotButton final : public juce::Button
{
public:
    explicit SlotButton (int indexToShow) : Button ({}), index (indexToShow) {}
    void show (const Slot*);   // nullptr = leerer Platz
    void setBypassed (bool);

private:
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

    const int index;
    juce::String name, maker, problem;
    bool bypassed = false;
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
    void showBypass();
    void showTimer();

    KumihoProcessor& processor;
    juce::OwnedArray<SlotButton> buttons;
    juce::OwnedArray<juce::TextButton> bypassButtons, lockButtons;   // unter jedem Platz
    juce::OwnedArray<juce::ParameterAttachment> bypassAttachments;
    juce::TextButton totalBypass { "Alles umgehen" }, timer { "Timer" };
    juce::AudioProcessorValueTreeState::ButtonAttachment totalAttachment, timerAttachment;
    juce::Slider timerCount;
    juce::ComboBox timerUnit, timerTarget;
    juce::AudioProcessorValueTreeState::SliderAttachment countAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> unitAttachment, targetAttachment;
    juce::OwnedArray<StageButton> stages;
    juce::ParameterAttachment stageAttachment;
    juce::TextButton rollButton, parametersButton;
    juce::Slider maxLength, maxRepeats, strength;
    juce::AudioProcessorValueTreeState::SliderAttachment lengthAttachment, repeatsAttachment, strengthAttachment;
    juce::Label lengthLabel, repeatsLabel, strengthLabel, timerLabel, status;
};

class KumihoEditor final : public juce::AudioProcessorEditor
{
public:
    explicit KumihoEditor (KumihoProcessor&);
    ~KumihoEditor() override { setLookAndFeel (nullptr); }

    void paint (juce::Graphics&) override;
    void resized() override;
    void showPool (bool);

    bool isPoolShown() const { return poolView.isVisible(); }

private:
    KumihoProcessor& kumiho;
    look::Style style;   // vor allem, was damit gezeichnet wird
    ChainView chainView;
    PoolView poolView;
    juce::TextButton chainTab, poolTab;
    juce::TooltipWindow tooltips { this };
};
