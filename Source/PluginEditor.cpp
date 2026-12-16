#include "PluginEditor.h"
#include "Look.h"
#include <BinaryData.h>

using namespace look;

// ---------- Platz ----------
void SlotButton::show (const Slot* slot)
{
    name = slot != nullptr ? slot->description.name : juce::String();
    problem = slot != nullptr ? slot->problem : juce::String();
    setEnabled (slot != nullptr && slot->plugin != nullptr);
    setTitle ("Platz " + juce::String (index + 1) + ": " + (slot == nullptr ? "leer" : problem.isEmpty() ? name : name + ", " + problem));
    setTooltip (slot == nullptr ? juce::String() : name + " (" + slot->description.manufacturerName + ")");
    repaint();
}

void SlotButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    auto area = getLocalBounds().toFloat().reduced (1.0f);
    const auto filled = name.isNotEmpty();

    g.setColour (filled ? panel.brighter (highlighted ? 0.15f : 0.0f) : background);
    g.fillRoundedRectangle (area, 6.0f);
    g.setColour (hasKeyboardFocus (false) ? look::text : ! filled ? panel : problem.isEmpty() ? fox : faint);
    g.drawRoundedRectangle (area, 6.0f, hasKeyboardFocus (false) ? 2.0f : 1.2f);

    auto inner = getLocalBounds().reduced (5, 8);
    g.setColour (faint);
    g.setFont (font (12.0f));
    g.drawText (juce::String (index + 1), inner.removeFromTop (16), juce::Justification::centred);
    if (problem.isNotEmpty())
    {
        g.setColour (fox);
        g.drawFittedText (problem, inner.removeFromBottom (30), juce::Justification::centred, 2);
    }
    g.setColour (problem.isEmpty() ? look::text : faint);
    g.setFont (font (14.0f));
    g.drawFittedText (name, inner, juce::Justification::centred, 5, 0.8f);
}

// ---------- Wildheit ----------
void StageButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto on = getToggleState();
    auto area = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (panel.brighter (highlighted ? 0.15f : 0.0f));
    g.fillRoundedRectangle (area, 6.0f);
    if (on || hasKeyboardFocus (false))
    {
        g.setColour (hasKeyboardFocus (false) ? look::text : fox);
        g.drawRoundedRectangle (area, 6.0f, 2.0f);
    }

    auto inner = getLocalBounds().reduced (6);
    g.setColour (on ? look::text : faint);
    g.setFont (font (14.0f, on));
    g.drawText (getName(), inner.removeFromBottom (18), juce::Justification::centred);
    const auto tile = inner.withTrimmedBottom (2).toFloat();   // die Zeichnungen sind dunkel und brauchen hellen Grund
    g.setColour (look::text.withAlpha (on ? 1.0f : 0.45f));
    g.fillRoundedRectangle (tile.withSizeKeepingCentre (tile.getHeight(), tile.getHeight()), 5.0f);
    g.setOpacity (on ? 1.0f : 0.8f);
    g.drawImage (on ? threat : calm, inner.toFloat(), juce::RectanglePlacement::centred);
}

// ---------- Kette ----------
ChainView::ChainView (KumihoProcessor& p)
    : processor (p),
      stageAttachment (*p.apvts.getParameter ("stage"), [this] (float value)
      {
          for (int i = 0; i < stages.size(); ++i)
              stages[i]->setToggleState (i == (int) value, juce::dontSendNotification);
      }),
      lengthAttachment (p.apvts, "maxLength", maxLength), repeatsAttachment (p.apvts, "maxRepeats", maxRepeats),
      strengthAttachment (p.apvts, "strength", strength)
{
    const auto image = [] (const char* data, int size) { return juce::ImageCache::getFromMemory (data, size); };
    using namespace BinaryData;
    stages.add (new StageButton ("Leise", image (panda_calm_png, panda_calm_pngSize), image (panda_threat_png, panda_threat_pngSize)));
    stages.add (new StageButton ("Wild", image (moodeng_calm_png, moodeng_calm_pngSize), image (moodeng_threat_png, moodeng_threat_pngSize)));
    stages.add (new StageButton ("Chaos", image (mandrake_calm_png, mandrake_calm_pngSize), image (mandrake_threat_png, mandrake_threat_pngSize)));
    const juce::StringArray hints { utf8 ("Regler, die laut machen, bleiben beim Standardwert oder darunter. Limiter an."),
                                    utf8 ("Voll zufällig. Limiter an."),
                                    utf8 ("Voll zufällig, ohne Limiter: kann sehr laut werden!") };
    for (int i = 0; i < stages.size(); ++i)
    {
        stages[i]->setTooltip (hints[i]);
        stages[i]->onClick = [this, i] { stageAttachment.setValueAsCompleteGesture ((float) i); };
        addAndMakeVisible (stages[i]);
    }
    stageAttachment.sendInitialUpdate();

    for (int i = 0; i < KumihoProcessor::maxSlots; ++i)
    {
        auto* b = buttons.add (new SlotButton (i));
        b->onClick = [this, i] { if (i < (int) processor.slots().size()) processor.slots()[(size_t) i]->openWindow(); };
        addAndMakeVisible (b);
    }

    rollButton.setButtonText (utf8 ("Kette würfeln"));
    style (rollButton);
    rollButton.setColour (juce::TextButton::buttonColourId, fox);
    rollButton.setColour (juce::TextButton::textColourOffId, background);
    rollButton.onClick = [this] { processor.roll(); };
    addAndMakeVisible (rollButton);

    parametersButton.setButtonText (utf8 ("Nur Regler würfeln"));
    style (parametersButton);
    parametersButton.onClick = [this] { processor.rollParameters(); };
    addAndMakeVisible (parametersButton);

    lengthLabel.setText (utf8 ("Effekte höchstens"), juce::dontSendNotification);
    repeatsLabel.setText (utf8 ("Derselbe höchstens"), juce::dontSendNotification);
    strengthLabel.setText (utf8 ("Stärke in %"), juce::dontSendNotification);
    strength.setTooltip ("100 = Regler komplett neu, weniger = Variation um die aktuellen Werte");
    for (auto [slider, label] : { std::pair { &maxLength, &lengthLabel }, { &maxRepeats, &repeatsLabel }, { &strength, &strengthLabel } })
    {
        slider->setSliderStyle (juce::Slider::LinearHorizontal);
        slider->setTextBoxStyle (juce::Slider::TextBoxRight, false, 36, 24);
        slider->setColour (juce::Slider::trackColourId, fox);
        slider->setColour (juce::Slider::backgroundColourId, panel);
        slider->setColour (juce::Slider::thumbColourId, text);
        slider->setColour (juce::Slider::textBoxTextColourId, text);
        slider->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        slider->setTitle (label->getText());
        addAndMakeVisible (slider);
        label->setColour (juce::Label::textColourId, text);
        label->setFont (font (15.0f));
        addAndMakeVisible (label);
    }

    status.setColour (juce::Label::textColourId, faint);
    status.setFont (font (14.0f));
    status.setMinimumHorizontalScale (1.0f);
    addAndMakeVisible (status);

    processor.addChangeListener (this);
    processor.pool.addChangeListener (this);
    refresh();
}

