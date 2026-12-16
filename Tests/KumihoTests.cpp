// Ohne Argumente: Selbsttest mit einem heilen und drei kaputten Plugins.
// Für Versuche mit den installierten VST3s; Ergebnisse und Bilder landen im Ordner:
//   scan <Ordner>            alle Dateien scannen, Kennungen ausgeben
//   effekt <Ordner> <Kennung>  einen Effekt laden, Regler würfeln, Rauschen durchschicken, speichern, neu laden
//   stress <Ordner> <Kennung> <n>  Regler eines Effekts n-mal bei laufendem Ton würfeln
//   regler <Ordner> <Kennung>  alle Regler eines Effekts ausgeben
//   wuerfeln <Ordner> <n> <Stufe 1-3> <ms>  n Ketten würfeln und je so lange anhören, während der Ton läuft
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

static juce::AudioProcessorParameter* level (const Slot& slot, const char* name = "Gain")
{
    for (auto* parameter : slot.plugin->getParameters())
        if (parameter->getName (50) == name)
            return parameter;
    return nullptr;
}

static void setParameter (KumihoProcessor& p, const char* id, float value)
{
    auto* parameter = p.apvts.getParameter (id);
    parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
}

// Der Testeffekt rundet seinen Gain auf 0,01; gewürfelte Werte vergleichen die Tests deshalb gröber.
static bool close (float a, float b) { return std::abs (a - b) < 0.001f; }

static void pickTest()
{
    juce::Random random (1);
    for (int run = 0; run < 2000; ++run)
    {
        std::vector<int> used ((size_t) random.nextInt (6));
        for (auto& u : used)
            u = random.nextInt (3);
        const auto n = 1 + random.nextInt (9), repeats = 1 + random.nextInt (3);
        int available = 0;
        for (auto u : used)
            available += juce::jmax (0, repeats - u);
        const auto picked = pickEffects (used, n, repeats, random);
        CHECK ((int) picked.size() == juce::jmin (n, available));
        for (int i = 0; i < (int) used.size(); ++i)
        {
            const auto count = (int) std::count (picked.begin(), picked.end(), i);
            CHECK (count == 0 || used[(size_t) i] + count <= repeats);
        }
    }

    using Layout = std::vector<int>;
    CHECK (planLayout ({}, 3) == (Layout { -1, -1, -1 }));
    CHECK (planLayout ({ unlocked, inPlace, unlocked }, 2) == (Layout { -1, 1, -1 }));
    CHECK (planLayout ({ unlocked, unlocked, unlocked, inPlace }, 1) == (Layout { -1, 3 }));   // kürzere Kette: rückt auf
    CHECK (planLayout ({ atEnd, unlocked, atStart }, 2) == (Layout { 2, -1, -1, 0 }));
    CHECK (planLayout ({ inPlace, inPlace, atStart, unlocked }, 1) == (Layout { 2, 0, 1, -1 }));
    for (int run = 0; run < 2000; ++run)   // jeder fixierte genau einmal, nie mehr, Reihenfolge bei „Ort“ gewahrt
    {
        std::vector<Lock> old ((size_t) random.nextInt (10));
        for (auto& lock : old)
            lock = (Lock) random.nextInt (4);
        const auto fresh = random.nextInt (5);
        const auto layout = planLayout (old, fresh);
        CHECK (std::count (layout.begin(), layout.end(), -1) == fresh);
        int previous = -1;
        for (int i = 0; i < (int) old.size(); ++i)
        {
            const auto at = std::find (layout.begin(), layout.end(), i);
            CHECK ((at != layout.end()) == (old[(size_t) i] != unlocked));
            if (old[(size_t) i] == inPlace)
            {
                CHECK ((int) (at - layout.begin()) > previous);
                previous = (int) (at - layout.begin());
            }
        }
    }
}

