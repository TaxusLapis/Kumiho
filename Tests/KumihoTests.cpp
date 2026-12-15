// Ohne Argumente: Selbsttest mit einem heilen und drei kaputten Plugins.
// Für Versuche mit den installierten VST3s; Ergebnisse und Bilder landen im Ordner:
//   scan <Ordner>            alle Dateien scannen, Kennungen ausgeben
//   effekt <Ordner> <Kennung>  einen Effekt laden, Rauschen durchschicken, speichern, neu laden
//   wuerfeln <Ordner> <n>      n Ketten würfeln, während der Ton läuft
#include "../Source/PluginEditor.h"
#include <iostream>
#include <thread>
#include <windows.h>

static int failures = 0;
#define CHECK(condition) \
    do { if (! (condition)) { ++failures; std::cout << "FEHLER Zeile " << __LINE__ << ": " #condition "\n"; } } while (false)

static void scan (PluginPool& pool, bool retryBlocked = false)
{
    pool.startScan (retryBlocked);
    while (pool.isScanning())
        juce::Thread::sleep (20);
}

static void snapshot (juce::Component& view, const juce::File& png)
{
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
            reasons[b.name] = b.reason;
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

static void pump (int milliseconds) { juce::MessageManager::getInstance()->runDispatchLoopUntil (milliseconds); }

static void rollAndWait (KumihoProcessor& p)
{
    p.roll();
    while (p.isLoading())
        pump (10);
}

// Schickt einen Gleichwert von 1 durch und liefert die Ausgabe des linken Kanals.
static std::vector<float> feed (KumihoProcessor& p, int blocks)
{
    std::vector<float> out;
    juce::AudioBuffer<float> buffer (2, 256);
    juce::MidiBuffer midi;
    for (int b = 0; b < blocks; ++b)
    {
        for (int ch = 0; ch < 2; ++ch)
            juce::FloatVectorOperations::fill (buffer.getWritePointer (ch), 1.0f, 256);
        p.processBlock (buffer, midi);
        out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + 256);
    }
    return out;
}

static juce::AudioProcessorParameter* level (const Slot& slot)
{
    for (auto* parameter : slot.plugin->getParameters())
        if (parameter->getName (50) == "Pegel")
            return parameter;
    return nullptr;
}

static void setParameter (KumihoProcessor& p, const char* id, float value)
{
    auto* parameter = p.apvts.getParameter (id);
    parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
}

static bool close (float a, float b) { return std::abs (a - b) < 0.001f; }

static void pickTest()
{
    juce::Random random (1);
    for (int run = 0; run < 2000; ++run)
    {
        const auto pool = random.nextInt (6), n = 1 + random.nextInt (9), repeats = 1 + random.nextInt (3);
        const auto picked = pickEffects (pool, n, repeats, random);
        CHECK ((int) picked.size() == juce::jmin (n, pool * repeats));
        for (int i = 0; i < pool; ++i)
            CHECK (std::count (picked.begin(), picked.end(), i) <= repeats);
    }
}

static void chainTest()
{
    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                            .getNonexistentChildFile (juce::String::fromUTF8 ("Kumiho Kétte"), "");
    const auto plugins = folder.getChildFile ("plugins");
    const auto file = plugins.getChildFile ("Testeffekt.vst3"), parked = folder.getChildFile ("weg.vst3");
    const auto storage = folder.getChildFile ("pool.xml");
    const juce::FileSearchPath path (plugins.getFullPathName());
    plugins.createDirectory();
    CHECK (juce::File (TEST_PLUGIN_DIR).getChildFile ("Testeffekt.vst3").copyFileTo (file));

    juce::MemoryBlock project;
    {
        PluginPool pool (storage, path, 5);
        KumihoProcessor p (pool);
        p.prepareToPlay (48000.0, 256);
        p.roll();   // leerer Pool: Hinweis statt Kette
        CHECK (! p.isLoading() && p.status().isNotEmpty());
        CHECK (close (feed (p, 1).back(), 1.0f));

        scan (pool);
        setParameter (p, "maxLength", 9.0f);
        setParameter (p, "maxRepeats", 1.0f);
        rollAndWait (p);
        CHECK (p.slots().size() == 1);   // nur ein Effekt, keine Wiederholung erlaubt
        feed (p, 20);
        if (p.slots().size() != 1 || level (*p.slots()[0]) == nullptr)
        {
            CHECK (false);
            return;
        }
        CHECK (p.getLatencySamples() == 32);

        level (*p.slots()[0])->setValue (0.25f);   // Pegel 0,5
        feed (p, 2);
        CHECK (close (feed (p, 1).back(), 0.5f));
        p.getStateInformation (project);

        // Wechsel von Pegel 0,5 auf 1: gleitend, ohne Sprung.
        rollAndWait (p);
        const auto fade = feed (p, 20);
        CHECK (close (fade.front(), 0.5f) && close (fade.back(), 1.0f));
        for (size_t i = 1; i < fade.size(); ++i)
            CHECK (std::abs (fade[i] - fade[i - 1]) < 0.001f);

        // Notbremse: ungültige Werte kommen nie am Ausgang an.
        level (*p.slots()[0])->setValue (1.0f);
        for (auto v : feed (p, 5))
            CHECK (close (v, 1.0f));
        pump (100);
        CHECK (p.slots()[0]->problem.isNotEmpty() && p.getLatencySamples() == 0);

        setParameter (p, "maxRepeats", 9.0f);
        size_t longest = 0;
        for (int i = 0; i < 15; ++i)
        {
            rollAndWait (p);
            longest = juce::jmax (longest, p.slots().size());
            CHECK (! p.slots().empty() && p.slots().size() <= 9);
            CHECK (p.getLatencySamples() == 32 * (int) p.slots().size());
        }
        CHECK (longest > 1);

        // Die DAW bereitet manchmal von einem anderen Thread aus vor.
        std::thread ([&] { p.prepareToPlay (44100.0, 128); }).join();
        for (auto v : feed (p, 1))
            CHECK (close (v, 1.0f));
        pump (100);
        level (*p.slots()[0])->setValue (0.25f);
        feed (p, 4);
        CHECK (close (feed (p, 1).back(), 0.5f));   // 256er-Blöcke trotz angekündigter 128

        KumihoEditor editor (p);
        CHECK (editor.getWidth() > 0);
    }
    {
        PluginPool pool (storage, path, 5);   // Projekt neu geöffnet
        KumihoProcessor p (pool);
        p.prepareToPlay (48000.0, 256);
        p.setStateInformation (project.getData(), (int) project.getSize());
        CHECK (p.slots().size() == 1);
        feed (p, 20);
        CHECK (close (feed (p, 1).back(), 0.5f));
        CHECK ((int) p.apvts.getRawParameterValue ("maxLength")->load() == 9);
        p.setStateInformation ("Unsinn", 6);   // fremde Daten ändern nichts
        CHECK (p.slots().size() == 1);

        KumihoProcessor other (pool);   // von einem anderen Thread geladen: Timer holt es nach
        other.prepareToPlay (48000.0, 256);
        juce::MemoryBlock early;
        std::thread ([&] { other.setStateInformation (project.getData(), (int) project.getSize()); other.getStateInformation (early); }).join();
        CHECK (early == project);
        pump (200);
        CHECK (other.slots().size() == 1);
    }
    {
        CHECK (file.moveFileTo (parked));   // Effekt deinstalliert
        PluginPool pool (storage, path, 5);
        juce::MemoryBlock again;
        {
            KumihoProcessor p (pool);
            p.prepareToPlay (48000.0, 256);
            p.setStateInformation (project.getData(), (int) project.getSize());
            CHECK (p.slots().size() == 1 && p.slots()[0]->problem == "fehlt");
            CHECK (close (feed (p, 20).back(), 1.0f));
            p.getStateInformation (again);
        }
        // Wieder da, aber an anderer Stelle: Einstellungen sind erhalten.
        plugins.getChildFile ("neu").createDirectory();
        CHECK (parked.moveFileTo (plugins.getChildFile ("neu/Testeffekt.vst3")));
        scan (pool);
        KumihoProcessor p (pool);
        p.prepareToPlay (48000.0, 256);
        p.setStateInformation (again.getData(), (int) again.getSize());
        feed (p, 20);
        CHECK (close (feed (p, 1).back(), 0.5f));
    }
    folder.deleteRecursively();
}

static juce::PluginDescription crashingPlugin()
{
    juce::PluginDescription d;
    d.name = "TestCrash";
    d.pluginFormatName = "VST3";
    d.fileOrIdentifier = juce::File (TEST_PLUGIN_DIR).getChildFile ("TestCrash.vst3").getFullPathName();
    return d;
}

// Ein zweiter Prozess spielt die DAW und stürzt beim Laden wirklich ab.
static void crashTest()
{
    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("Kumiho Absturz", "");
    const juce::FileSearchPath none;
    juce::ChildProcess daw;
    CHECK (daw.start ({ juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName(), "absturz", folder.getFullPathName() }, 0));
    CHECK (daw.waitForProcessToFinish (20000) && daw.getExitCode() != 0);
    CHECK (folder.findChildFiles (juce::File::findFiles, false, "laedt-*").size() == 1);

    PluginPool pool (folder.getChildFile ("pool.xml"), none, 5);
    CHECK (pool.isBlocked (crashingPlugin()));
    CHECK (pool.blocked().size() == 1 && pool.blocked()[0].reason == "Absturz beim Laden");
    CHECK (folder.findChildFiles (juce::File::findFiles, false, "laedt-*").isEmpty());
    const auto slot = Slot::load (crashingPlugin(), {}, pool, 48000.0, 256);   // wird nicht mehr angefasst
    CHECK (slot->problem == "gesperrt");
    folder.deleteRecursively();
}

static std::vector<float> values (const Slot& slot)
{
    std::vector<float> result;
    for (auto* parameter : slot.plugin->getParameters())
        result.push_back (parameter->getValue());
    return result;
}

static float noise (Slot& slot, int blocks)
{
    juce::Random random (1);
    juce::AudioBuffer<float> buffer (2, 512);
    auto peak = 0.0f;
    for (int b = 0; b < blocks; ++b)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 512; ++i)
                buffer.setSample (ch, i, random.nextFloat() * 0.5f - 0.25f);
        slot.process (buffer, nullptr);
        peak = juce::jmax (peak, buffer.getMagnitude (0, 512));
    }
    return peak;
}

