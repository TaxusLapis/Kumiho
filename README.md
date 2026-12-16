# Kumiho

VST3-Effekt für Windows, der zufällige Ketten aus deinen installierten VST3-Effekten würfelt. Schwesterprojekt von [Sirens](https://github.com/TaxusLapis/Sirens), das dasselbe mit Ableton-Werkseffekten macht.

**Stand: Schritt 3 von 5.** Kumiho würfelt Ketten und ihre Regler, lädt sie und speichert sie im Projekt. Fixierung, Bypass, Timer und Automation fehlen noch. Der ganze Plan steht in der [SPEZIFIKATION.md](SPEZIFIKATION.md).

## Benutzen

1. Den Ordner `Kumiho.vst3` nach `C:\Program Files\Common Files\VST3` kopieren und in der DAW nach Plugins suchen lassen. Zum Ausprobieren ohne DAW reicht `Kumiho.exe`.
2. Unter **Effekte** auf **Effekte scannen** klicken. Der erste Scan dauert je nach Sammlung ein paar Minuten, spätere prüfen nur neue und geänderte Dateien.
3. Effekte abwählen, die nie gewürfelt werden sollen. **Alle an** und **Alle aus** wirken auf die Liste, die gerade zu sehen ist, also auch auf Suchergebnisse.
4. Unter **Kette** die höchste Anzahl einstellen und **Kette würfeln**. Die alte Kette spielt weiter, bis die neue geladen ist. Ein Klick auf einen Platz öffnet das Fenster des Effekts.

| Bedienelement | Wirkung |
|---|---|
| Kette würfeln | neue Effekte mit neuen Reglern |
| Nur Regler würfeln | gleiche Effekte, neue Regler |
| Stärke | 100 % = komplett neu, weniger = Variation um die aktuellen Werte |
| Leise (Panda) | Regler, die laut machen, bleiben beim Standardwert oder darunter; Limiter an |
| Wild (Moo Deng) | voll zufällig, Limiter an |
| Chaos (Mandrake) | voll zufällig, **ohne Limiter: Lautstärke vorher herunterdrehen!** |

Ein Wechsel der Stufe würfelt die Regler neu. In *Leise* und *Wild* bekommt ein Effekt, der den Ton verschluckt, bis zu dreimal neue Regler. Hilft das nicht, wird er übergangen und mit „stumm“ markiert. Das nächste Würfeln gibt ihm eine neue Chance.

Unter **Gesperrt** stehen Dateien, die beim Öffnen abstürzen, 60 Sekunden nicht antworten oder keine lesbaren VST3s sind, dazu Effekte, die sich nicht laden ließen. Stürzt die DAW beim Laden eines Effekts ab, sperrt Kumiho ihn beim nächsten Start.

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