static void valueTest()
{
    for (auto* name : { "Cutoff", "Dry/Wet Mix", "FX Parameter 3", "1", "Band 1 Active", "FILT1: Bypass", "Rvb Size" })
        CHECK (isSoundParameter (name));
    for (auto* name : { "MIDI CC 7|3", "MIDI Ch. 1 Pitchbend", "Bypass", "BYPASS", "GlobalBypass", "ByPass Off/On", "Smooth Bypass", "Power", "Plugin Active",
                        "Preset Bank", "Bank", "Show tooltips", "GlobalUISize", "Online Update Check", "Band 1 selected", "X (Reserved)", "Start Time Sync", "", " " })
        CHECK (! isSoundParameter (name));

    juce::Random random (1);
    const auto range = [&] (const Knob& knob, Stage stage, float strength = 1.0f)
    {
        juce::Range<float> r (2.0f, 2.0f);
        for (int i = 0; i < 3000; ++i)
        {
            const auto v = rollValue (knob, strength, stage, random);
            r = i == 0 ? juce::Range<float> (v, v) : r.getUnionWith (v);
        }
        return r;
    };
    const auto is = [] (juce::Range<float> r, float low, float high) { return std::abs (r.getStart() - low) < 0.01f && std::abs (r.getEnd() - high) < 0.01f; };

    CHECK (is (range ({ "Cutoff", 0.2f, 0.5f, 0 }, quiet), 0.0f, 1.0f));
    CHECK (is (range ({ "Output Gain", 0.5f, 0.5f, 0 }, quiet), 0.375f, 0.5f));
    CHECK (is (range ({ "EarlyLvl", 0.5f, 0.5f, 0 }, wild), 0.375f, 1.0f));
    CHECK (is (range ({ "Drive", 0.5f, 0.5f, 0 }, quiet), 0.0f, 0.5f));
    CHECK (is (range ({ "Output Gain", 0.5f, 0.5f, 0 }, chaos), 0.0f, 1.0f));
    CHECK (is (range ({ "Cutoff", 0.5f, 0.5f, 0 }, wild, 0.1f), 0.45f, 0.55f));
    CHECK (is (range ({ "Cutoff", 0.3f, 0.5f, 0 }, wild, 0.0f), 0.3f, 0.3f));
    CHECK (is (range ({ "Band A Solo", 1.0f, 0.0f, 2 }, wild), 0.0f, 0.0f));
    CHECK (is (range ({ "Band A Solo", 1.0f, 0.0f, 2 }, chaos), 0.0f, 1.0f));
    CHECK (is (range ({ "Gain", 0.5f, 0.5f, 5 }, quiet), 0.5f, 0.5f));   // Stufen: auch gerundet nie über der Grenze
    for (int i = 0; i < 500; ++i)
    {
        const auto v = rollValue ({ "Mode", 0.0f, 0.0f, 4 }, 1.0f, wild, random) * 3.0f;
        CHECK (close (v, std::round (v)));
    }
}

