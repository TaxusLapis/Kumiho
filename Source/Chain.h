#pragma once

#include "PluginPool.h"

// Ein Platz der Kette: ein geladener Effekt oder, wenn er fehlt, seine aufbewahrten Daten.
// Alles außer process() läuft auf dem Message-Thread; VST3-Effekte verlangen das.
class Slot
{
public:
    // Liefert immer einen Platz. Ließ sich der Effekt nicht laden, steht der Grund in „problem“.
    static std::unique_ptr<Slot> load (const juce::PluginDescription&, const juce::MemoryBlock& state,
                                       PluginPool&, double sampleRate, int blockSize);

    juce::MemoryBlock state() const;
    void openWindow();
    void closeWindow() { window.reset(); }

    void prepare (double sampleRate, int blockSize);
    void process (juce::AudioBuffer<float>& stereo, juce::AudioPlayHead*);

    juce::PluginDescription description;
    juce::String problem;
    std::unique_ptr<juce::AudioPluginInstance> plugin;   // leer, wenn es ein Problem gibt
    std::atomic<bool> invalidOutput { false };           // hat NaN oder unendlich geliefert: ab dann übergangen

private:
    juce::MemoryBlock savedState;
    juce::AudioBuffer<float> work;
    juce::MidiBuffer midi;
    std::unique_ptr<juce::DocumentWindow> window;   // nach plugin: wird vor ihm abgebaut
};

class Chain
{
public:
    void prepare (double sampleRate, int blockSize);
    void process (juce::AudioBuffer<float>& stereo, juce::AudioPlayHead*);
    int latency() const;

    std::vector<std::unique_ptr<Slot>> slots;
    std::atomic<bool> ready { true };   // false: wartet auf prepare(), leitet solange durch

private:
    int maxBlock = 512;
};

// Zieht n Plätze aus „poolSize“ Effekten (als Nummern), keinen Effekt öfter als maxRepeats-mal.
std::vector<int> pickEffects (int poolSize, int n, int maxRepeats, juce::Random&);
