#include "Chain.h"
#include <numeric>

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

    plugin->prepareToPlay (sampleRate, blockSize);
    work.setSize (juce::jmax (2, plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels()), blockSize);
}

void Slot::process (juce::AudioBuffer<float>& stereo, juce::AudioPlayHead* playHead)
{
    if (plugin == nullptr || invalidOutput)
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
                invalidOutput = true;
                return;   // stereo enthält noch das Eingangssignal
            }

    for (int ch = 0; ch < 2; ++ch)
        stereo.copyFrom (ch, 0, block, ch, 0, samples);
}

void Chain::prepare (double sampleRate, int blockSize)
{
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
        for (auto& slot : slots)
            slot->process (part, playHead);
    }
}

int Chain::latency() const
{
    int total = 0;
    for (const auto& slot : slots)
        if (slot->plugin != nullptr && ! slot->invalidOutput)
            total += slot->plugin->getLatencySamples();
    return total;
}

std::vector<int> pickEffects (int poolSize, int n, int maxRepeats, juce::Random& random)
{
    std::vector<int> counts ((size_t) poolSize), free ((size_t) poolSize), result;
    std::iota (free.begin(), free.end(), 0);

    while ((int) result.size() < n && ! free.empty())   // Pool erschöpft: Kette wird kürzer
    {
        const auto at = random.nextInt ((int) free.size());
        const auto effect = free[(size_t) at];
        result.push_back (effect);
        if (++counts[(size_t) effect] >= maxRepeats)
            free.erase (free.begin() + at);
    }
    return result;
}