static void protectionTest()
{
    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("Kumiho Schutz", "");
    PluginPool pool (folder.getChildFile ("pool.xml"), juce::FileSearchPath (TEST_PLUGIN_DIR), 2);
    scan (pool);
    juce::MemoryBlock project;
    {
        KumihoProcessor p (pool);
        p.prepareToPlay (48000.0, 256);
        setParameter (p, "maxLength", 1.0f);
        rollAndWait (p);
        CHECK (p.slots().size() == 1);
        auto& slot = *p.slots()[0];
        feed (p, 20);
        const auto quietGain = level (slot)->getValue();
        CHECK (quietGain >= 0.374f && quietGain < 0.5f);   // Leise: unter dem Standardwert, aber nicht stumm
        CHECK (std::abs (feed (p, 1).back() - quietGain * 2.0f) < 0.006f);

        setParameter (p, "stage", 1.0f);   // Stufenwechsel würfelt die Regler neu
        pump (100);
        CHECK (! close (level (slot)->getValue(), quietGain));
        const auto wildGain = level (slot)->getValue();
        p.rollParameters();
        CHECK (! close (level (slot)->getValue(), wildGain) && p.status().isNotEmpty());

        level (slot)->setValue (1.0f);   // doppelter Pegel: Leise und Wild begrenzen auf 0 dBFS, Chaos nicht
        for (auto v : feed (p, 10))
            CHECK (v <= 1.0f);
        setParameter (p, "strength", 0.0f);
        setParameter (p, "stage", 2.0f);
        pump (100);
        feed (p, 2);
        CHECK (close (feed (p, 1).back(), 2.0f));
        setParameter (p, "stage", 1.0f);
        pump (100);
        CHECK (feed (p, 2).back() <= 1.0f);

        // Stumm: dreimal neue Regler, dann übergangen und markiert.
        level (slot, "Stille")->setValue (1.0f);
        for (int i = 1; i <= 3; ++i)
        {
            CHECK (close (feed (p, 600).back(), 0.0f));   // gut 3 s: Pegel klingt ab, dann eine Sekunde Stille
            pump (100);
            CHECK (slot.silenceRetries == i && ! slot.skipped);
        }
        feed (p, 600);
        pump (100);
        CHECK (slot.skipped && slot.problem == "stumm");
        CHECK (close (feed (p, 6).back(), 1.0f));   // nach 20 ms Überblendung
        p.getStateInformation (project);

        level (slot, "Stille")->setValue (0.0f);   // erneutes Würfeln gibt ihm eine neue Chance
        setParameter (p, "strength", 100.0f);
        setParameter (p, "stage", 0.0f);
        pump (100);
        CHECK (! slot.skipped && slot.problem.isEmpty());
        feed (p, 2);
        CHECK (std::abs (feed (p, 6).back() - level (slot)->getValue() * 2.0f) < 0.006f);

        // Von Hand stumm gestellt, lange nach dem Würfeln: bleibt so.
        feed (p, 48000 * 11 / 256);
        level (slot)->setValue (0.0f);
        feed (p, 800);
        pump (100);
        CHECK (close (level (slot)->getValue(), 0.0f) && ! slot.skipped);

        level (slot, "Kaputt")->setValue (1.0f);   // ungültige Werte, danach wieder heil
        feed (p, 2);
        pump (100);
        CHECK (slot.skipped);
        level (slot, "Kaputt")->setValue (0.0f);
        p.rollParameters();
        feed (p, 2);
        pump (100);
        CHECK (! slot.skipped && std::abs (feed (p, 6).back() - level (slot)->getValue() * 2.0f) < 0.006f);
    }
    {
        KumihoProcessor p (pool);   // Stufe, Markierung und Regler kommen aus dem Projekt, nichts wird neu gewürfelt
        p.prepareToPlay (48000.0, 256);
        p.setStateInformation (project.getData(), (int) project.getSize());
        const auto before = level (*p.slots()[0])->getValue();
        pump (200);
        CHECK ((int) p.apvts.getRawParameterValue ("stage")->load() == 1);
        CHECK (p.slots()[0]->skipped && p.slots()[0]->problem == "stumm");
        CHECK (close (level (*p.slots()[0])->getValue(), before));
    }
    folder.deleteRecursively();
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
        setParameter (p, "strength", 0.0f);   // Regler bleiben auf ihren Startwerten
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
        level (*p.slots()[0], "Kaputt")->setValue (1.0f);
        for (auto v : feed (p, 5))
            CHECK (close (v, 1.0f));
        pump (100);
        CHECK (p.slots()[0]->problem.isNotEmpty() && p.getLatencySamples() == 32);   // Latenz bleibt, sonst verrutscht der Ton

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

// Spielt eine ansteigende Rampe durch; so fällt jeder Zeitversatz und jeder Sprung auf.
static void ramp (KumihoProcessor& p, int blocks, int& time, const std::function<void (float in, float out)>& check)
{
    juce::AudioBuffer<float> buffer (2, 256);
    juce::MidiBuffer midi;
    for (int b = 0; b < blocks; ++b)
    {
        for (int i = 0; i < 256; ++i)
            for (int ch = 0; ch < 2; ++ch)
                buffer.setSample (ch, i, (float) (time + i) * 1.0e-6f);
        p.processBlock (buffer, midi);
        for (int i = 0; i < 256; ++i)
            check ((float) (time + i) * 1.0e-6f, buffer.getSample (1, i));
        time += 256;
    }
}

struct FakePlayHead final : juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setIsPlaying (playing);
        info.setPpqPosition (quarters);
        info.setTimeSignature (TimeSignature { 3, 4 });
        return info;
    }
    bool playing = true;
    double quarters = 0.0;
};

