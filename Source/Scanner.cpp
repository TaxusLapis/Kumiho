// KumihoScanner: öffnet eine einzige VST3-Datei und schreibt auf, welche Plugins darin stecken.
// Aufruf: KumihoScanner <Datei.vst3> <Ergebnis.xml> <Zeitgrenze in Sekunden>
// Rückgabe: 0 = Ergebnis geschrieben, 3 = Zeitgrenze erreicht, alles andere = Absturz oder Fehler.
#include <juce_audio_processors_headless/juce_audio_processors_headless.h>
#include <thread>
#include <windows.h>
#include <objbase.h>

int wmain (int argc, wchar_t* argv[])
{
    if (argc != 4)
        return 2;

    // Bei einem Absturz kein Windows-Fenster zeigen, sondern einfach enden.
    SetErrorMode (SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

    // Wecker: beendet auch ein hängendes Plugin, selbst wenn Kumiho inzwischen geschlossen wurde.
    const auto seconds = (DWORD) _wtoi (argv[3]);
    std::thread ([seconds] { Sleep (seconds * 1000); TerminateProcess (GetCurrentProcess(), 3); }).detach();

    const juce::ScopedJuceInitialiser_GUI juceRuntime;
    juce::ignoreUnused (CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED));   // viele Plugins setzen COM voraus

    juce::OwnedArray<juce::PluginDescription> found;
    juce::VST3PluginFormatHeadless().findAllTypesForFile (found, juce::String (argv[1]));

    juce::XmlElement xml ("PLUGINS");
    for (auto* description : found)
        xml.addChildElement (description->createXml().release());

    const auto written = xml.writeTo (juce::File (juce::String (argv[2])));
    TerminateProcess (GetCurrentProcess(), written ? 0u : 2u);   // ohne Aufräumcode des Plugins beenden
    return 0;
}
