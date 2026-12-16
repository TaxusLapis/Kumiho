# Kumiho

VST3-Effekt für Windows, der zufällige Ketten aus deinen installierten VST3-Effekten würfelt. Schwesterprojekt von [Sirens](https://github.com/TaxusLapis/Sirens), das dasselbe mit Ableton-Werkseffekten macht.

**Stand: Version 0.1, Prototyp.** Alle geplanten Funktionen sind da. Was genau wie funktioniert und wo die Grenzen liegen, steht in der [SPEZIFIKATION.md](SPEZIFIKATION.md).

## Installieren

Fertig gebaut für Windows (64 Bit) liegt alles im Ordner [`release/`](release/); Zusatzsoftware ist nicht nötig:

- `release/Kumiho.vst3`: das Plugin für Ableton und andere VST3-Programme
- `release/Kumiho.exe`: das Standalone-Programm zum Ausprobieren ohne DAW. `KumihoScanner.exe` muss daneben liegen bleiben.

DAW schließen und diesen Befehl in PowerShell im Projektordner ausführen; Windows fragt nach Administratorrechten:

```powershell
Start-Process powershell -Verb RunAs -ArgumentList "-NoProfile -Command Copy-Item -Recurse -Force '$PWD\release\Kumiho.vst3' 'C:\Program Files\Common Files\VST3\'"
```

Danach in der DAW neu nach Plugins suchen lassen und Kumiho auf eine Audiospur legen. Die Dateien sind nicht signiert, deshalb kann Windows beim ersten Start von `Kumiho.exe` warnen (*Weitere Informationen → Trotzdem ausführen*).

## Benutzen

1. Beim ersten Öffnen zeigt Kumiho die Ansicht **Effekte**: auf **Effekte scannen** klicken. Der erste Scan dauert je nach Sammlung ein paar Minuten, spätere prüfen nur neue und geänderte Dateien.
2. Effekte abwählen, die nie gewürfelt werden sollen. **Alle an** und **Alle aus** wirken auf die Liste, die gerade zu sehen ist, also auch auf Suchergebnisse.
3. Unter **Kette** die höchste Anzahl einstellen und **Kette würfeln**. Die alte Kette spielt weiter, bis die neue geladen ist. Ein Klick auf einen Platz öffnet das Fenster des Effekts.

| Bedienelement | Wirkung |
|---|---|
| Kette würfeln | neue Effekte mit neuen Reglern |
| Nur Regler würfeln | gleiche Effekte, neue Regler |
| Stärke | 100 % = komplett neu, weniger = Variation um die aktuellen Werte |
| Umgehen (hell = umgangen) | nur diesen Platz umgehen; der Bypass gehört zum Platz, bei einem fixierten Effekt wandert er mit |
| frei / Ort / Anfang / Ende | Fixierung, jeder Klick schaltet weiter. Fixierte Effekte bleiben beim Würfeln samt Reglern erhalten und zählen bei „Effekte höchstens“ mit |
| Alles umgehen | die ganze Kette umgehen, auch über den Bypass der DAW |
| Timer | würfelt von selbst: die Kette oder nur die Regler, alle 1 bis 64 Takte oder Sekunden. Takte zählen nur während der Wiedergabe |
| Leise (Panda) | Regler, die laut machen, bleiben beim Standardwert oder darunter; Limiter an |
| Wild (Moo Deng) | voll zufällig, Limiter an |
| Chaos (Mandrake) | voll zufällig, **ohne Limiter: Lautstärke vorher herunterdrehen!** |

Ein Wechsel der Stufe würfelt die Regler neu. In *Leise* und *Wild* bekommt ein Effekt, der den Ton verschluckt, bis zu dreimal neue Regler. Hilft das nicht, wird er übergangen und mit „stumm“ markiert. Das nächste Würfeln gibt ihm eine neue Chance.

Die Fenstergröße speichert Kumiho mit dem Projekt.

**Automation:** In der DAW lassen sich alle Einstellungen automatisieren, dazu *Kette würfeln* und *Regler würfeln*. Diese beiden sind Schalter: Jeder Wechsel auf „An“ würfelt einmal, davor muss der Schalter wieder auf „Aus“ stehen.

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
