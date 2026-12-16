#include "PluginEditor.h"
#include <BinaryData.h>

using namespace look;

// ---------- Platz ----------
void SlotButton::show (const Slot* slot)
{
    name = slot != nullptr ? slot->description.name : juce::String();
    maker = slot != nullptr ? slot->description.manufacturerName : juce::String();
    problem = slot != nullptr ? slot->problem : juce::String();
    setEnabled (slot != nullptr && slot->plugin != nullptr);
    setTitle ("Platz " + juce::String (index + 1) + ": " + (slot == nullptr ? "leer" : problem.isEmpty() ? name : name + ", " + problem));
    setTooltip (slot == nullptr ? juce::String() : name + " (" + maker + utf8 ("): Klick öffnet das Fenster"));
    setMouseCursor (isEnabled() ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    repaint();
}

void SlotButton::setBypassed (bool b)
{
    if (std::exchange (bypassed, b) != b)
        repaint();
}

void SlotButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    auto area = getLocalBounds().toFloat().reduced (1.0f);
    const auto filled = name.isNotEmpty();

    g.setColour (filled ? panel.brighter (highlighted ? 0.15f : 0.0f) : background);
    g.fillRoundedRectangle (area, 6.0f);
    const auto active = problem.isEmpty() && ! bypassed;
    g.setColour (hasKeyboardFocus (false) ? look::text : ! filled ? panel : active ? fox : faint);
    g.drawRoundedRectangle (area, 6.0f, hasKeyboardFocus (false) ? 2.0f : 1.2f);

    auto inner = getLocalBounds().reduced (5, 8);
    g.setColour (faint);
    g.setFont (font (12.0f));
    g.drawText (juce::String (index + 1), inner.removeFromTop (16), juce::Justification::centred);
    const auto below = inner.removeFromBottom (30);
    if (problem.isNotEmpty())
        g.setColour (fox);
    g.drawFittedText (problem.isNotEmpty() ? problem : maker, below, juce::Justification::centred, 2, 0.95f);
    g.setColour (active ? look::text : faint);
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
      totalAttachment (p.apvts, "bypass", totalBypass), timerAttachment (p.apvts, "timer", timer),
      countAttachment (p.apvts, "timerCount", timerCount),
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

        auto* bypass = bypassButtons.add (new juce::TextButton ("Umgehen"));
        auto* attachment = bypassAttachments.add (new juce::ParameterAttachment (*p.apvts.getParameter ("bypass" + juce::String (i + 1)),
            [this, bypass] (float value)
            {
                bypass->setToggleState (value > 0.5f, juce::dontSendNotification);
                showBypass();
            }));
        bypass->onClick = [bypass, attachment] { attachment->setValueAsCompleteGesture (bypass->getToggleState() ? 0.0f : 1.0f); };
        bypass->setTooltip ("Diesen Platz umgehen");
        bypass->setTitle ("Platz " + juce::String (i + 1) + " umgehen");
        attachment->sendInitialUpdate();

        auto* lock = lockButtons.add (new juce::TextButton());
        lock->onClick = [this, i]
        {
            if (i < (int) processor.slots().size())
                processor.setLock (i, (Lock) ((processor.slots()[(size_t) i]->lock + 1) % 4));
        };
        lock->setTooltip (utf8 ("Fixieren: bleibt beim Würfeln samt Reglern erhalten, am selben Ort, am Anfang oder am Ende"));

        bypass->setColour (juce::TextButton::buttonOnColourId, text);
        for (auto* small : { bypass, lock })
            addChildComponent (small);
    }

    for (auto* b : { &totalBypass, &timer })
    {
        b->setClickingTogglesState (true);
        addAndMakeVisible (b);
    }
    totalBypass.setColour (juce::TextButton::buttonOnColourId, text);
    totalBypass.onStateChange = [this] { showBypass(); };
    timer.onStateChange = [this] { showTimer(); };
    timer.setTooltip (utf8 ("Würfelt von selbst im eingestellten Abstand"));
    timerLabel.setText ("alle", juce::dontSendNotification);
    timerLabel.setFont (font (15.0f));
    timerLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (timerLabel);
    timerUnit.addItemList ({ "Takte", "Sekunden" }, 1);
    timerTarget.addItemList ({ utf8 ("Kette würfeln"), utf8 ("Nur Regler") }, 1);
    timerUnit.setTitle ("Timer-Einheit");
    timerTarget.setTitle ("Timer-Ziel");
    timerUnit.setTooltip (utf8 ("Takte zählen nur während der Wiedergabe"));
    for (auto* box : { &timerUnit, &timerTarget })
        addAndMakeVisible (box);
    style (timerCount);
    timerCount.setTitle ("Timer-Abstand");
    addAndMakeVisible (timerCount);
    unitAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "timerUnit", timerUnit);
    targetAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "timerTarget", timerTarget);

    rollButton.setButtonText (utf8 ("Kette würfeln"));
    rollButton.setColour (juce::TextButton::buttonColourId, fox);
    rollButton.setColour (juce::TextButton::textColourOffId, background);
    rollButton.onClick = [this] { processor.roll(); };
    addAndMakeVisible (rollButton);

    parametersButton.setButtonText (utf8 ("Nur Regler würfeln"));
    parametersButton.onClick = [this] { processor.rollParameters(); };
    addAndMakeVisible (parametersButton);

    lengthLabel.setText (utf8 ("Effekte höchstens"), juce::dontSendNotification);
    repeatsLabel.setText (utf8 ("Derselbe höchstens"), juce::dontSendNotification);
    strengthLabel.setText (utf8 ("Stärke in %"), juce::dontSendNotification);
    strength.setTooltip ("100 = Regler komplett neu, weniger = Variation um die aktuellen Werte");
    for (auto [slider, label] : { std::pair { &maxLength, &lengthLabel }, { &maxRepeats, &repeatsLabel }, { &strength, &strengthLabel } })
    {
        style (*slider);
        slider->setTitle (label->getText());
        addAndMakeVisible (slider);
        label->setFont (font (15.0f));
        addAndMakeVisible (label);
    }

    status.setFont (font (14.0f));
    status.setMinimumHorizontalScale (1.0f);
    addAndMakeVisible (status);

    processor.addChangeListener (this);
    processor.pool.addChangeListener (this);
    refresh();
    showBypass();
    showTimer();
}