static void performanceTest()
{
    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("Kumiho Buehne", "");
    PluginPool pool (folder.getChildFile ("pool.xml"), juce::FileSearchPath (TEST_PLUGIN_DIR), 2);
    scan (pool);
    KumihoProcessor p (pool);
    p.prepareToPlay (48000.0, 256);
    setParameter (p, "strength", 0.0f);
    setParameter (p, "maxLength", 3.0f);
    setParameter (p, "maxRepeats", 9.0f);
    while (p.slots().size() != 3)
        rollAndWait (p);
    const auto on = [&] (const char* id) { return p.apvts.getRawParameterValue (id)->load() > 0.5f; };
    const auto gain = [&] (int slot) { return level (*p.slots()[(size_t) slot])->getValue() * 2.0f; };
    feed (p, 20);

    // Bypass: gleitend, danach das Eingangssignal, verzögert um genau die Latenz.
    level (*p.slots()[1])->setValue (0.25f);
    int time = 0;
    float previous = -1.0f;
    const auto smooth = [&] (float, float out)
    {
        CHECK (previous < 0.0f || std::abs (out - previous) < 1.0e-4f);
        previous = out;
    };
    const auto exact = [&] (float factor, float delay)
    {
        ramp (p, 2, time, [&] (float in, float out) { smooth (in, out); CHECK (std::abs (out - (in - delay) * factor) < 1.0e-6f); });
    };
    ramp (p, 2, time, [] (float, float) {});
    exact (0.5f, 0.0f);   // die Testeffekte melden Latenz, verzögern aber nicht
    setParameter (p, "bypass2", 1.0f);
    ramp (p, 10, time, smooth);
    exact (1.0f, 32.0e-6f);
    setParameter (p, "bypass", 1.0f);
    ramp (p, 10, time, smooth);
    exact (1.0f, 96.0e-6f);
    CHECK (p.getLatencySamples() == 96);   // drei Effekte zu je 32 Samples, auch umgangen
    setParameter (p, "bypass", 0.0f);
    setParameter (p, "bypass2", 0.0f);
    ramp (p, 10, time, smooth);
    exact (0.5f, 0.0f);

    // Fixierung: Regler bleiben, der Bypass wandert mit.
    level (*p.slots()[2])->setValue (0.4f);
    feed (p, 2);
    p.setLock (2, atStart);
    setParameter (p, "bypass3", 1.0f);
    setParameter (p, "strength", 100.0f);
    rollAndWait (p);
    CHECK (p.slots()[0]->lock == atStart && std::abs (gain (0) - 0.8f) < 0.001f);
    CHECK (on ("bypass1") && ! on ("bypass3") && p.slots().size() >= 2 && p.slots().size() <= 3);
    for (int i = 0; i < 5; ++i)
    {
        p.rollParameters();
        setParameter (p, "stage", (float) (i % 3));   // auch ein Stufenwechsel lässt ihn in Ruhe
        pump (50);
        rollAndWait (p);
        CHECK (p.slots()[0]->lock == atStart && std::abs (gain (0) - 0.8f) < 0.001f && on ("bypass1"));
    }
    setParameter (p, "stage", 0.0f);
    pump (50);
    for (int i = 0; i < (int) p.slots().size(); ++i)
        p.setLock (i, inPlace);
    setParameter (p, "maxLength", 1.0f);
    const auto* before = p.slots()[0].get();
    rollAndWait (p);   // alles fixiert: Hinweis statt neuer Kette
    CHECK (p.slots()[0].get() == before && p.status().isNotEmpty());

    {
        KumihoEditor editor (p);
        CHECK (editor.getWidth() == 860 && ! editor.isPoolShown());
        editor.setSize (1000, 600);
    }
    juce::MemoryBlock project;
    p.getStateInformation (project);
    KumihoProcessor copy (pool);
    copy.prepareToPlay (48000.0, 256);
    copy.setStateInformation (project.getData(), (int) project.getSize());
    CHECK (copy.slots().size() == p.slots().size() && copy.slots()[0]->lock == inPlace);
    CHECK (KumihoEditor (copy).getWidth() == 1000);
    {
        PluginPool empty (folder.getChildFile ("leer.xml"), juce::FileSearchPath(), 2);
        KumihoProcessor fresh (empty);
        CHECK (KumihoEditor (fresh).isPoolShown());
    }
    CHECK (copy.apvts.getRawParameterValue ("bypass1")->load() > 0.5f);

    // Automation: jeder Wechsel auf „An“ würfelt einmal.
    for (int i = 0; i < (int) p.slots().size(); ++i)
        p.setLock (i, unlocked);
    const auto changes = [&] (const std::function<void()>& action)
    {
        const auto* chain = p.slots()[0].get();
        const auto value = gain (0);
        action();
        do pump (100); while (p.isLoading());
        return p.slots()[0].get() != chain ? 2 : std::abs (gain (0) - value) > 1.0e-6f ? 1 : 0;   // neue Kette, neue Regler, nichts
    };
    CHECK (changes ([&] { setParameter (p, "roll", 1.0f); }) == 2);
    CHECK (changes ([&] {}) == 0);
    CHECK (changes ([&] { setParameter (p, "roll", 0.0f); }) == 0);
    CHECK (changes ([&] { setParameter (p, "rollParameters", 1.0f); setParameter (p, "rollParameters", 0.0f); }) == 1);

    // Timer in Takten: 3/4, alle zwei Takte, nur während der Wiedergabe, auch in einer Schleife von einem Takt.
    FakePlayHead playHead;
    p.setPlayHead (&playHead);
    setParameter (p, "timer", 1.0f);
    setParameter (p, "timerCount", 2.0f);
    const auto play = [&] (double quarters) { playHead.quarters = quarters; feed (p, 1); };
    CHECK (changes ([&] { play (0.0); play (2.9); play (3.1); }) == 0);
    CHECK (changes ([&] { play (5.9); play (6.1); }) == 2);
    CHECK (changes ([&] { play (8.0); play (6.0); play (8.0); play (6.0); }) == 2);
    CHECK (changes ([&] { playHead.playing = false; play (9.5); play (13.0); play (16.0); }) == 0);
    playHead.playing = true;
    setParameter (p, "timerTarget", 1.0f);
    CHECK (changes ([&] { play (0.0); play (3.0); play (6.0); }) == 1);

    // Timer in Sekunden.
    setParameter (p, "timerUnit", 1.0f);
    setParameter (p, "timerCount", 1.0f);
    CHECK (changes ([&] { pump (300); }) == 0);
    CHECK (changes ([&] { pump (1000); }) == 1);
    setParameter (p, "timer", 0.0f);
    CHECK (changes ([&] { pump (1200); }) == 0);
    p.setPlayHead (nullptr);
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

static float noise (Slot& slot, int blocks, double* loudness = nullptr)
{
    double energy = 0.0;
    juce::Random random (1);
    juce::AudioBuffer<float> buffer (2, 512);
    auto peak = 0.0f;
    for (int b = 0; b < blocks; ++b)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 512; ++i)
                buffer.setSample (ch, i, random.nextFloat() * 0.5f - 0.25f);
        slot.process (buffer, nullptr);
        energy += juce::square ((double) buffer.getRMSLevel (0, 0, 512));
        peak = juce::jmax (peak, buffer.getMagnitude (0, 512));
    }
    if (loudness != nullptr)
        *loudness = juce::Decibels::gainToDecibels (std::sqrt (energy / blocks));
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
        juce::Random random;
        const auto rolling = juce::Time::getMillisecondCounter();
        const auto rolled = slot->randomize (wild, 1.0f, random);
        std::cout << rolled << " gewuerfelt in " << juce::Time::getMillisecondCounter() - rolling << " ms | ";
        const auto peak = noise (*slot, 200);
        noise (*slot, 10);
        pump (200);

        const auto before = values (*slot);
        const auto saved = slot->state();
        auto copy = Slot::load (d, saved, pool, 48000.0, 512);
        noise (*copy, 10);
        pump (200);
        const auto after = values (*copy);
        auto second = Slot::load (d, copy->state(), pool, 48000.0, 512);   // noch einmal speichern und laden
        noise (*second, 10);
        pump (200);
        const auto again = values (*second);
        int drift = 0;
        for (size_t i = 0; i < juce::jmin (after.size(), again.size()); ++i)
            drift += std::abs (after[i] - again[i]) > 0.01f;
        auto different = before.size() == after.size() ? 0 : -1;
        for (size_t i = 0; different >= 0 && i < before.size(); ++i)
            if (std::abs (before[i] - after[i]) > 0.01f)
            {
                ++different;
                if (different <= 4)
                    std::cout << "[" << slot->plugin->getParameters()[(int) i]->getName (40) << " " << before[i] << " -> " << after[i] << "] ";
            }

        double original = 0.0, restored = 0.0;   // klingt der geladene Effekt gleich laut wie das Original?
        noise (*slot, 300, &original);
        noise (*copy, 300, &restored);
        std::cout << "Lautheit " << juce::String (original, 1) << " -> " << juce::String (restored, 1) << " dB | ";
        std::cout << slot->plugin->getTotalNumInputChannels() << "/" << slot->plugin->getTotalNumOutputChannels()
                  << " | Latenz " << slot->plugin->getLatencySamples() << " | Spitze " << peak
                  << " | Zustand " << (copy->state() == saved ? "gleich" : "anders") << " | Regler " << before.size() << " | abweichend " << different << " | beim zweiten Mal " << drift
                  << (slot->skipped ? " | UNGUELTIG" : "") << (original < -54.0 ? " | STUMM" : "") << std::endl;
        return;
    }
    std::cout << "nicht gefunden: " << id << std::endl;
}