ChainView::~ChainView()
{
    processor.removeChangeListener (this);
    processor.pool.removeChangeListener (this);
}

void ChainView::refresh()
{
    const auto& slots = processor.slots();
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->show (i < (int) slots.size() ? slots[(size_t) i].get() : nullptr);

    rollButton.setEnabled (! processor.isLoading());
    parametersButton.setEnabled (! processor.isLoading() && ! slots.empty());

    auto line = processor.status();
    if (line.isEmpty())
        line = slots.empty() ? processor.pool.effects().empty() ? utf8 ("Noch keine Effekte: erst unter „Effekte“ scannen.")
                                                               : utf8 ("Noch keine Kette. Der Ton läuft unverändert durch.")
                             : utf8 ("Klick auf einen Platz öffnet das Fenster des Effekts.");
    status.setText (line, juce::dontSendNotification);
}

void ChainView::paint (juce::Graphics& g)
{
    g.fillAll (background);
}

void ChainView::resized()
{
    auto area = getLocalBounds().reduced (16, 8);

    auto bottom = area.removeFromBottom (108);
    auto actions = bottom.removeFromRight (170);
    rollButton.setBounds (actions.removeFromTop (60));
    actions.removeFromTop (8);
    parametersButton.setBounds (actions);
    bottom.removeFromRight (16);
    for (int i = stages.size(); --i >= 0;)
    {
        stages[i]->setBounds (bottom.removeFromRight (84));
        bottom.removeFromRight (i > 0 ? 6 : 16);
    }
    for (auto [slider, label] : { std::pair { &maxLength, &lengthLabel }, { &maxRepeats, &repeatsLabel }, { &strength, &strengthLabel } })
    {
        auto row = bottom.removeFromTop (36);
        label->setBounds (row.removeFromLeft (140));
        slider->setBounds (row);
    }
    area.removeFromBottom (8);
    status.setBounds (area.removeFromBottom (28));

    const auto gap = 6;
    const auto width = (area.getWidth() - gap * (buttons.size() - 1)) / buttons.size();
    for (auto* b : buttons)
    {
        b->setBounds (area.removeFromLeft (width));
        area.removeFromLeft (gap);
    }
}

// ---------- Fenster ----------
KumihoEditor::KumihoEditor (KumihoProcessor& p)
    : AudioProcessorEditor (p), chainView (p), poolView (p.pool)
{
    chainTab.setButtonText ("Kette");
    poolTab.setButtonText ("Effekte");
    chainTab.onClick = [this] { showPool (false); };
    poolTab.onClick  = [this] { showPool (true); };
    chainTab.setConnectedEdges (juce::Button::ConnectedOnRight);
    poolTab.setConnectedEdges (juce::Button::ConnectedOnLeft);
    for (auto* b : { &chainTab, &poolTab })
    {
        style (*b);
        addAndMakeVisible (b);
    }
    addChildComponent (chainView);
    addChildComponent (poolView);
    showPool (false);

    setResizable (true, true);
    setResizeLimits (760, 380, 1400, 1000);
    setSize (840, 480);
}

void KumihoEditor::showPool (bool b)
{
    chainView.setVisible (! b);
    poolView.setVisible (b);
    chainTab.setToggleState (! b, juce::dontSendNotification);
    poolTab.setToggleState (b, juce::dontSendNotification);
}

void KumihoEditor::paint (juce::Graphics& g)
{
    g.fillAll (background);
    g.setColour (text);
    g.setFont (font (20.0f, true));
    g.drawText ("Kumiho", 16, 12, 200, 30, juce::Justification::centredLeft);
}

void KumihoEditor::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop (48).reduced (16, 0).withSizeKeepingCentre (getWidth() - 32, 28);
    poolTab.setBounds (header.removeFromRight (100));
    chainTab.setBounds (header.removeFromRight (100));
    chainView.setBounds (area);
    poolView.setBounds (area);
}
