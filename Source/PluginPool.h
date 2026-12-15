#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>
#include <map>
#include <set>

// Alle gefundenen VST3-Effekte mit Häkchen und Sperrliste. Wird auf der Platte gespeichert und von
// allen Kumiho-Instanzen geteilt (juce::SharedResourcePointer). Meldet Änderungen als ChangeBroadcaster.
class PluginPool final : public juce::ChangeBroadcaster,
                         private juce::Thread
{
public:
    struct Blocked { juce::String name, reason; };
    struct Progress { int done = 0, total = 0; juce::String current; };

    PluginPool();   // übliche VST3-Ordner, gespeichert unter %APPDATA%\Kumiho
    PluginPool (const juce::File& storageFile, const juce::FileSearchPath& foldersToScan, int timeoutInSeconds);
    ~PluginPool() override;

    // Prüft neue und geänderte Dateien, auf Wunsch auch die gesperrten noch einmal.
    void startScan (bool retryBlocked);
    bool isScanning() const { return isThreadRunning(); }
    Progress progress() const;
    juce::String error() const;   // leer, wenn der Scan laufen kann

    std::vector<juce::PluginDescription> effects() const;   // nach Namen sortiert
    std::vector<Blocked> blocked() const;

    bool isOn (const juce::PluginDescription&) const;
    void setOn (const std::vector<juce::PluginDescription>&, bool shouldBeOn);

    // Sperrt einen einzelnen Effekt, der sich nicht laden ließ. „Gesperrte erneut prüfen“ hebt das auf.
    void block (const juce::PluginDescription&, const juce::String& reason);
    bool isBlocked (const juce::PluginDescription&) const;

    // Wo der Effekt jetzt liegt, falls er seit dem Speichern umgezogen ist; sonst die Beschreibung selbst.
    juce::PluginDescription locate (const juce::PluginDescription&) const;

    // Merkzettel auf der Platte, solange ein Effekt lädt. Stürzt die DAW dabei ab, bleibt er liegen,
    // und der nächste Start sperrt den Effekt.
    class LoadingMark
    {
    public:
        LoadingMark (const PluginPool&, const juce::PluginDescription&);
        ~LoadingMark() { file.deleteFile(); }
    private:
        const juce::File file;
        JUCE_DECLARE_NON_COPYABLE (LoadingMark)
    };

private:
    struct Entry
    {
        juce::int64 modified = 0;
        juce::String problem;   // leer = in Ordnung
        std::vector<juce::PluginDescription> plugins;
    };

    void run() override;
    Entry scanFile (const juce::String& path);
    void load();
    void blockCrashedPlugins();
    void save() const;

    const juce::File storage, scanner;
    const juce::FileSearchPath folders;
    const int timeoutSeconds;
    std::atomic<bool> retry { false };

    juce::CriticalSection lock;   // schützt alles darunter
    std::map<juce::String, Entry> files;
    std::set<juce::String> off;   // abgewählte Effekte; alles andere ist an
    std::map<juce::String, Blocked> blockedEffects;   // einzelne Effekte, nach ihrer Kennung
    Progress state;
};
