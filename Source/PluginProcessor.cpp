#include "PluginEditor.h"

namespace
{
    juce::String bypassId (int slot) { return "bypass" + juce::String (slot + 1); }

    juce::AudioProcessorValueTreeState::ParameterLayout parameters()
    {
        using namespace juce;
        const auto u = [] (const char* s) { return String::fromUTF8 (s); };
        AudioProcessorValueTreeState::ParameterLayout layout;
        // Auslöser: jeder Wechsel auf „An“ würfelt einmal.
        layout.add (std::make_unique<AudioParameterBool> (ParameterID ("roll", 1), u ("Kette würfeln"), false),
                    std::make_unique<AudioParameterBool> (ParameterID ("rollParameters", 1), u ("Regler würfeln"), false),
                    std::make_unique<AudioParameterInt> (ParameterID ("strength", 1), u ("Stärke"), 0, 100, 100),
                    std::make_unique<AudioParameterChoice> (ParameterID ("stage", 1), "Wildheit", StringArray { "Leise", "Wild", "Chaos" }, 0),
                    std::make_unique<AudioParameterBool> (ParameterID ("bypass", 1), "Bypass gesamt", false));
        for (int i = 0; i < KumihoProcessor::maxSlots; ++i)
            layout.add (std::make_unique<AudioParameterBool> (ParameterID (bypassId (i), 1), "Bypass " + String (i + 1), false));
        layout.add (std::make_unique<AudioParameterInt> (ParameterID ("maxLength", 1), u ("Länge max"), 1, KumihoProcessor::maxSlots, 4),
                    std::make_unique<AudioParameterInt> (ParameterID ("maxRepeats", 1), "Wiederholungen max", 1, KumihoProcessor::maxSlots, 1),
                    std::make_unique<AudioParameterBool> (ParameterID ("timer", 1), "Timer", false),
                    std::make_unique<AudioParameterInt> (ParameterID ("timerCount", 1), "Timer Abstand", 1, 64, 4),
                    std::make_unique<AudioParameterChoice> (ParameterID ("timerUnit", 1), "Timer Einheit", StringArray { "Takte", "Sekunden" }, 0),
                    std::make_unique<AudioParameterChoice> (ParameterID ("timerTarget", 1), "Timer Ziel", StringArray { "Kette", "Nur Regler" }, 0));
        return layout;
    }
}

juce::AudioProcessor::BusesProperties KumihoProcessor::stereoBuses()
{
    return BusesProperties().withInput ("Eingang", juce::AudioChannelSet::stereo())
                            .withOutput ("Ausgang", juce::AudioChannelSet::stereo());
}

KumihoProcessor::KumihoProcessor() : KumihoProcessor (nullptr) {}

KumihoProcessor::KumihoProcessor (PluginPool* ownPool)
    : AudioProcessor (stereoBuses()),
      sharedPool (ownPool == nullptr ? std::optional<juce::SharedResourcePointer<PluginPool>> (std::in_place) : std::nullopt),
      pool (ownPool == nullptr ? **sharedPool : *ownPool), apvts (*this, nullptr, "PARAMETER", parameters()),
      stageValue (apvts.getRawParameterValue ("stage")), bypassValue (apvts.getRawParameterValue ("bypass")),
      timerOn (apvts.getRawParameterValue ("timer")), timerUnit (apvts.getRawParameterValue ("timerUnit")),
      timerCount (apvts.getRawParameterValue ("timerCount"))
{
    for (int i = 0; i < maxSlots; ++i)
        slotBypass[(size_t) i] = apvts.getRawParameterValue (bypassId (i));
    for (auto* id : { "roll", "rollParameters" })
        apvts.addParameterListener (id, this);
    startTimerHz (30);
}

