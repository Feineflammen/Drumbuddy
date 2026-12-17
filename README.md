<p align="center"><img src="resources/ui/logo_drumbuddy.png" alt="DrumBuddy" width="320"></p>

# DrumBuddy

Ein Schlagzeug als VST3-Instrument für Windows. Kein Baukasten-Sound, sondern ein echtes Drumset, Schlag für Schlag aufgenommen: **Olli's Set** mit zwölf Instrumenten und 448 einzelnen Aufnahmen.

![DrumBuddy mit dem Drumset links und dem Mischpult rechts](docs/oberflaeche.png)

## Download

| Datei | Inhalt | Größe |
|---|---|---|
| [`DrumBuddy-Windows-x64.zip`](../../releases/latest/download/DrumBuddy-Windows-x64.zip) | das Plugin | ca. 1 MB |
| [`DrumBuddy-Kit-Ollis-Set.zip`](../../releases/download/v0.2.0/DrumBuddy-Kit-Ollis-Set.zip) | Olli's Set, 448 WAVs (48 kHz, 24 Bit, Stereo) | ca. 650 MB |

Plugin und Kit sind getrennt, damit ein Plugin-Update nur ein paar Megabyte groß ist. Das Kit lädst du einmal.

## Installation

1. DAW schließen.
2. `DrumBuddy-Windows-x64.zip` entpacken und den ganzen Ordner `DrumBuddy.vst3` nach `C:\Program Files\Common Files\VST3` kopieren. Windows fragt nach Administratorrechten.
3. `DrumBuddy-Kit-Ollis-Set.zip` nach `Dokumente\DrumBuddy\Kits` entpacken. Den Ordner gibt es beim ersten Mal noch nicht, einfach anlegen.
4. DAW starten, Plugins neu einlesen und **DrumBuddy** auf eine Instrumentenspur legen. Unter LIBRARY erscheint Olli's Set.

Das Plugin sucht Kits in `Dokumente\DrumBuddy\Library` und `Dokumente\DrumBuddy\Kits`, auch in Unterordnern. Weitere Ordner lassen sich unter LIBRARY hinzufügen.

## Was es kann

- **Lebendig statt Maschine:** mehrere Lautstärkestufen und bis zu fünf Varianten je Schlag, wahlweise der Reihe nach oder zufällig, ohne direkte Wiederholung.
- **Spieltechniken:** Snare in der Mitte, am Rand, als Rimshot und Sidestick. Hi-Hat geschlossen, halb offen, offen und mit dem Fuß, mit Choke. Ride auf der Fläche, der Glocke und am Rand.
- **Zum Anklicken:** Trommeln und Becken lassen sich mit der Maus anspielen, und was gerade spielt, leuchtet auf.
- **Mischpult:** pro Instrument Lautstärke, Panorama, Tune, Decay, Stumm und Solo, Velocity-Kurve und -Grenzen, Variation, MIDI-Note und Stimmenzahl.
- **Eigene Ausgänge:** Main sowie Kick, Snare, Toms, Hi-Hat, Becken und Percussion als getrennte Stereoausgänge.
- **Speichert mit dem Song:** Der Mix liegt im DAW-Projekt. Ein Grundmix pro Kit lässt sich zusätzlich unter `%APPDATA%\DrumBuddy` ablegen.
- **Ohne Fremdbibliotheken:** Win32 mit Direct2D und DirectWrite, kein JUCE und kein VSTGUI.

Die Parameter und der Projektzustand sind in [docs/parameters-and-state.md](docs/parameters-and-state.md) beschrieben.

## Eigene Kits

Ein Kit ist ein Ordner mit `kit.json` und WAV-Dateien. Das Format steht in [contracts/kit-v1/DRUMBUDDY_KIT_FORMAT.md](contracts/kit-v1/DRUMBUDDY_KIT_FORMAT.md), das Schema in [contracts/kit-v1/schemas](contracts/kit-v1/schemas). Die optionale Bildansicht mit anklickbaren Instrumenten beschreibt [docs/kit-layout-v1.md](docs/kit-layout-v1.md). Mit `contracts/kit-v1/tools/validate_kit.py` lässt sich ein Kit prüfen.

## Selbst bauen

Voraussetzungen: Visual Studio 2022 mit C++ und CMake sowie Git. In PowerShell im Hauptordner:

```powershell
.\scripts\build-windows.ps1 -Configuration Release
```

Das Skript holt einmalig das offizielle Steinberg VST3 SDK in der Version aus [docs/sdk-lock.txt](docs/sdk-lock.txt), baut das Plugin und führt alle Tests aus, einschließlich des Steinberg-Validators. Das Plugin liegt danach unter `build-windows\VST3\Release\DrumBuddy.vst3`. `scripts\install-windows.ps1` kopiert es in den VST3-Ordner.

Die Tests erzeugen ihre Test-Kits selbst aus synthetischen Tönen. Bei jedem Push baut GitHub Actions das Plugin und führt die Tests aus.

## Lizenz und Entstehung

Der Programmcode von DrumBuddy ist freie Software unter der [GNU General Public License, Version 3](https://www.gnu.org/licenses/gpl-3.0.de.html). Jeder darf ihn kostenlos benutzen, weitergeben und verändern. Wer eine veränderte Fassung weitergibt, muss sie ebenfalls unter der GPLv3 und mit Quellcode weitergeben. Der vollständige Lizenztext steht in [LICENSE](LICENSE).

**Olli's Set** steht unter [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/deed.de): Du darfst die Aufnahmen für alles verwenden, auch kommerziell und ohne Namensnennung. Das Set gehört Olli. An einem Nachmittag wurden in zweieinhalb Stunden 450 Takes aufgenommen. Danke, Olli!

Das Steinberg VST 3 SDK steht unter der MIT-Lizenz und wird beim Bauen geholt, es liegt nicht im Repository. VST ist eine Marke der Steinberg Media Technologies GmbH; DrumBuddy ist kein Produkt von Steinberg.

Idee, Vorgaben und Tests kommen von Feine Flammen. DrumBuddy ist ein Hobbyprojekt ohne Gewähr.

[Impressum](https://feineflammen.de/impressum/) · [feineflammen.de](https://feineflammen.de)