static void tryEffect (PluginPool& pool, const juce::String& id)
{
    for (const auto& d : pool.effects())
    {
        if (d.createIdentifierString() != id)
            continue;

        const auto start = juce::Time::getMillisecondCounter();
        auto slot = Slot::load (d, {}, pool, 48000.0, 512);
        const auto loading = juce::Time::getMillisecondCounter() - start;
        std::cout << d.name << " | " << loading << " ms | ";
        if (slot->plugin == nullptr)
        {
            std::cout << "PROBLEM " << slot->problem << std::endl;
            return;
        }
        const auto peak = noise (*slot, 100);
        for (auto* parameter : slot->plugin->getParameters())
            if (parameter->isAutomatable() && ! parameter->isDiscrete())
            {
                parameter->setValue (0.3f);
                break;
            }
        noise (*slot, 10);
        pump (200);

        const auto before = values (*slot);
        auto copy = Slot::load (d, slot->state(), pool, 48000.0, 512);
        noise (*copy, 10);
        pump (200);
        const auto after = values (*copy);
        auto different = before.size() == after.size() ? 0 : -1;
        for (size_t i = 0; different >= 0 && i < before.size(); ++i)
            if (std::abs (before[i] - after[i]) > 0.01f)
            {
                ++different;
                std::cout << "[" << slot->plugin->getParameters()[(int) i]->getName (40) << " " << before[i] << " -> " << after[i] << "] ";
            }

        std::cout << slot->plugin->getTotalNumInputChannels() << "/" << slot->plugin->getTotalNumOutputChannels()
                  << " | Latenz " << slot->plugin->getLatencySamples() << " | Spitze " << peak
                  << " | Regler " << before.size() << " | abweichend " << different
                  << (slot->invalidOutput ? " | UNGUELTIG" : "") << std::endl;
        return;
    }
    std::cout << "nicht gefunden: " << id << std::endl;
}