KumihoProcessor::~KumihoProcessor()
{
    stopTimer();
    for (auto* id : { "roll", "rollParameters" })
        apvts.removeParameterListener (id, this);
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

    // Fixierte Effekte zählen bei Länge und Wiederholungen mit.
    std::vector<Lock> locks;
    std::vector<int> used (effects.size());
    for (const auto& slot : playing->slots)
    {
        locks.push_back (slot->lock);
        for (size_t i = 0; i < effects.size(); ++i)
            used[i] += slot->lock != unlocked && effects[i].isDuplicateOf (slot->description);
    }
    const auto locked = (int) std::count_if (locks.begin(), locks.end(), [] (auto l) { return l != unlocked; });
    const auto free = (int) apvts.getRawParameterValue ("maxLength")->load() - locked;
    const auto repeats = (int) apvts.getRawParameterValue ("maxRepeats")->load();

    if (effects.empty())
        message = juce::String::fromUTF8 ("Keine Effekte zum Würfeln: erst scannen oder welche anhaken");
    else if (free < 1)
        message = juce::String::fromUTF8 ("Kein Platz frei: Fixierung lösen oder mehr Effekte erlauben");
    else if (const auto picked = pickEffects (used, 1 + random.nextInt (free), repeats, random); picked.empty())
        message = juce::String::fromUTF8 ("Kein Effekt übrig: mehr Wiederholungen erlauben oder Fixierung lösen");
    else
    {
        size_t next = 0;
        for (auto from : planLayout (locks, (int) picked.size()))
            waiting.push_back ({ from >= 0 ? playing->slots[(size_t) from]->description : effects[(size_t) picked[next++]], from });
        origins.clear();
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
        if (slot->lock != unlocked)
            continue;
        slot->silenceRetries = 0;
        count += slot->randomize (rolledStage, strength(), random);
    }
    if (count > 0)
        projectChanged();
    if (! playing->slots.empty())
        message = juce::String (count) + juce::String::fromUTF8 (" Regler neu gewürfelt");
    sendChangeMessage();
}

void KumihoProcessor::setLock (int slot, Lock lock)
{
    if (juce::isPositiveAndBelow (slot, (int) playing->slots.size()))
        playing->slots[(size_t) slot]->lock = lock;
    projectChanged();
    sendChangeMessage();
}

// Sagt der DAW, dass es etwas zu speichern gibt.
void KumihoProcessor::projectChanged()
{
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

// ---------- Automation und Timer ----------
void KumihoProcessor::parameterChanged (const juce::String& id, float value)
{
    if (value > 0.5f)
        (id == "roll" ? rollDue : parametersDue) = true;   // der Timer würfelt auf dem Message-Thread
}

bool KumihoProcessor::timerStep()
{
    const auto now = juce::Time::getMillisecondCounter();
    const auto bars = barsDue.exchange (false);
    if (*timerOn < 0.5f || *timerUnit < 0.5f)
    {
        lastTick = now;
        return bars && *timerOn > 0.5f;
    }
    if (now - lastTick < (juce::uint32) (*timerCount * 1000.0f))
        return false;
    lastTick = now;
    return true;
}

// Zählt Taktwechsel während der Wiedergabe. Ein Rücksprung (Loop) zählt auch, sonst stünde der Timer in kurzen Loops still.
void KumihoProcessor::countBars()
{
    auto* host = getPlayHead();
    const auto position = host != nullptr ? host->getPosition() : juce::nullopt;
    const auto quarters = position && position->getIsPlaying() ? position->getPpqPosition() : juce::nullopt;
    if (! quarters || *timerOn < 0.5f || *timerUnit > 0.5f)
    {
        lastPosition.reset();
        barsPassed = 0;
        return;
    }

    const auto signature = position->getTimeSignature().orFallback (juce::AudioPlayHead::TimeSignature { 4, 4 });
    const auto length = 4.0 * juce::jmax (1, signature.numerator) / juce::jmax (1, signature.denominator);
    if (lastPosition && (*quarters < *lastPosition || std::floor (*quarters / length) != std::floor (*lastPosition / length))
        && ++barsPassed >= (int) *timerCount)
    {
        barsPassed = 0;
        barsDue = true;
    }
    lastPosition = *quarters;
}

juce::String KumihoProcessor::status() const
{
    if (isLoading() && ! waiting.empty())
        return juce::String::fromUTF8 ("Lade ") + waiting.front().description.name + " (noch " + juce::String ((int) waiting.size()) + ")";
    return message;
}

void KumihoProcessor::timerCallback()
{
    if (busy)
        return;

    // Lädt gerade eine Kette, fällt der Schritt aus.
    const auto step = timerStep();
    const auto stepChain = step && apvts.getRawParameterValue ("timerTarget")->load() < 0.5f;
    const auto rollNow = rollDue.exchange (false) || stepChain;
    const auto parametersNow = parametersDue.exchange (false) || (step && ! stepChain);
    if (rollNow)
        roll();
    else if (parametersNow || (! isLoading() && stage() != rolledStage))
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
        else if (slot->lock != unlocked || stage() == chaos || ! slot->isSilent() || slot->hasWindow())   // bei offenem Fenster hat der Nutzer das Wort
            continue;
        else if (slot->silenceRetries++ < 3)
            slot->randomize (stage(), 1.0f, random);
        else
            slot->skip ("stumm");

        sendChangeMessage();
    }
}

