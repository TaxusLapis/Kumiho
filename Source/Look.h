#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

// Farben und Schrift, gemeinsam für alle Ansichten.
namespace look
{
    const juce::Colour background { 0xff1d1a1c }, panel { 0xff2a2528 }, text { 0xfff1e8e2 }, faint { 0xffa99c98 }, fox { 0xffe8743b };

    inline juce::String utf8 (const char* s) { return juce::String::fromUTF8 (s); }
    inline juce::Font font (float height, bool bold = false) { return juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain); }

    inline void style (juce::TextButton& b)
    {
        b.setColour (juce::TextButton::buttonColourId, panel);
        b.setColour (juce::TextButton::buttonOnColourId, fox);
        b.setColour (juce::TextButton::textColourOffId, text);
        b.setColour (juce::TextButton::textColourOnId, background);
    }
}
