#include "PluginPool.h"

static juce::String utf8 (const char* s) { return juce::String::fromUTF8 (s); }

static juce::File besideThisBinary (const juce::String& name)
{
    return juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile (name);
}

// Ein .vst3 ist eine DLL oder ein Ordner; beim Ordner zählt das Datum der DLL darin.
static juce::int64 modificationTime (const juce::File& file)
{
    const auto inner = file.getChildFile ("Contents/x86_64-win").getChildFile (file.getFileName());
    return (inner.existsAsFile() ? inner : file).getLastModificationTime().toMilliseconds();
}

static bool isUsableEffect (const juce::PluginDescription& d)
{
    if (d.isInstrument || d.name == "Kumiho")
        return false;

    // Aus einer moduleinfo.json kennt JUCE die Kanäle nicht (0/0); dann entscheidet die Kategorie.
    if (d.numInputChannels == 0 && d.numOutputChannels == 0)
        return d.category.containsIgnoreCase ("Fx");

    return d.numInputChannels >= 2 && d.numOutputChannels >= 2;
}

PluginPool::PluginPool()
    : PluginPool (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Kumiho/pool.xml"),
                  juce::VST3PluginFormatHeadless().getDefaultLocationsToSearch(), 60)
{
}

PluginPool::PluginPool (const juce::File& storageFile, const juce::FileSearchPath& foldersToScan, int timeoutInSeconds)
    : Thread ("Kumiho-Scan"), storage (storageFile), scanner (besideThisBinary ("KumihoScanner.exe")),
      folders (foldersToScan), timeoutSeconds (timeoutInSeconds)
{
    load();
}

PluginPool::~PluginPool()
{
    stopThread (10000);
}

juce::String PluginPool::error() const
{
    return scanner.existsAsFile() ? juce::String() : "KumihoScanner.exe fehlt neben dem Plugin";
}

void PluginPool::startScan (bool retryBlocked)
{
    if (isThreadRunning() || error().isNotEmpty())
        return;

    retry = retryBlocked;
    startThread();
}

PluginPool::Progress PluginPool::progress() const
{
    const juce::ScopedLock sl (lock);
    return state;
}

void PluginPool::run()
{
    auto found = juce::VST3PluginFormatHeadless().searchPathsForPlugins (folders, true, false);
    found.removeDuplicates (true);
    juce::StringArray todo;

    {
        const juce::ScopedLock sl (lock);
        std::erase_if (files, [&] (const auto& f) { return ! found.contains (f.first); });

        for (const auto& path : found)
        {
            const juce::File file (path);
            const auto known = files.find (path);

            if (! file.getFileName().equalsIgnoreCase ("Kumiho.vst3")
                && (known == files.end() || known->second.modified != modificationTime (file)
                    || (retry && known->second.problem.isNotEmpty())))
                todo.add (path);
        }

        state = { 0, todo.size(), {} };
    }

    for (const auto& path : todo)
    {
        {
            const juce::ScopedLock sl (lock);
            state.current = juce::File (path).getFileNameWithoutExtension();
        }
        sendChangeMessage();

        auto entry = scanFile (path);

        if (threadShouldExit())
            return;

        const juce::ScopedLock sl (lock);
        files[path] = std::move (entry);
        ++state.done;
        save();   // nach jeder Datei, damit ein Abbruch nichts verliert
    }

    {
        const juce::ScopedLock sl (lock);
        state.current.clear();
        save();
    }
    sendChangeMessage();
}

PluginPool::Entry PluginPool::scanFile (const juce::String& path)
{
    Entry entry;
    entry.modified = modificationTime (juce::File (path));

    const juce::TemporaryFile result (".xml");
    juce::ChildProcess process;

    if (! process.start ({ scanner.getFullPathName(), path, result.getFile().getFullPathName(), juce::String (timeoutSeconds) }, 0))
    {
        entry.problem = utf8 ("Prüfprogramm startet nicht");
        return entry;
    }

    while (! process.waitForProcessToFinish (50))
        if (threadShouldExit())
        {
            process.kill();
            return entry;
        }

    const auto code = process.getExitCode();
    const auto xml = code == 0 ? juce::parseXML (result.getFile()) : nullptr;

    if (code == 3)
        entry.problem = "antwortet nicht";
    else if (xml == nullptr)
        entry.problem = utf8 ("stürzt ab");
    else if (xml->getNumChildElements() == 0)
        entry.problem = utf8 ("lässt sich nicht öffnen");
    else
        for (auto* child : xml->getChildIterator())
            if (juce::PluginDescription d; d.loadFromXml (*child))
                entry.plugins.push_back (d);

    return entry;
}

std::vector<juce::PluginDescription> PluginPool::effects() const
{
    std::vector<juce::PluginDescription> result;
    {
        const juce::ScopedLock sl (lock);
        for (const auto& [path, entry] : files)
            for (const auto& d : entry.plugins)
                if (isUsableEffect (d))
                    result.push_back (d);
    }
    std::sort (result.begin(), result.end(), [] (const auto& a, const auto& b) { return a.name.compareNatural (b.name) < 0; });
    return result;
}

std::vector<PluginPool::Blocked> PluginPool::blocked() const
{
    const juce::ScopedLock sl (lock);
    std::vector<Blocked> result;
    for (const auto& [path, entry] : files)
        if (entry.problem.isNotEmpty())
            result.push_back ({ path, entry.problem });
    return result;
}

bool PluginPool::isOn (const juce::PluginDescription& d) const
{
    const juce::ScopedLock sl (lock);
    return off.count (d.createIdentifierString()) == 0;
}

void PluginPool::setOn (const std::vector<juce::PluginDescription>& plugins, bool shouldBeOn)
{
    {
        const juce::ScopedLock sl (lock);
        for (const auto& d : plugins)
        {
            if (shouldBeOn) off.erase (d.createIdentifierString());
            else            off.insert (d.createIdentifierString());
        }
        save();
    }
    sendChangeMessage();
}

void PluginPool::load()
{
    const auto xml = juce::parseXMLIfTagMatches (storage, "KUMIHO_POOL");
    if (xml == nullptr)
        return;

    for (auto* e : xml->getChildWithTagNameIterator ("FILE"))
    {
        Entry entry;
        entry.modified = e->getStringAttribute ("modified").getLargeIntValue();
        entry.problem = e->getStringAttribute ("problem");
        for (auto* child : e->getChildIterator())
            if (juce::PluginDescription d; d.loadFromXml (*child))
                entry.plugins.push_back (d);
        files[e->getStringAttribute ("path")] = std::move (entry);
    }

    for (auto* e : xml->getChildWithTagNameIterator ("OFF"))
        off.insert (e->getStringAttribute ("id"));
}

void PluginPool::save() const
{
    juce::XmlElement xml ("KUMIHO_POOL");
    for (const auto& [path, entry] : files)
    {
        auto* e = xml.createNewChildElement ("FILE");
        e->setAttribute ("path", path);
        e->setAttribute ("modified", juce::String (entry.modified));
        e->setAttribute ("problem", entry.problem);
        for (const auto& d : entry.plugins)
            e->addChildElement (d.createXml().release());
    }
    for (const auto& id : off)
        xml.createNewChildElement ("OFF")->setAttribute ("id", id);

    storage.getParentDirectory().createDirectory();
    xml.writeTo (storage);
}