// Würfelt die Regler eines Effekts sehr oft, während er Ton verarbeitet. Findet Effekte, die das nicht aushalten.
static void stressEffect (PluginPool& pool, const juce::String& id, int times)
{
    for (const auto& d : pool.effects())
        if (d.createIdentifierString() == id)
        {
            auto slot = Slot::load (d, {}, pool, 48000.0, 512);
            if (slot->plugin == nullptr)
                return;
            std::atomic<bool> stop { false };
            std::thread audio ([&] { while (! stop) { noise (*slot, 1); juce::Thread::sleep (1); } });
            juce::Random random;
            int invalid = 0;
            for (int i = 0; i < times; ++i)
            {
                slot->randomize (wild, 1.0f, random);
                pump (10);
                invalid += slot->skipped;
            }
            stop = true;
            audio.join();
            std::cout << "ueberstanden | " << d.name << " | ungueltiger Ton " << invalid << " von " << times << std::endl;
        }
}

static void listParameters (PluginPool& pool, const juce::String& id)
{
    for (const auto& d : pool.effects())
        if (d.createIdentifierString() == id)
        {
            const auto slot = Slot::load (d, {}, pool, 48000.0, 512);
            std::cout << "#" << d.name << "\n";
            if (slot->plugin != nullptr)
                for (auto* p : slot->plugin->getParameters())
                    std::cout << "=" << d.name << "|" << p->getName (60) << "|" << p->getValue() << "|" << p->getDefaultValue() << "|" << p->getNumSteps()
                              << "|" << (p->isAutomatable() ? "auto" : "fest") << "|" << (p == slot->plugin->getBypassParameter() ? "BYPASS" : "")
                              << "|" << p->getCurrentValueAsText() << "\n";
        }
}

