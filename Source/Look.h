#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

// Farben, Schrift und Aussehen, gemeinsam für alle Ansichten.
// Orange = gewählt oder aktiv, heller Knopf = umgangen.
namespace look
{
    const juce::Colour background { 0xff1d1a1c }, panel { 0xff2a2528 }, text { 0xfff1e8e2 }, faint { 0xffa99c98 }, outline { 0xff4d4448 }, fox { 0xffe8743b };

    inline juce::String utf8 (const char* s) { return juce::String::fromUTF8 (s); }
    inline juce::Font font (float height, bool bold = false) { return juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain); }

    inline void style (juce::Slider& s)
    {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 36, 24);
    }

    // Setzt die Farben einmal für das ganze Fenster und zeigt, welches Element die Tastatur bedient.
    struct Style final : juce::LookAndFeel_V4
    {
        Style()
        {
            using namespace juce;
            for (auto [id, colour] : std::initializer_list<std::pair<int, Colour>> {
                     { TextButton::buttonColourId, panel }, { TextButton::buttonOnColourId, fox },
                     { TextButton::textColourOffId, text }, { TextButton::textColourOnId, background },
                     { ComboBox::backgroundColourId, panel }, { ComboBox::textColourId, text },
                     { ComboBox::arrowColourId, faint }, { ComboBox::outlineColourId, outline },
                     { PopupMenu::backgroundColourId, panel }, { PopupMenu::textColourId, text },
                     { PopupMenu::highlightedBackgroundColourId, fox }, { PopupMenu::highlightedTextColourId, background },
                     { Slider::trackColourId, fox }, { Slider::backgroundColourId, outline }, { Slider::thumbColourId, text },
                     { Slider::textBoxTextColourId, text }, { Slider::textBoxOutlineColourId, Colours::transparentBlack },
                     { TextEditor::backgroundColourId, panel }, { TextEditor::textColourId, text },
                     { TextEditor::outlineColourId, outline }, { TextEditor::focusedOutlineColourId, text },
                     { TextEditor::highlightColourId, fox }, { TextEditor::highlightedTextColourId, background },
                     { ListBox::backgroundColourId, panel }, { ScrollBar::thumbColourId, fox }, { Label::textColourId, text },
                     { TooltipWindow::backgroundColourId, panel }, { TooltipWindow::textColourId, text }, { TooltipWindow::outlineColourId, faint } })
                setColour (id, colour);
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& c, bool over, bool down) override
        {
            LookAndFeel_V4::drawButtonBackground (g, b, c, over, down);
            focusRing (g, b);
        }

        void drawComboBox (juce::Graphics& g, int w, int h, bool down, int x, int y, int bw, int bh, juce::ComboBox& b) override
        {
            LookAndFeel_V4::drawComboBox (g, w, h, down, x, y, bw, bh, b);
            focusRing (g, b);
        }

        static void focusRing (juce::Graphics& g, const juce::Component& c)
        {
            if (! c.hasKeyboardFocus (true))
                return;
            g.setColour (text);
            g.drawRoundedRectangle (c.getLocalBounds().toFloat().reduced (1.5f), 5.0f, 2.0f);
        }
    };
}
