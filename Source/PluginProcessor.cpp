#include "PluginEditor.h"

namespace
{
    juce::AudioProcessorValueTreeState::ParameterLayout parameters()
    {
        return { std::make_unique<juce::AudioParameterInt> (juce::ParameterID ("maxLength", 1), juce::String::fromUTF8 ("Länge max"), 1, KumihoProcessor::maxSlots, 4),
                 std::make_unique<juce::AudioParameterInt> (juce::ParameterID ("maxRepeats", 1), "Wiederholungen max", 1, KumihoProcessor::maxSlots, 1),
                 std::make_unique<juce::AudioParameterInt> (juce::ParameterID ("strength", 1), juce::String::fromUTF8 ("Stärke"), 0, 100, 100),
                 std::make_unique<juce::AudioParameterChoice> (juce::ParameterID ("stage", 1), "Wildheit", juce::StringArray { "Leise", "Wild", "Chaos" }, 0) };
    }
}

juce::AudioProcessor::BusesProperties KumihoProcessor::stereoBuses()
{
    return BusesProperties().withInput ("Eingang", juce::AudioChannelSet::stereo())
                            .withOutput ("Ausgang", juce::AudioChannelSet::stereo());
}

KumihoProcessor::KumihoProcessor()
    : AudioProcessor (stereoBuses()), sharedPool (std::in_place), pool (**sharedPool), apvts (*this, nullptr, "PARAMETER", parameters()),
      stageValue (apvts.getRawParameterValue ("stage"))
{
    startTimerHz (30);
}

KumihoProcessor::KumihoProcessor (PluginPool& p)
    : AudioProcessor (stereoBuses()), pool (p), apvts (*this, nullptr, "PARAMETER", parameters()),
      stageValue (apvts.getRawParameterValue ("stage"))
{
    startTimerHz (30);
}

KumihoProcessor::~KumihoProcessor()
{
    stopTimer();
}