static void rollInstalled (PluginPool& pool, const juce::File& folder, int times)
{
    KumihoProcessor p (pool);
    p.prepareToPlay (48000.0, 512);
    setParameter (p, "maxLength", 9.0f);

    std::atomic<bool> stop { false };
    std::atomic<int> blocks { 0 }, bad { 0 };
    std::thread audio ([&]
    {
        juce::Random random (1);
        juce::AudioBuffer<float> buffer (2, 512);
        juce::MidiBuffer midi;
        while (! stop)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 512; ++i)
                    buffer.setSample (ch, i, random.nextFloat() * 0.5f - 0.25f);
            p.processBlock (buffer, midi);
            ++blocks;
            for (int i = 0; i < 512; ++i)
                if (! std::isfinite (buffer.getSample (0, i)))
                    ++bad;
            juce::Thread::sleep (8);
        }
    });

    for (int i = 0; i < times; ++i)
    {
        const auto start = juce::Time::getMillisecondCounter();
        rollAndWait (p);
        std::cout << juce::Time::getMillisecondCounter() - start << " ms, Latenz " << p.getLatencySamples() << ": ";
        for (const auto& slot : p.slots())
            std::cout << slot->description.name << (slot->problem.isEmpty() ? "" : " (!)") << " > ";
        std::cout << p.status() << std::endl;
        pump (500);
    }
    stop = true;
    audio.join();
    std::cout << "Bloecke " << blocks << ", ungueltige Werte " << bad << std::endl;

    KumihoEditor editor (p);
    snapshot (editor, folder.getChildFile ("kette.png"));
    editor.showPool (true);
    snapshot (editor, folder.getChildFile ("effekte.png"));
}

