#include "Chain.h"

namespace
{
    // Fenster eines geladenen Effekts; gehört dem Platz und meldet sich beim Schließen dort ab.
    struct PluginWindow final : juce::DocumentWindow
    {
        PluginWindow (Slot& slot, std::unique_ptr<juce::DocumentWindow>& ownerToUse)
            : DocumentWindow (slot.description.name, juce::Colours::black, closeButton), owner (ownerToUse)
        {
            auto* editor = slot.plugin->hasEditor() ? slot.plugin->createEditorAndMakeActive() : nullptr;
            if (editor == nullptr)
            {
                editor = new juce::GenericAudioProcessorEditor (*slot.plugin);   // einfache Reglerliste
                editor->setSize (420, 500);
            }
            setUsingNativeTitleBar (true);
            setContentOwned (editor, true);
            setResizable (editor->isResizable(), false);
            setAlwaysOnTop (true);   // sonst verschwindet es beim ersten Klick hinter der DAW
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        void closeButtonPressed() override { owner.reset(); }

        std::unique_ptr<juce::DocumentWindow>& owner;
    };

    // Hauptein- und -ausgang auf Stereo, Nebeneingänge (Sidechain) aus. Manche Effekte erlauben das
    // nicht; dann reicht es, wenn die Hauptbusse mindestens zwei Kanäle haben.
    bool makeStereo (juce::AudioPluginInstance& plugin)
    {
        auto layout = plugin.getBusesLayout();
        for (auto* buses : { &layout.inputBuses, &layout.outputBuses })
            for (int i = 0; i < buses->size(); ++i)
                buses->set (i, i == 0 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled());

        return plugin.setBusesLayout (layout)
            || (plugin.getMainBusNumInputChannels() >= 2 && plugin.getMainBusNumOutputChannels() >= 2);
    }
}

std::unique_ptr<Slot> Slot::load (const juce::PluginDescription& wanted, const juce::MemoryBlock& state,
                                  PluginPool& pool, double sampleRate, int blockSize)
{
    auto slot = std::make_unique<Slot>();
    slot->description = pool.locate (wanted);
    slot->savedState = state;

    if (pool.isBlocked (slot->description))
    {
        slot->problem = "gesperrt";
        return slot;
    }
    if (! juce::File (slot->description.fileOrIdentifier).exists())
    {
        slot->problem = "fehlt";
        return slot;
    }

    const PluginPool::LoadingMark mark (pool, slot->description);   // überlebt einen Absturz beim Laden
    juce::String error;
    slot->plugin = juce::VST3PluginFormat().createInstanceFromDescription (slot->description, sampleRate, blockSize, error);

    if (slot->plugin == nullptr)
        slot->problem = juce::String::fromUTF8 ("lädt nicht");
    else if (! makeStereo (*slot->plugin))
    {
        slot->plugin.reset();
        slot->problem = "kein Stereo";
    }
    else
    {
        if (! state.isEmpty())
            slot->plugin->setStateInformation (state.getData(), (int) state.getSize());
        slot->prepare (sampleRate, blockSize);
    }
    return slot;
}

juce::MemoryBlock Slot::state() const
{
    if (plugin == nullptr)
        return savedState;

    juce::MemoryBlock block;
    plugin->getStateInformation (block);
    return block;
}

void Slot::openWindow()
{
    if (window != nullptr)      window->toFront (true);
    else if (plugin != nullptr) window = std::make_unique<PluginWindow> (*this, window);
}

void Slot::prepare (double sampleRate, int blockSize)
{
    if (plugin == nullptr)
        return;

    rate = sampleRate;
    plugin->prepareToPlay (sampleRate, blockSize);
    work.setSize (juce::jmax (2, plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels()), blockSize);
}

int Slot::randomize (Stage stage, float strength, juce::Random& random)
{
    if (plugin == nullptr)
        return 0;

    int count = 0;
    for (auto* p : plugin->getParameters())
    {
        const auto name = p->getName (100);
        if (! p->isAutomatable() || p == plugin->getBypassParameter() || ! isSoundParameter (name))
            continue;

        p->setValue (rollValue ({ name, p->getValue(), p->getDefaultValue(), p->isDiscrete() ? p->getNumSteps() : 0 },
                                strength, stage, random));
        ++count;
    }

    const juce::ScopedLock sl (plugin->getCallbackLock());
    if (skipped)
    {
        plugin->reset();   // ungültige Werte können sonst im Effekt hängen bleiben
        problem.clear();
        skipped = false;
    }
    output = {};
    silentSamples = 0;
    watchedSamples = (int) (rate * 10.0);
    return count;
}

void Slot::skip (const juce::String& reason)
{
    problem = reason;
    skipped = true;
}

void Slot::process (juce::AudioBuffer<float>& stereo, juce::AudioPlayHead* playHead)
{
    if (plugin == nullptr || skipped)
        return;

    const auto samples = stereo.getNumSamples();
    juce::AudioBuffer<float> block (work.getArrayOfWritePointers(), work.getNumChannels(), samples);
    for (int ch = 0; ch < block.getNumChannels(); ++ch)
    {
        if (ch < 2) block.copyFrom (ch, 0, stereo, ch, 0, samples);
        else        block.clear (ch, 0, samples);
    }
    midi.clear();

    {
        const juce::ScopedLock sl (plugin->getCallbackLock());
        if (plugin->isSuspended())
            return;
        plugin->setPlayHead (playHead);
        plugin->processBlock (block, midi);
    }

    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < samples; ++i)
            if (! std::isfinite (block.getSample (ch, i)))
            {
                skipped = true;
                return;   // stereo enthält noch das Eingangssignal
            }

    for (int ch = 0; ch < 2; ++ch)
        stereo.copyFrom (ch, 0, block, ch, 0, samples);
}

float Slot::watch (const juce::AudioBuffer<float>& stereo, float before, float chainInput)
{
    if (plugin == nullptr || skipped)
        return before;

    const juce::ScopedLock sl (plugin->getCallbackLock());   // randomize() setzt die Zähler zurück
    output.push (stereo, rate);

    // Nur werten, wenn vorn etwas Hörbares ankommt und nicht schon ein Platz davor zu leise ist.
    const auto threshold = chainInput * 0.01f;
    if (watchedSamples > 0 && chainInput > 0.001f && before >= threshold)
    {
        const auto samples = stereo.getNumSamples();
        silentSamples = output.level < threshold ? silentSamples + samples : 0;
        watchedSamples -= samples;
    }
    return output.level;
}

void Chain::prepare (double sampleRate, int blockSize)
{
    rate = sampleRate;
    maxBlock = blockSize;
    for (auto& slot : slots)
        slot->prepare (sampleRate, blockSize);
    ready = true;
}

void Chain::process (juce::AudioBuffer<float>& stereo, juce::AudioPlayHead* playHead)
{
    if (! ready)
        return;

    for (int start = 0; start < stereo.getNumSamples(); start += maxBlock)
    {
        juce::AudioBuffer<float> part (stereo.getArrayOfWritePointers(), 2, start,
                                       juce::jmin (maxBlock, stereo.getNumSamples() - start));
        input.push (part, rate);
        auto level = input.level;
        for (auto& slot : slots)
        {
            slot->process (part, playHead);
            level = slot->watch (part, level, input.level);
        }
    }
}

int Chain::latency() const
{
    int total = 0;
    for (const auto& slot : slots)
        if (slot->plugin != nullptr && ! slot->skipped)
            total += slot->plugin->getLatencySamples();
    return total;
}
