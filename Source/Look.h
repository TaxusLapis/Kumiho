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

    inline void style (juce::ComboBox& b)
    {
        b.setColour (juce::ComboBox::backgroundColourId, panel);
        b.setColour (juce::ComboBox::textColourId, text);
        b.setColour (juce::ComboBox::arrowColourId, faint);
    }

    inline void style (juce::Slider& s)
    {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 36, 24);
        s.setColour (juce::Slider::trackColourId, fox);
        s.setColour (juce::Slider::backgroundColourId, panel);
        s.setColour (juce::Slider::thumbColourId, text);
        s.setColour (juce::Slider::textBoxTextColourId, text);
        s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    }
}