bool KumihoProcessor::isBusesLayoutSupported (const BusesLayout& layout) const
{
    return layout.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && layout.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

// ---------- Würfeln und Laden (Message-Thread) ----------
void KumihoProcessor::roll()
{
    if (isLoading() || busy)
        return;

    auto effects = pool.effects();
    std::erase_if (effects, [this] (const auto& d) { return ! pool.isOn (d); });

    if (effects.empty())
        message = juce::String::fromUTF8 ("Keine Effekte zum Würfeln: erst scannen oder welche anhaken");
    else
    {
        const auto longest = (int) apvts.getRawParameterValue ("maxLength")->load();
        const auto repeats = (int) apvts.getRawParameterValue ("maxRepeats")->load();
        for (auto i : pickEffects ((int) effects.size(), 1 + random.nextInt (longest), repeats, random))
            waiting.push_back (effects[(size_t) i]);
        message.clear();
        building = std::make_unique<Chain>();
        rolledStage = stage();
    }
    sendChangeMessage();
}

void KumihoProcessor::rollParameters()
{
    if (isLoading() || busy)
        return;

    rolledStage = stage();
    int count = 0;
    for (auto& slot : playing->slots)
    {
        slot->silenceRetries = 0;
        count += slot->randomize (rolledStage, strength(), random);
    }
    if (! playing->slots.empty())
        message = juce::String (count) + juce::String::fromUTF8 (" Regler neu gewürfelt");
    sendChangeMessage();
}

juce::String KumihoProcessor::status() const
{
    if (isLoading() && ! waiting.empty())
        return juce::String::fromUTF8 ("Lade ") + waiting.front().name + " (noch " + juce::String ((int) waiting.size()) + ")";
    return message;
}

void KumihoProcessor::timerCallback()
{
    if (busy)
        return;

    if (! isLoading() && stage() != rolledStage)
        rollParameters();

    const juce::ScopedValueSetter<bool> loading (busy, true);

    if (! playing->ready)
        playing->prepare (rate, blockSize);

    if (const juce::ScopedLock sl (restoreLock); ! restoring.isEmpty())
        restore();
    else if (building != nullptr)
        loadNext();

    if (fadingOut != nullptr && fadePosition >= fadeLength)
    {
        std::unique_ptr<Chain> finished;
        {
            const juce::ScopedLock sl (getCallbackLock());
            finished = std::move (fadingOut);
        }
    }

    guard();
    updateLatency();
}

// Markiert Effekte mit ungültigem Ton. Stumme bekommen dreimal neue Regler, danach werden sie übergangen.
void KumihoProcessor::guard()
{
    for (auto& slot : playing->slots)
    {
        if (slot->skipped)
        {
            if (slot->problem.isNotEmpty())
                continue;
            slot->skip (juce::String::fromUTF8 ("ungültiger Ton"));
        }
        else if (stage() == chaos || ! slot->isSilent() || slot->hasWindow())   // bei offenem Fenster hat der Nutzer das Wort
            continue;
        else if (slot->silenceRetries++ < 3)
            slot->randomize (stage(), 1.0f, random);
        else
            slot->skip ("stumm");

        sendChangeMessage();
    }
}

// Ein Effekt pro Aufruf, damit die Oberfläche der DAW dazwischen reagieren kann.
void KumihoProcessor::loadNext()
{
    if (! waiting.empty())
    {
        const auto next = waiting.front();
        auto slot = Slot::load (next, {}, pool, rate, blockSize);

        waiting.erase (waiting.begin());
        if (slot->plugin != nullptr)
        {
            slot->randomize (rolledStage, strength(), random);
            building->slots.push_back (std::move (slot));
        }
        else
        {
            pool.block (next, slot->problem);
            message = next.name + ": " + slot->problem + ", ab jetzt gesperrt";
        }
    }

    if (waiting.empty())
    {
        auto finished = std::move (building);
        if (! finished->slots.empty())
            install (std::move (finished));
    }
    sendChangeMessage();
}

void KumihoProcessor::install (std::unique_ptr<Chain> next)
{
    next->prepare (rate, blockSize);
    closeWindows();

    std::unique_ptr<Chain> old;
    {
        const juce::ScopedLock sl (getCallbackLock());
        old = std::move (fadingOut);
        fadingOut = std::move (playing);
        playing = std::move (next);
        fadePosition = 0;
    }
    updateLatency();
    sendChangeMessage();
}

void KumihoProcessor::updateLatency()
{
    if (const auto latency = playing->latency(); latency != getLatencySamples())
        setLatencySamples (latency);
}

void KumihoProcessor::closeWindows()
{
    for (auto& slot : playing->slots)
        slot->closeWindow();
}

// ---------- Audio ----------
void KumihoProcessor::prepareToPlay (double sampleRate, int maximumBlockSize)
{
    rate = sampleRate;
    blockSize = juce::jmax (1, maximumBlockSize);

    const juce::ScopedLock sl (getCallbackLock());
    fadeBuffer.setSize (2, blockSize);
    fadeLength = juce::jmax (1, (int) (sampleRate * 0.05));
    fadePosition = fadeLength.load();   // laufende Überblendung beenden

    if (juce::MessageManager::existsAndIsCurrentThread())
        playing->prepare (rate, blockSize);
    else
        playing->ready = false;   // der Timer holt es auf dem Message-Thread nach
}

void KumihoProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    const juce::ScopedNoDenormals noDenormals;
    const juce::ScopedLock sl (getCallbackLock());

    if (playing->slots.empty() && fadingOut == nullptr)
        return;

    processChains (buffer);
    if (stage() != chaos)
        limit (buffer);
}

// Hält Spitzen bei höchstens 0 dBFS. Sofort beim Anstieg, deshalb ohne Latenz; darunter bleibt der Ton unberührt.
void KumihoProcessor::limit (juce::AudioBuffer<float>& buffer)
{
    const auto release = (float) std::exp (-1.0 / (0.1 * rate));
    auto* left = buffer.getWritePointer (0);
    auto* right = buffer.getWritePointer (1);

    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        const auto peak = juce::jmax (std::abs (left[i]), std::abs (right[i]));
        limiterGain = 1.0f - (1.0f - limiterGain) * release;
        if (peak * limiterGain > 1.0f)
            limiterGain = 1.0f / peak;
        left[i]  = juce::jlimit (-1.0f, 1.0f, left[i] * limiterGain);
        right[i] = juce::jlimit (-1.0f, 1.0f, right[i] * limiterGain);
    }
}