static void rollInstalled (PluginPool& pool, const juce::File& folder, int times, int stage, int listening)
{
    KumihoProcessor p (pool);
    p.prepareToPlay (48000.0, 512);
    setParameter (p, "maxLength", 9.0f);
    setParameter (p, "stage", (float) (stage - 1));

    std::atomic<float> loudest { 0.0f };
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
            loudest = juce::jmax (loudest.load(), buffer.getMagnitude (0, 512));
            for (int i = 0; i < 512; ++i)
                if (! std::isfinite (buffer.getSample (0, i)))
                    ++bad;
            juce::Thread::sleep (2);
        }
    });

    for (int i = 0; i < times; ++i)
    {
        const auto start = juce::Time::getMillisecondCounter();
        rollAndWait (p);
        const auto loading = juce::Time::getMillisecondCounter() - start;
        std::cout << "(";   // schon vor dem Anhören nennen, falls es dabei abstürzt
        for (const auto& slot : p.slots())
            std::cout << slot->description.name << ", ";
        std::cout << ")" << std::endl;
        pump (300);
        loudest = 0.0f;   // nach der Überblendung neu messen
        pump (listening);
        loudest = 0.0f;   // und noch einmal, wenn der Stille-Schutz eingegriffen hat
        const auto since = blocks.load();
        pump (listening / 4);
        std::cout << "[" << blocks - since << " Bloecke] ";
        std::cout << loading << " ms, Latenz " << p.getLatencySamples() << ", Spitze " << loudest << ": ";
        for (const auto& slot : p.slots())
            std::cout << slot->description.name << (slot->problem.isEmpty() ? "" : " (" + slot->problem + ")")
                      << (slot->lock != unlocked ? " #" + juce::String ((int) slot->lock) : "")
                      << (slot->silenceRetries > 0 ? " [" + juce::String (slot->silenceRetries) + "x neu]" : "") << " > ";
        std::cout << p.status() << std::endl;

        juce::Random random;   // zufällig fixieren und umgehen
        for (int slot = 0; slot < KumihoProcessor::maxSlots; ++slot)
        {
            p.setLock (slot, random.nextInt (4) == 0 ? (Lock) (1 + random.nextInt (3)) : unlocked);
            setParameter (p, ("bypass" + juce::String (slot + 1)).toRawUTF8(), random.nextInt (4) == 0 ? 1.0f : 0.0f);
        }
    }
    stop = true;
    audio.join();
    std::cout << "Bloecke " << blocks << ", ungueltige Werte " << bad << std::endl;

    KumihoEditor editor (p);
    snapshot (editor, folder.getChildFile ("kette.png"));
    editor.showPool (true);
    snapshot (editor, folder.getChildFile ("effekte.png"));

    editor.showPool (false);
    setParameter (p, "timer", 1.0f);
    setParameter (p, "bypass", 1.0f);
    setParameter (p, "stage", 2.0f);
    pump (200);
    editor.setSize (780, 460);
    snapshot (editor, folder.getChildFile ("klein.png"));

    PluginPool nothing (folder.getChildFile ("leer.xml"), juce::FileSearchPath(), 2);
    KumihoProcessor fresh (nothing);
    KumihoEditor first (fresh);
    snapshot (first, folder.getChildFile ("erststart.png"));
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
    if (argc >= 3 && juce::String (argv[1]) != "absturz")
        juce::SystemStats::setApplicationCrashHandler ([] (void*)   // sagen, in welchem Plugin es war
        {
            std::cout << "ABSTURZ\n" << juce::SystemStats::getStackBacktrace() << std::endl;
            TerminateProcess (GetCurrentProcess(), 139);
        });
    const juce::ScopedJuceInitialiser_GUI juceRuntime;

    if (argc >= 3)
    {
        const juce::String mode (argv[1]);
        const juce::File folder (juce::String::fromUTF8 (argv[2]));
        PluginPool pool (folder.getChildFile ("pool.xml"),
                         mode == "absturz" ? juce::FileSearchPath() : juce::VST3PluginFormatHeadless().getDefaultLocationsToSearch(), 60);

        if (mode == "scan")                        scanInstalled (pool);
        else if (mode == "effekt" && argc == 4)    tryEffect (pool, juce::String::fromUTF8 (argv[3]));
        else if (mode == "regler" && argc == 4)    listParameters (pool, juce::String::fromUTF8 (argv[3]));
        else if (mode == "stress" && argc == 5)    stressEffect (pool, juce::String::fromUTF8 (argv[3]), juce::String (argv[4]).getIntValue());
        else if (mode == "wuerfeln" && argc == 6)  rollInstalled (pool, folder, juce::String (argv[3]).getIntValue(), juce::String (argv[4]).getIntValue(), juce::String (argv[5]).getIntValue());
        else if (mode == "absturz")                Slot::load (crashingPlugin(), {}, pool, 48000.0, 256);
        else                                       return 2;

        std::cout.flush();
        TerminateProcess (GetCurrentProcess(), 0);   // fremde Plugins nicht noch aufräumen lassen
    }

    selfTest();
    pickTest();
    valueTest();
    chainTest();
    protectionTest();
    performanceTest();
    crashTest();
    std::cout << (failures == 0 ? "Alle Tests bestanden\n" : "Tests fehlgeschlagen\n");
    return failures == 0 ? 0 : 1;
}