static void scanInstalled (PluginPool& pool)
{
    const auto start = juce::Time::getMillisecondCounter();
    scan (pool);
    std::cout << "Dauer " << (juce::Time::getMillisecondCounter() - start) / 1000 << " s, geprueft " << pool.progress().total << "\n";
    for (const auto& d : pool.effects())
        std::cout << "+" << d.createIdentifierString() << "\n";
    for (const auto& b : pool.blocked())
        std::cout << "-" << b.name << " | " << b.reason << "\n";
}

int main (int argc, char* argv[])
{
    SetErrorMode (SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);   // bei einem Absturz kein Windows-Fenster
    const juce::ScopedJuceInitialiser_GUI juceRuntime;

    if (argc >= 3)
    {
        const juce::String mode (argv[1]);
        const juce::File folder (juce::String::fromUTF8 (argv[2]));
        PluginPool pool (folder.getChildFile ("pool.xml"),
                         mode == "absturz" ? juce::FileSearchPath() : juce::VST3PluginFormatHeadless().getDefaultLocationsToSearch(), 60);

        if (mode == "scan")                        scanInstalled (pool);
        else if (mode == "effekt" && argc == 4)    tryEffect (pool, juce::String::fromUTF8 (argv[3]));
        else if (mode == "wuerfeln" && argc == 4)  rollInstalled (pool, folder, juce::String (argv[3]).getIntValue());
        else if (mode == "absturz")                Slot::load (crashingPlugin(), {}, pool, 48000.0, 256);
        else                                       return 2;

        std::cout.flush();
        TerminateProcess (GetCurrentProcess(), 0);   // fremde Plugins nicht noch aufräumen lassen
    }

    selfTest();
    pickTest();
    chainTest();
    crashTest();
    std::cout << (failures == 0 ? "Alle Tests bestanden\n" : "Tests fehlgeschlagen\n");
    return failures == 0 ? 0 : 1;
}