void KumihoProcessor::processChains (juce::AudioBuffer<float>& buffer)
{
    const auto samples = buffer.getNumSamples();
    const auto length = fadeLength.load();

    if (fadingOut == nullptr || fadePosition >= length || samples > fadeBuffer.getNumSamples())
    {
        fadePosition = length;
        playing->process (buffer, getPlayHead());
        return;
    }

    juce::AudioBuffer<float> old (fadeBuffer.getArrayOfWritePointers(), 2, samples);
    for (int ch = 0; ch < 2; ++ch)
        old.copyFrom (ch, 0, buffer, ch, 0, samples);

    fadingOut->process (old, getPlayHead());
    playing->process (buffer, getPlayHead());

    const auto start = fadePosition.load();
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < samples; ++i)
        {
            const auto mix = juce::jmin (1.0f, (float) (start + i) / (float) length);
            buffer.setSample (ch, i, old.getSample (ch, i) * (1.0f - mix) + buffer.getSample (ch, i) * mix);
        }
    fadePosition = start + samples;
}

// ---------- Projekt speichern und laden ----------
void KumihoProcessor::getStateInformation (juce::MemoryBlock& data)
{
    {
        const juce::ScopedLock sl (restoreLock);
        if (! restoring.isEmpty())
        {
            data = restoring;
            return;
        }
    }

    juce::XmlElement xml ("KUMIHO");
    xml.addChildElement (apvts.copyState().createXml().release());
    for (const auto& slot : playing->slots)
    {
        auto* e = xml.createNewChildElement ("SLOT");
        e->setAttribute ("state", slot->state().toBase64Encoding());
        if (slot->skipped)
            e->setAttribute ("skipped", slot->problem);
        e->addChildElement (slot->description.createXml().release());
    }
    copyXmlToBinary (xml, data);
}

void KumihoProcessor::setStateInformation (const void* data, int size)
{
    if (const auto xml = getXmlFromBinary (data, size); xml == nullptr || ! xml->hasTagName ("KUMIHO"))
        return;

    const juce::ScopedLock sl (restoreLock);
    restoring.replaceAll (data, (size_t) size);

    if (! busy && juce::MessageManager::existsAndIsCurrentThread())
    {
        const juce::ScopedValueSetter<bool> guard (busy, true);
        restore();
    }   // sonst übernimmt der Timer
}

// Lädt am Stück, damit das Projekt sofort vollständig ist (z. B. vor einem Export).
void KumihoProcessor::restore()
{
    const auto xml = getXmlFromBinary (restoring.getData(), (int) restoring.getSize());
    waiting.clear();
    building.reset();
    message.clear();

    if (auto* values = xml->getChildByName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*values));
    rolledStage = stage();   // das Projekt bringt seine Regler mit, nichts neu würfeln

    auto chain = std::make_unique<Chain>();
    for (auto* e : xml->getChildWithTagNameIterator ("SLOT"))
    {
        juce::PluginDescription description;
        juce::MemoryBlock state;
        if ((int) chain->slots.size() < maxSlots && e->getFirstChildElement() != nullptr
            && description.loadFromXml (*e->getFirstChildElement()) && state.fromBase64Encoding (e->getStringAttribute ("state")))
        {
            chain->slots.push_back (Slot::load (description, state, pool, rate, blockSize));
            if (const auto reason = e->getStringAttribute ("skipped"); reason.isNotEmpty() && chain->slots.back()->plugin != nullptr)
                chain->slots.back()->skip (reason);
        }
    }
    restoring.reset();
    install (std::move (chain));
}

juce::AudioProcessorEditor* KumihoProcessor::createEditor() { return new KumihoEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KumihoProcessor(); }
