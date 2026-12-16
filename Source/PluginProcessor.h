#pragma once

#include "Chain.h"
#include <optional>

// Lädt gewürfelte Ketten, blendet sie über, speichert sie im Projekt. Meldet Änderungen an die Oberfläche.
class KumihoProcessor final : public juce::AudioProcessor,
                              public juce::ChangeBroadcaster,
                              private juce::Timer
{
public:
    static constexpr int maxSlots = 9;

    KumihoProcessor();                      // gemeinsame Effektliste aller Instanzen
    explicit KumihoProcessor (PluginPool&);   // eigene Liste, für Tests
    ~KumihoProcessor() override;

    void roll();
    void rollParameters();
    bool isLoading() const { return building != nullptr; }
    juce::String status() const;
    const std::vector<std::unique_ptr<Slot>>& slots() const { return playing->slots; }   // nur Message-Thread

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    bool isBusesLayoutSupported (const BusesLayout&) const override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Kumiho"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    // Unendlich: Hall- und Echofahnen der geladenen Effekte darf die DAW nie abschneiden.
    double getTailLengthSeconds() const override { return std::numeric_limits<double>::infinity(); }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

private:
    std::optional<juce::SharedResourcePointer<PluginPool>> sharedPool;

public:
    PluginPool& pool;
    juce::AudioProcessorValueTreeState apvts;

private:
    static BusesProperties stereoBuses();
    void timerCallback() override;
    void loadNext();
    void restore();
    void install (std::unique_ptr<Chain>);
    void guard();
    Stage stage() const { return (Stage) (1 + (int) stageValue->load()); }
    float strength() const { return apvts.getRawParameterValue ("strength")->load() / 100.0f; }
    void limit (juce::AudioBuffer<float>&);
    void processChains (juce::AudioBuffer<float>&);
    void updateLatency();
    void closeWindows();

    const std::atomic<float>* const stageValue;
    Stage rolledStage = quiet;   // Stufe, mit der zuletzt gewürfelt wurde; weicht sie ab, würfelt der Timer neu
    juce::Random random;
    juce::String message;
    bool busy = false;   // ein Effekt lädt gerade; Lizenzfenster können dabei Nachrichten durchlassen

    // Die neue Kette entsteht hier Effekt für Effekt, während die alte weiterspielt.
    std::unique_ptr<Chain> building;
    std::vector<juce::PluginDescription> waiting;

    // Getauscht wird nur auf dem Message-Thread unter getCallbackLock().
    std::unique_ptr<Chain> playing { std::make_unique<Chain>() }, fadingOut;
    std::atomic<int> fadePosition { 0 }, fadeLength { 2205 };
    juce::AudioBuffer<float> fadeBuffer;
    double rate = 44100.0;
    int blockSize = 512;
    float limiterGain = 1.0f;

    juce::CriticalSection restoreLock;
    juce::MemoryBlock restoring;   // noch nicht geladener Projektstand; solange gilt er auch beim Speichern
};
