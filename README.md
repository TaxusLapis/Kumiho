# Kumiho

VST3-Effekt für Windows, der zufällige Ketten aus deinen installierten VST3-Effekten würfelt. Schwesterprojekt von [Sirens](https://github.com/TaxusLapis/Sirens), das dasselbe mit Ableton-Werkseffekten macht.

**Stand: Schritt 1 von 5.** Kumiho findet deine Effekte und merkt sich, welche gewürfelt werden dürfen. Ketten würfelt es noch nicht, der Ton läuft unverändert durch. Der ganze Plan steht in der [SPEZIFIKATION.md](SPEZIFIKATION.md).

## Benutzen

1. `Kumiho.exe` starten und auf **Effekte scannen** klicken. Der erste Scan dauert je nach Sammlung ein paar Minuten, spätere prüfen nur neue und geänderte Dateien.
2. Effekte abwählen, die nie gewürfelt werden sollen. **Alle an** und **Alle aus** wirken auf die Liste, die gerade zu sehen ist, also auch auf Suchergebnisse.
3. Unter **Gesperrt** stehen Dateien, die beim Öffnen abstürzen, 60 Sekunden nicht antworten oder keine lesbaren VST3s sind.

Die Liste liegt in `%APPDATA%\Kumiho\pool.xml`. Instrumente und reine Mono-Effekte zeigt Kumiho nicht an.

## Selbst bauen

Voraussetzungen: Visual Studio 2022 (C++), CMake ≥ 3.22, Git. JUCE 8.0.15 wird beim ersten Konfigurieren geladen.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target Kumiho_VST3 Kumiho_Standalone
```

Die Ergebnisse liegen unter `build\Kumiho_artefacts\Release`. `KumihoScanner.exe` muss immer neben `Kumiho.exe` beziehungsweise im VST3-Ordner bleiben.

Selbsttest mit absichtlich abstürzenden und hängenden Test-Plugins:

```powershell
cmake --build build --config Release --target KumihoTests; .\build\KumihoTests_artefacts\Release\KumihoTests.exe
```

## Hinweise

Kumiho wurde mit Claude (Anthropic) geplant und programmiert. Lizenz: [AGPLv3](LICENSE), siehe auch [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