ChainView::~ChainView()
{
    processor.removeChangeListener (this);
    processor.pool.removeChangeListener (this);
}

void ChainView::showBypass()
{
    for (int i = 0; i < bypassButtons.size(); ++i)
        buttons[i]->setBypassed (bypassButtons[i]->getToggleState() || totalBypass.getToggleState());
}

// Ausgeschaltet bleibt der Timer einstellbar, tritt aber zurück.
void ChainView::showTimer()
{
    for (auto* c : std::initializer_list<juce::Component*> { &timerTarget, &timerLabel, &timerCount, &timerUnit })
        c->setAlpha (timer.getToggleState() ? 1.0f : 0.5f);
}

void ChainView::refresh()
{
    const auto& slots = processor.slots();
    for (int i = 0; i < buttons.size(); ++i)
    {
        const auto* slot = i < (int) slots.size() ? slots[(size_t) i].get() : nullptr;
        buttons[i]->show (slot);
        bypassButtons[i]->setVisible (slot != nullptr);
        lockButtons[i]->setVisible (slot != nullptr);
        if (slot != nullptr)
        {
            const juce::StringArray names { "frei", "Ort", "Anfang", "Ende" };
            lockButtons[i]->setButtonText (names[slot->lock]);
            lockButtons[i]->setTitle ("Fixierung Platz " + juce::String (i + 1) + ": " + names[slot->lock]);
            lockButtons[i]->setToggleState (slot->lock != unlocked, juce::dontSendNotification);
        }
    }

    rollButton.setEnabled (! processor.isLoading());
    parametersButton.setEnabled (! processor.isLoading() && ! slots.empty());

    auto line = processor.status();
    const auto chaosOn = stages[2]->getToggleState();
    status.setColour (juce::Label::textColourId, chaosOn ? fox : line.isNotEmpty() ? text : faint);
    if (chaosOn)
        line << (line.isEmpty() ? "" : ". ") << utf8 ("Chaos läuft ohne Limiter und kann sehr laut werden.");
    else if (line.isEmpty())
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
    area.removeFromBottom (10);
    auto timing = area.removeFromBottom (28);
    timer.setBounds (timing.removeFromLeft (80));
    timing.removeFromLeft (8);
    timerTarget.setBounds (timing.removeFromLeft (140));
    timing.removeFromLeft (8);
    timerLabel.setBounds (timing.removeFromLeft (40));
    timerUnit.setBounds (timing.removeFromRight (110));
    timing.removeFromRight (8);
    timerCount.setBounds (timing);
    area.removeFromBottom (8);
    auto line = area.removeFromBottom (28);
    totalBypass.setBounds (line.removeFromRight (130));
    status.setBounds (line);
    area.removeFromBottom (8);

    const auto gap = 6;
    const auto width = (area.getWidth() - gap * (buttons.size() - 1)) / buttons.size();
    for (int i = 0; i < buttons.size(); ++i)
    {
        auto column = area.removeFromLeft (width);
        area.removeFromLeft (gap);
        lockButtons[i]->setBounds (column.removeFromBottom (26));
        column.removeFromBottom (4);
        bypassButtons[i]->setBounds (column.removeFromBottom (26));
        column.removeFromBottom (4);
        buttons[i]->setBounds (column);
    }
}

// ---------- Fenster ----------
KumihoEditor::KumihoEditor (KumihoProcessor& p)
    : AudioProcessorEditor (p), kumiho (p), chainView (p), poolView (p.pool)
{
    chainTab.setButtonText ("Kette");
    poolTab.setButtonText ("Effekte");
    chainTab.onClick = [this] { showPool (false); };
    poolTab.onClick  = [this] { showPool (true); };
    chainTab.setConnectedEdges (juce::Button::ConnectedOnRight);
    poolTab.setConnectedEdges (juce::Button::ConnectedOnLeft);
    for (auto* b : { &chainTab, &poolTab })
        addAndMakeVisible (b);
    addChildComponent (chainView);
    addChildComponent (poolView);
    setLookAndFeel (&style);   // erst jetzt, sonst erfahren die Kinder nichts davon
    showPool (p.slots().empty() && p.pool.effects().empty());   // beim ersten Start gleich zum Scan

    const auto width = p.editorWidth.load(), height = p.editorHeight.load();   // resized() überschreibt sie
    setResizable (true, true);
    setResizeLimits (780, 460, 1400, 1000);
    setSize (juce::jlimit (780, 1400, width), juce::jlimit (460, 1000, height));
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
    kumiho.editorWidth = getWidth();
    kumiho.editorHeight = getHeight();
}
