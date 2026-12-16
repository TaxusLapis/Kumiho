# Kumiho – Spezifikation

Kumiho ist ein VST3-Effekt. Er lädt zufällig ausgewählte, auf dem Rechner installierte VST3-Effekte in sich, schaltet sie zu einer Kette und stellt ihre Parameter zufällig ein. Der Name kommt vom neunschwänzigen Fuchs der koreanischen Sage, der wie die Sirenen lockt und verschlingt: neun Schwänze, neun Plätze.

Schwesterprojekt von [Sirens](https://github.com/TaxusLapis/Sirens), das dasselbe mit Ableton-Werkseffekten macht.

## Entscheidungen

| Thema | Entscheidung | Grund |
|---|---|---|
| Form | VST3 für Windows, dazu eine Standalone-Version zum Testen | wie Tonnetz |
| Technik | C++ mit JUCE 8.0.15, CMake | schon bei Tonnetz im Einsatz; JUCE kann VST3s scannen, laden und anzeigen |
| Geladene Effekte | nur VST3, nur Audio-Effekte mit Stereo-Ausgang | VST2 braucht eine Lizenz, die Steinberg nicht mehr vergibt; Instrumente und MIDI-Effekte passen nicht in die Kette |
| Ableton-Werkseffekte | nicht möglich | ein VST kann sie nicht laden, dafür gibt es Sirens |
| Automation fremder Regler | nicht im Prototyp | später eventuell Makro-Regler |
| Lizenz, Repo | AGPLv3, eigenes Repo | wie Sirens |

## Anforderungen

- **K1 Scan:** Kumiho durchsucht die üblichen VST3-Ordner, jede Datei in einem eigenen Hilfsprozess. Stürzt ein Plugin dabei ab oder antwortet es 60 Sekunden lang nicht, kommt es auf die Sperrliste, und der Scan läuft weiter. Das Ergebnis gilt für alle Instanzen und wird gespeichert; spätere Scans prüfen nur neue und geänderte Dateien.
- **K2 Pool:** Häkchenliste aller gefundenen Effekte mit Suche. Nach dem Scan sind alle an. Kumiho selbst ist nie im Pool.
- **K3 Kette würfeln:** 1 bis X Effekte, X einstellbar von 1 bis 9. Derselbe Effekt kommt höchstens W-mal vor, W von 1 bis X.
- **K4 Wechsel:** Die alte Kette spielt weiter, bis die neue fertig geladen ist. Dann blendet Kumiho in etwa 50 ms über.
- **K5 Parameter würfeln:** auch einzeln, ohne die Kette zu ändern. Stärke 0–100 % mischt zwischen aktuellem und zufälligem Wert. Ausgenommen sind der Hauptschalter (Bypass, Power), Programm- und Presetwahl, MIDI-Controller, Einstellungen der Oberfläche (Tooltips, Farbschema, Oversampling …), namenlose Parameter und solche, die das Plugin als nicht automatisierbar meldet.
- **K6 Wildheit** mit den Icons aus Sirens; ein Wechsel würfelt die Parameter neu:
  1. *Leise* (Panda): Regler für Lautstärke, Gain, Drive und Feedback nie über dem Standardwert, Limiter am Ende.
  2. *Wild* (Moo Deng): voll zufällig, Limiter am Ende.
  3. *Chaos* (Mandrake): voll zufällig, ohne Limiter.
- **K7 Stille** (nur Leise und Wild): In beiden Stufen fallen Pegel-Regler höchstens ein Viertel des Wegs unter ihren Standardwert, und Mute, Solo und Kill bleiben auf ihrem Standardwert. Drückt ein Effekt den Ton eine Sekunde lang unter 1 % (−40 dB) dessen, was vorn in die Kette geht, würfelt Kumiho seine Parameter neu, höchstens dreimal. Danach geht er auf Bypass und wird markiert. Der Schutz beobachtet jeden Effekt nur 10 Sekunden lang nach dem Würfeln und nicht bei offenem Fenster, damit er keine Einstellungen von Hand überschreibt.
- **K8 Notbremse** (alle Stufen): Liefert ein Effekt ungültige Werte (NaN, unendlich), wird er sofort auf Bypass gesetzt und markiert.
- **K9 Fixierung:** je Effekt *frei*, *Ort*, *Anfang* oder *Ende*, mit den Regeln aus Sirens. Fixierte Effekte behalten beim Würfeln ihre Parameter und zählen bei X und W mit. Sind alle Plätze fixiert, bleibt die Kette und Kumiho sagt, warum.
- **K10 Bypass:** je Platz und für die ganze Kette, ohne Knacksen und ohne Zeitversatz: 20 ms Überblendung auf das Eingangssignal, verzögert um die gemeldete Latenz. Umgangene Effekte rechnen weiter, und die Latenz von Kumiho bleibt gleich. Der Bypass gehört zum Platz; mit einem fixierten Effekt wandert er mit.
- **K11 Originalfenster:** Ein Klick öffnet die Oberfläche des Herstellers. Effekte ohne eigene Oberfläche bekommen eine einfache Reglerliste.
- **K12 Timer:** alle N Takte (während der Wiedergabe) oder N Sekunden, umschaltbar zwischen *Kette* und *Nur Parameter*. Lädt noch eine Kette, fällt der Schritt aus. Ein Rücksprung in einer Schleife zählt als Taktwechsel.
- **K13 Speichern:** Das Ableton-Set merkt sich Kette, Einstellungen jedes Effekts, Fixierungen, Bypass und die Fenstergröße. Fehlt ein Effekt beim Laden, bleibt sein Platz als „fehlt“ markiert und leitet den Ton durch; seine Daten gehen nicht verloren.
- **K14 Automation in Live:** Kette würfeln, Parameter würfeln, Stärke, Wildheit, Bypass gesamt und Bypass je Platz (1–9).
- **K15 Latenz:** Kumiho meldet Live die Summe der Latenzen aller Effekte.

## Aufbau

| Baustein | Aufgabe |
|---|---|
| `Dice` | reine Würfel-Logik ohne Audio, übertragen aus `core.js` von Sirens |
| `PluginPool` | Scan-Ergebnis, Häkchen, Sperrliste |
| `KumihoScanner.exe` | Hilfsprozess für den Scan, liegt im VST3-Paket |
| `Chain` | hält die geladenen Effekte, verarbeitet Audio, Bypass, Überblendung, Latenz |
| `PluginProcessor` | Parameter, Timer, Speichern, Limiter, Stille-Erkennung |
| `PluginEditor` | Kettenleiste mit neun Plätzen, Regler, Icons, Pool-Ansicht |

## Reihenfolge

Nach jedem Schritt gibt es etwas zum Ausprobieren. Alle fünf Schritte sind gebaut. Test in Ableton am 16.12.2026 bestanden: Klang und Originalfenster, Bypass ohne Knacksen, Timer im Takt, gleicher Klang nach dem Neuladen des Sets.

1. **Scan und Pool** (K1, K2) in der Standalone-Version. *Fertig, wenn* alle installierten VST3s gescannt sind und ein absichtlich abstürzendes Test-Plugin nur auf der Sperrliste landet.
2. **Kette** (K3, K4, K8, K11, K13, K15). *Fertig, wenn* eine gewürfelte Kette in Ableton klingt und nach Speichern und Neuladen des Sets gleich ist.
3. **Parameter und Schutz** (K5, K6, K7). *Fertig, wenn* Leise und Wild in Tests nie über 0 dBFS kommen und stumme Effekte erkannt werden.
4. **Fixierung, Bypass, Timer, Automation** (K9, K10, K12, K14).
5. **Oberfläche, README, Build** im Ordner `release`.

## Bekannte Grenzen

- **Absturz im Betrieb:** Die geladenen Effekte laufen im Prozess von Ableton. Stürzt einer ab, stürzt Ableton mit ab. Nur der Scan ist davor geschützt. Vor jedem Laden merkt sich Kumiho den Effekt; ist Live beim Laden abgestürzt, wird er beim nächsten Start gesperrt.
- **Würfeln kann Fehler in Effekten auslösen:** Von 79 installierten Effekten hielten 78 einem Belastungstest stand (300-mal Regler würfeln bei laufendem Ton). `Crystalline` stürzt ab, sobald sich „Start Time Sync“ während der Wiedergabe ändert; Kumiho würfelt diesen Regler deshalb nie.
- **Stocken beim Laden:** JUCE erzeugt VST3-Effekte auf dem Thread der Bedienoberfläche. Der Ton läuft weiter, aber das Fenster von Live kann je Effekt kurz stehen bleiben. Kumiho lädt deshalb einen Effekt nach dem anderen und nicht alle am Stück.
- **Latenzwechsel:** Ändert sich die Latenz der Kette, gleicht Live neu ab. Das kann kurz hörbar sein.
- **Fixierte Effekte laden beim Würfeln neu:** Die alte Kette spielt bis zur Überblendung weiter, deshalb entsteht eine Kopie aus dem gespeicherten Zustand. Hallfahnen reißen ab, ein offenes Fenster schließt sich, und was der Effekt nicht speichert, geht verloren.
- **Bypass und Latenz:** Der Ausgleich vertraut auf die Latenz, die der Effekt meldet, bis höchstens eine Sekunde.
- **Kopierschutz:** Nicht freigeschaltete Plugins können beim Scan oder Laden Fenster öffnen. Solche Plugins am besten im Pool abwählen.
- **Schutz nach Namen:** Ob ein Regler laut macht, erkennt Kumiho nur an seinem Namen. Verlässlich ist in *Leise* und *Wild* der Limiter, in *Chaos* nichts. Der Limiter greift sofort und ohne Latenz bei 0 dBFS; darunter lässt er den Ton unverändert.
- **Speichern hängt vom Effekt ab:** Kumiho sichert, was der Effekt selbst als Zustand liefert. `bx_rockrack V3 Player` zum Beispiel vergisst dabei seinen Regler „Master Out“.
