#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Reine Würfel-Logik, übertragen aus core.js von Sirens.
enum Stage { quiet = 1, wild = 2, chaos = 3 };

// Zieht n Plätze aus „poolSize“ Effekten (als Nummern), keinen Effekt öfter als maxRepeats-mal.
std::vector<int> pickEffects (int poolSize, int n, int maxRepeats, juce::Random&);

// Klangregler ja; Hauptschalter, Presetwahl, MIDI-Controller und Einstellungen der Oberfläche nein.
bool isSoundParameter (const juce::String& name);

// Alle Werte liegen zwischen 0 und 1. steps = Anzahl der Stufen, 0 = stufenlos.
// strength (0 bis 1) mischt zwischen aktuellem und zufälligem Wert.
struct Knob { juce::String name; float value, standard; int steps; };
float rollValue (const Knob&, float strength, Stage, juce::Random&);
