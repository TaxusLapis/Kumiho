// Ohne Argumente: Selbsttest mit einem heilen und drei kaputten Plugins.
// Mit „scan <Ordner>“: scannt die installierten VST3s und legt Liste und Bilder der Oberfläche im Ordner ab.
#include "../Source/PoolView.h"
#include <iostream>

static int failures = 0;
#define CHECK(condition) \
    do { if (! (condition)) { ++failures; std::cout << "FEHLER Zeile " << __LINE__ << ": " #condition "\n"; } } while (false)

static void scan (PluginPool& pool, bool retryBlocked = false)
{
    pool.startScan (retryBlocked);
    while (pool.isScanning())
        juce::Thread::sleep (20);
}

static void snapshot (PoolView& view, const juce::File& png)
{
    view.setSize (680, 520);
    png.deleteFile();
    juce::FileOutputStream out (png);
    juce::PNGImageFormat().writeImageToStream (view.createComponentSnapshot (view.getLocalBounds()), out);
}

static void selfTest()
{
    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                            .getNonexistentChildFile (juce::String::fromUTF8 ("Kumiho Tést"), "");
    const auto plugins = folder.getChildFile ("plugins");
    const auto storage = folder.getChildFile ("pool.xml");
    const juce::File built (TEST_PLUGIN_DIR);
    plugins.createDirectory();
    for (auto* name : { "TestCrash.vst3", "TestHang.vst3", "Testeffekt.vst3" })
        CHECK (built.getChildFile (name).copyFileTo (plugins.getChildFile (name)));
    plugins.getChildFile ("Muell.vst3").replaceWithText ("kein Plugin");
    plugins.getChildFile ("Kumiho.vst3").replaceWithText ("wird nie geprueft");

    const juce::FileSearchPath path (plugins.getFullPathName());
    {
        PluginPool pool (storage, path, 2);
        CHECK (pool.error().isEmpty());
        scan (pool);

        const auto effects = pool.effects();
        CHECK (effects.size() == 1 && effects[0].name == "Testeffekt");
        std::map<juce::String, juce::String> reasons;
        for (const auto& b : pool.blocked())
            reasons[juce::File (b.file).getFileNameWithoutExtension()] = b.reason;
        CHECK (reasons.size() == 3);
        CHECK (reasons["TestCrash"] == juce::String::fromUTF8 ("stürzt ab"));
        CHECK (reasons["TestHang"] == "antwortet nicht");
        CHECK (reasons["Muell"] == juce::String::fromUTF8 ("lässt sich nicht öffnen"));

        if (! effects.empty())
        {
            CHECK (pool.isOn (effects[0]));   // nach dem Scan ist alles an
            pool.setOn (effects, false);
            CHECK (! pool.isOn (effects[0]));
        }
    }
    {
        PluginPool pool (storage, path, 2);   // neu geladen: Häkchen, Effekte und Sperrliste sind noch da
        CHECK (pool.effects().size() == 1 && ! pool.isOn (pool.effects()[0]));
        CHECK (pool.blocked().size() == 3);
        scan (pool);
        CHECK (pool.progress().total == 0);   // nichts geändert, nichts zu prüfen
        scan (pool, true);
        CHECK (pool.progress().total == 3);

        plugins.getChildFile ("Testeffekt.vst3").setLastModificationTime (juce::Time::getCurrentTime() - juce::RelativeTime::days (1));
        plugins.getChildFile ("Muell.vst3").deleteFile();
        scan (pool);
        CHECK (pool.progress().total == 1);   // nur die geänderte Datei
        CHECK (pool.blocked().size() == 2);
        CHECK (pool.effects().size() == 1 && ! pool.isOn (pool.effects()[0]));
    }

    juce::uint32 closing = 0;
    {
        PluginPool pool (folder.getChildFile ("pool2.xml"), path, 30);
        pool.startScan (false);
        while (pool.isScanning() && pool.progress().current != "TestHang")
            juce::Thread::sleep (20);
        closing = juce::Time::getMillisecondCounter();
    }
    // Schließen mitten im Scan wartet nicht auf das hängende Plugin.
    CHECK (juce::Time::getMillisecondCounter() - closing < 3000);
    folder.deleteRecursively();
}

static void scanInstalled (const juce::File& folder)
{
    const auto start = juce::Time::getMillisecondCounter();
    PluginPool pool (folder.getChildFile ("pool.xml"), juce::VST3PluginFormatHeadless().getDefaultLocationsToSearch(), 60);
    scan (pool);
    std::cout << "Dauer " << (juce::Time::getMillisecondCounter() - start) / 1000 << " s, geprueft " << pool.progress().total << "\n";
    for (const auto& d : pool.effects())
        std::cout << "+ " << d.name << " | " << d.manufacturerName << " | " << d.category << " | "
                  << d.numInputChannels << "/" << d.numOutputChannels << "\n";
    for (const auto& b : pool.blocked())
        std::cout << "- " << juce::File (b.file).getFileName() << " | " << b.reason << "\n";

    PoolView view (pool);
    snapshot (view, folder.getChildFile ("effekte.png"));
    view.showBlocked (true);
    snapshot (view, folder.getChildFile ("gesperrt.png"));
}

int main (int argc, char* argv[])
{
    const juce::ScopedJuceInitialiser_GUI juceRuntime;
    if (argc == 3 && juce::String (argv[1]) == "scan")
    {
        scanInstalled (juce::File (juce::String::fromUTF8 (argv[2])));
        return 0;
    }
    selfTest();
    std::cout << (failures == 0 ? "Alle Tests bestanden\n" : "Tests fehlgeschlagen\n");
    return failures == 0 ? 0 : 1;
}
