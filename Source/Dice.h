#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Reine Würfel-Logik, übertragen aus core.js von Sirens.
enum Stage { quiet = 1, wild = 2, chaos = 3 };

// Zieht n Effekte (als Nummern), keinen öfter als maxRepeats-mal. used = wie oft jeder Effekt schon vorkommt.
std::vector<int> pickEffects (std::vector<int> used, int n, int maxRepeats, juce::Random&);

// Fixierung eines Effekts beim Würfeln der Kette.
enum Lock { unlocked = 0, inPlace = 1, atStart = 2, atEnd = 3 };

// Reihenfolge der neuen Kette: Nummer des alten Platzes für jeden fixierten Effekt, -1 für jeden neuen.
std::vector<int> planLayout (const std::vector<Lock>& old, int newEffects);

// Klangregler ja; Hauptschalter, Presetwahl, MIDI-Controller und Einstellungen der Oberfläche nein.
bool isSoundParameter (const juce::String& name);

// Alle Werte liegen zwischen 0 und 1. steps = Anzahl der Stufen, 0 = stufenlos.
// strength (0 bis 1) mischt zwischen aktuellem und zufälligem Wert.
struct Knob { juce::String name; float value, standard; int steps; };
float rollValue (const Knob&, float strength, Stage, juce::Random&);
