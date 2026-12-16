#pragma once

#include "Dice.h"
#include "PluginPool.h"

// Spitzenpegel, der mit 0,3 s Zeitkonstante abfällt. Nur für den Audio-Thread.
struct Envelope
{
    void push (const juce::AudioBuffer<float>& buffer, double sampleRate)
    {
        const auto decay = (float) std::exp (-buffer.getNumSamples() / (0.3 * sampleRate));
        level = juce::jmax (buffer.getMagnitude (0, buffer.getNumSamples()), level * decay);
    }
    float level = 0.0f;
};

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
    bool hasWindow() const { return window != nullptr; }

    // Würfelt alle Klangregler und liefert ihre Anzahl. Ein übergangener Effekt bekommt eine neue Chance.
    int randomize (Stage, float strength, juce::Random&);

    // Nach dem Würfeln 10 Sekunden lang beobachtet: Drückt der Effekt den Ton eine Sekunde lang
    // auf unter 1 % (-40 dB) dessen, was vorn in die Kette geht?
    // Später nicht mehr, sonst überschriebe der Schutz Regler, die von Hand heruntergedreht wurden.
    bool isSilent() const { return silentSamples >= (int) rate; }
    int silenceRetries = 0;

    void skip (const juce::String& reason);

    void prepare (double sampleRate, int blockSize);
    void process (juce::AudioBuffer<float>& stereo, juce::AudioPlayHead*);
    // Nach process(): liefert den Pegel hinter diesem Platz. before = Pegel davor, chainInput = Pegel ganz vorn.
    float watch (const juce::AudioBuffer<float>& stereo, float before, float chainInput);

    juce::PluginDescription description;
    juce::String problem;
    std::unique_ptr<juce::AudioPluginInstance> plugin;   // leer, wenn es ein Problem gibt
    std::atomic<bool> skipped { false };                 // ungültige Werte geliefert oder stumm: leitet durch

private:
    juce::MemoryBlock savedState;
    juce::AudioBuffer<float> work;
    juce::MidiBuffer midi;
    double rate = 44100.0;
    std::atomic<int> silentSamples { 0 }, watchedSamples { 0 };
    Envelope output;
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
    double rate = 44100.0;
    Envelope input;
};