// Ein Effekt pro Aufruf, damit die Oberfläche der DAW dazwischen reagieren kann.
// Auch fixierte Effekte laden neu: Der alte muss noch spielen, bis übergeblendet ist.
void KumihoProcessor::loadNext()
{
    const auto next = waiting.front();
    const auto* locked = next.from >= 0 ? playing->slots[(size_t) next.from].get() : nullptr;
    auto slot = Slot::load (next.description, locked != nullptr ? locked->state() : juce::MemoryBlock(), pool, rate, blockSize);
    waiting.erase (waiting.begin());

    if (locked != nullptr)
    {
        slot->lock = locked->lock;
        if (locked->skipped && slot->plugin != nullptr)
            slot->skip (locked->problem);
    }
    else if (slot->plugin != nullptr)
        slot->randomize (rolledStage, strength(), random);
    else
    {
        pool.block (next.description, slot->problem);
        message = next.description.name + ": " + slot->problem + ", ab jetzt gesperrt";
        slot.reset();
    }

    if (slot != nullptr)
    {
        building->slots.push_back (std::move (slot));
        origins.push_back (next.from);
    }
    if (waiting.empty())
        finishRoll();
    sendChangeMessage();
}

void KumihoProcessor::finishRoll()
{
    auto finished = std::move (building);
    if (finished->slots.empty())
        return;

    // Der Bypass gehört zum Platz; nur mit einem fixierten Effekt wandert er mit.
    std::array<bool, maxSlots> before, after;
    for (size_t i = 0; i < before.size(); ++i)
        before[i] = *slotBypass[i] > 0.5f;
    after = before;
    for (size_t i = 0; i < origins.size(); ++i)
        if (origins[i] >= 0 && origins[i] != (int) i)
            after[(size_t) origins[i]] = false;
    for (size_t i = 0; i < origins.size(); ++i)
        if (origins[i] >= 0)
            after[i] = before[(size_t) origins[i]];
    for (size_t i = 0; i < before.size(); ++i)
        if (after[i] != before[i])
            apvts.getParameter (bypassId ((int) i))->setValueNotifyingHost (after[i] ? 1.0f : 0.0f);

    install (std::move (finished));
    projectChanged();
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
    totalBypass.prepare (rate, blockSize);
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

    countBars();

    totalBypass.push (buffer);
    if (! playing->slots.empty() || fadingOut != nullptr)
    {
        processChains (buffer);
        if (stage() != chaos)
            limit (buffer);
    }
    totalBypass.mix (buffer, getLatencySamples(), *bypassValue > 0.5f);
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
        playing->process (buffer, getPlayHead(), slotBypass);
        return;
    }

    juce::AudioBuffer<float> old (fadeBuffer.getArrayOfWritePointers(), 2, samples);
    for (int ch = 0; ch < 2; ++ch)
        old.copyFrom (ch, 0, buffer, ch, 0, samples);

    fadingOut->process (old, getPlayHead(), slotBypass);
    playing->process (buffer, getPlayHead(), slotBypass);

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
    xml.setAttribute ("width", editorWidth.load());
    xml.setAttribute ("height", editorHeight.load());
    xml.addChildElement (apvts.copyState().createXml().release());
    for (const auto& slot : playing->slots)
    {
        auto* e = xml.createNewChildElement ("SLOT");
        e->setAttribute ("state", slot->state().toBase64Encoding());
        e->setAttribute ("lock", (int) slot->lock);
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

    editorWidth = xml->getIntAttribute ("width", editorWidth);
    editorHeight = xml->getIntAttribute ("height", editorHeight);
    if (auto* values = xml->getChildByName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*values));
    rolledStage = stage();   // das Projekt bringt seine Regler mit, nichts neu würfeln
    rollDue = parametersDue = false;

    auto chain = std::make_unique<Chain>();
    for (auto* e : xml->getChildWithTagNameIterator ("SLOT"))
    {
        juce::PluginDescription description;
        juce::MemoryBlock state;
        if ((int) chain->slots.size() < maxSlots && e->getFirstChildElement() != nullptr
            && description.loadFromXml (*e->getFirstChildElement()) && state.fromBase64Encoding (e->getStringAttribute ("state")))
        {
            chain->slots.push_back (Slot::load (description, state, pool, rate, blockSize));
            chain->slots.back()->lock = (Lock) juce::jlimit (0, 3, e->getIntAttribute ("lock"));
            if (const auto reason = e->getStringAttribute ("skipped"); reason.isNotEmpty() && chain->slots.back()->plugin != nullptr)
                chain->slots.back()->skip (reason);
        }
    }
    restoring.reset();
    install (std::move (chain));
}

juce::AudioProcessorEditor* KumihoProcessor::createEditor() { return new KumihoEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KumihoProcessor(); }
