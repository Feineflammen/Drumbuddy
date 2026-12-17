# DrumBuddy Kit Format v1 – verbindlicher Datenvertrag

Stand: 14. November 2026. Status: verbindliche Version 1 des Austauschformats. Die zugehörigen Schema-/Referenztests prüfen den Vertrag; damit ist noch keine Integration in VST3 oder die vorhandene PWA nachgewiesen.

## 1. Geltung und Vorrang

**`DRUMBUDDY_KIT_FORMAT.md` ist die einzige gemeinsame Datenschnittstelle zwischen Sample-Automat, VST3 und PWA. Keine der drei Anwendungen darf eigene abweichende Bedeutungen für Instrument-ID, Artikulation, Velocity, Round Robin, MIDI-Mapping oder Choke-Gruppen definieren.**

Dieses Dokument definiert das fertige spielbare Instrument. Es enthält keine Recorder-GUI, Processing-Bedienlogik, VST3-Parameter-IDs oder PWA-Zustände. Die Programme bleiben eigenständig. Die gemeinsame Schnittstelle gilt jetzt; ihre praktische Integration wird nach Fertigstellung beziehungsweise Anpassung der Teile geprüft. Recorder-Eingabedaten bleiben durch die Recorder-Spezifikation definiert.

Bei Widersprüchen über Kitdaten hat dieser Vertrag Vorrang vor den Produkt-Masterprompts. Das [JSON-Schema](schemas/drumbuddy-kit-v1.schema.json), das [Referenz-Kit](reference_kit/kit.json) und die [Referenzfälle](tests/fixtures/kit_contract/selection_cases.json) sind zugehörige prüfbare Vertragsartefakte, keine alternativen Definitionen. Abweichungen zwischen ihnen sind Fehler und werden gemeinsam korrigiert; kein Programm darf daraus einen eigenen Dialekt ableiten.

MUSS bezeichnet eine Pflicht, DARF eine erlaubte Option. Produktinterne Zustände werden nicht in das Kitformat erweitert, um diesen Vertrag zu umgehen.

## 2. Hierarchie und Laufzeitdateien

```text
Kit
└── Instrument
    └── Artikulation
        └── Velocity-Layer
            └── Round-Robin-Sample
```

```text
<kit>/
├── kit.json
├── samples/
│   └── <beliebige sichere Unterordner>/<sample>.wav
└── processing.json          # optional für Player
```

Für beide Player besteht ein spielbares Kit ausschließlich aus `kit.json` und den darin referenzierten WAVs. Beide müssen dieselben exportierten Dateien nutzen können; kein separat normalisierter, verlustbehafteter oder umbenannter PWA-Samplesatz als Voraussetzung.

Ordner- und Dateinamen tragen keine Spielbedeutung. Instrument, Artikulation, Velocity oder RR dürfen niemals aus ihnen erraten werden. Ein optionales Transportarchiv ändert weder Manifest noch WAV-Inhalt; ein Archivformat ist in v1 nicht vorgeschrieben.

`processing.json` dokumentiert nur Herkunft, Bearbeitung und Reproduzierbarkeit für den Sample-Automaten. Beide Player MÜSSEN ohne diese Datei funktionieren. Recorder-Positionen, Attempt-IDs, Quellpfade, Analysewerte, Filterrezepte und ausgelassene Recorderpositionen gehören dorthin, nicht in die spielbare Kit-Hierarchie.

## 3. JSON-Grundregeln und stabile IDs

- UTF-8-JSON, ohne Kommentare, doppelte Objektschlüssel oder nicht endliche Zahlen. Kein `NaN`/`Infinity`; Zahlenwerte müssen mathematisch zum angegebenen Typ passen, Booleans sind keine Zahlen.
- IDs entsprechen `[a-z0-9][a-z0-9_-]{0,63}`: 1–64 ASCII-Zeichen, keine Leerzeichen, Umlaute oder Anzeigenamen als Schlüssel.
- `kit_id` identifiziert ein Kit; `kit_version` kann Änderungen des Inhalts benennen. `format_version` beschreibt ausschließlich das Datenformat. Aus Bestandteilen einer ID wird keine Version oder Funktion abgeleitet.
- `instrument_id` ist kitweit eindeutig; `articulation_id` innerhalb eines Instruments; `velocity_id` innerhalb einer Artikulation; `sample_id` kitweit; Choke-Gruppen-`id` kitweit.
- `display_name`, `kit_name`, `size` und andere ausgewiesene Texte sind UTF-8-Anzeigedaten, 1–256 Zeichen. Namen dürfen geändert werden, ohne IDs oder Zuordnungen zu ändern.
- Reihenfolgen von JSON-Objektschlüsseln und Instrument-/Artikulations-/Sample-Arrays haben keine verborgene Auswahlbedeutung. Velocity-Grenzen und RR-Indizes sind maßgeblich.
- Ein JSON-`default` im Schema wäre nur eine Annotation. Die nachfolgend festgelegten Fallbacks gelten auch dann, wenn der Parser keine Werte ergänzt. Die Eingabedatei wird dabei nicht verändert.

## 4. Felder des Kits

P = Pflicht, O = optional. Wenn ein optionales Objekt vorhanden ist, gelten dessen beschriebenen inneren Pflichtfelder.

| Feld | P/O | Typ und Bedeutung |
| --- | --- | --- |
| `format` | P | Exakt `"drumbuddy-kit"` |
| `format_version` | P | Ganzzahl, exakt `1` |
| `kit_id` | P | Stabile ID |
| `kit_name` | P | Anzeigename |
| `kit_version` | O | Informative Inhaltsversion als Text, keine Routinglogik |
| `set_id`, `set_name` | O | Set-ID beziehungsweise Anzeigename; ohne Setzuordnung weiterhin spielbar |
| `audio` | P | Audioformat nach Abschnitt 5 |
| `instruments` | P | Nicht leeres Array von Instrumenten |
| `defaults` | O | Gemeinsame Spielvorgaben nach Abschnitt 10 |
| `features` | O | Liste erforderlicher Fähigkeiten nach Abschnitt 11; fehlt: leere Liste |
| `choke_groups` | O | Gruppen nach Abschnitt 9; fehlt: leere Liste |
| `source` | O | Rein informative Herkunft nach Abschnitt 12 |

Ein unbekannter Formatname oder eine andere `format_version` wird als nicht unterstützt abgelehnt. Kein stilles Lesen eines Teils einer unbekannten neueren Version als v1.

## 5. Audioformat und Pfade

`audio` enthält zwingend:

| Feld | Bedeutung |
| --- | --- |
| `sample_rate` | Ganzzahl 8.000–192.000 Hz; gilt für alle Samples des Kits |
| `bit_depth` | Exakt 16, 24 oder 32 gültige PCM-Bits |
| `channels` | 1 oder 2; Standard-Kanalzahl für Samples ohne eigene `channels`-Angabe |

Die Schreibweise aus dem vorgelegten Beispiel bleibt: **`audio.channels`**, kein parallel eingeführtes `default_channels`. Ein einzelnes Sample DARF `channels: 1` oder `channels: 2` ausdrücklich überschreiben. Samplerate und Bit-Tiefe werden in v1 nicht pro Sample überschrieben. Damit sind Mono und Stereo bereits definiert, ohne Mix-Layer oder Multi-Out vorwegzunehmen.

WAV-Profil v1: RIFF/WAVE, Little Endian, unkomprimiertes Integer-PCM mit genau einem `fmt`-Chunk (Formatcode 1) und einem darauf folgenden `data`-Chunk; mindestens ein vollständiger Frame. Kein Float-WAV, RF64 oder WAVE_FORMAT_EXTENSIBLE in diesem Austauschprofil. Zusätzliche andere RIFF-Chunks dürfen vorhanden sein; der Reader darf weder einen festen 44-Byte-Header noch unmittelbar auf `fmt` folgendes `data` voraussetzen. RIFF-/Datenlängen müssen zu den tatsächlichen Bytes passen, PCM-Daten müssen frameweise vollständig sein; ungerade Chunklängen erhalten das RIFF-Padbyte, das nicht zur Framezahl zählt. Bit-Tiefe, Block-Alignment und Byte-Rate müssen exakt zusammenpassen. Maximal 2^53−1 Frames sind im Manifest darstellbar; die RIFF-Längen begrenzen einzelne Dateien zusätzlich.

Der Sample-Automat exportiert die vorhandenen DrumBuddy-Aufnahmen weiterhin standardmäßig als **48 kHz / 24 Bit / Stereo**. Die breitere zulässige Kanal-/PCM-Deklaration ist eine Eigenschaft des Austauschformats, kein Auftrag, den Recorder umzubauen.

Player dekodieren dasselbe Quell-PCM. Eine nötige Umrechnung auf die Wiedergabesamplerate erfolgt im Player und verändert keine Kitdatei. Identische Live-Ausgabebytes zwischen unterschiedlichen Backends sind nicht Teil des Vertrags.

`file` MUSS relativ zum Kit-Stamm sein und unter `samples/` liegen. Zulässig sind `/`-getrennte Segmente aus Kleinbuchstaben, Ziffern, `_` und `-`, beginnend mit Buchstabe/Ziffer; die Datei endet auf `.wav`. Gesamtlänge maximal 512 Zeichen. Keine absoluten Pfade, Backslashes, URL-Schemata, URL-Escapes, `.`-/`..`-Segmente oder Symlinks außerhalb des Kits. Die Groß-/Kleinschreibung ist verbindlich. Eine Transport-URL des Kits ist Playerkonfiguration, kein Feld des Kitformats.

## 6. Instrument, Artikulation, Layer und Sample

| Objekt | Pflichtfelder | Optionale Felder / Fallback |
| --- | --- | --- |
| Instrument | `instrument_id`, `display_name`, nicht leeres `articulations` | `size`, `midi`, `defaults` |
| Artikulation | `articulation_id`, `display_name`, `midi`, nicht leeres `velocity_layers` | `choke_group`: fehlt oder `null` = keine Gruppe |
| Velocity-Layer | `velocity_id`, `velocity_min`, `velocity_max`, nicht leeres `samples` | `display_name` als Anzeigetext |
| Sample | `sample_id`, `round_robin`, `file` | `channels`: erbt `audio.channels`; `frames`; `sha256` |

Ein Sample ist eine fertige One-Shot-Datei. Es gibt in v1 keine Sample-internen Zuschnittmarker, Loops, Mikrofonspuren oder Filterrezepte.

`frames`, wenn vorhanden, ist eine positive Ganzzahl bis 2^53−1 und MUSS exakt zur WAV-Länge passen. `sha256`, wenn vorhanden, besteht aus 64 Hex-Zeichen `0-9a-f` und bezeichnet die vollständigen unveränderten WAV-Dateibytes. Der Exporter SOLL beide Angaben für überprüfbare Exporte schreiben. Dateidaten, Format und Verfügbarkeit müssen auch ohne diese optionalen Felder geprüft werden.

Ein Dateipfad darf von mehreren ausdrücklich angegebenen Samples benutzt werden; daraus entstehen keine zusätzlichen RR-Regeln. Jede `sample_id` bleibt eindeutig.

## 7. MIDI- und Velocity-Zuordnung

Jede Artikulation enthält `midi.note` als Ganzzahl 0–127. Optionales `midi.channel` ist 1–16; fehlt es oder ist es `null`, gilt die Note auf allen 16 Kanälen. MIDI-Noten werden als Zahlen interpretiert, nicht anhand uneinheitlicher Oktavnamen.

Das optionale Instrumentobjekt `midi: {"default_note": 38}` aus dem Beispiel ist eine bevorzugte Note zur Anzeige/Vorbelegung. Sie MUSS einer ausdrücklich zugeordneten Artikulationsnote dieses Instruments entsprechen. **Sie erzeugt keine zusätzliche Route und ersetzt kein fehlendes `articulations[].midi.note`.** Es gibt keine Vererbung der Note auf alle Artikulationen und keine Auswahl der ersten Artikulation als Fallback.

Zwei Artikulationen dürfen dasselbe Paar aus MIDI-Kanal und Note nicht belegen. Eine Omni-Zuordnung kollidiert mit jeder anderen Belegung derselben Note. Dieselbe Note auf disjunkten ausdrücklich benannten Kanälen ist erlaubt. Eine ungemappte Note erzeugt weder Sample noch Choke noch RR-Fortschritt. Direkte PWA-Trigger können die vollständige Instrument-/Artikulations-ID verwenden; danach gelten dieselben Velocity-/RR-Regeln.

Velocity ist für die Auswahl eine Ganzzahl **1–127**, beide Bereichsgrenzen eingeschlossen. Jede Artikulation MUSS diesen Bereich genau einmal lückenlos abdecken. Lücken, Überlappungen und `velocity_min > velocity_max` sind ungültig. Die Reihenfolge der Layer im Array ist unerheblich. Es gibt keine fest vorgeschriebene Layerzahl oder Bedeutung von Namen wie `soft`, `medium`, `hard`.

Velocity 0 startet keine Voice und verändert keinen RR-Zähler. One-Shot-Note-Off beendet in v1 keine Voice und ist kein Choke-Trigger. Eine vorgeschaltete Schnittstelle mit anderer numerischer Velocity-Darstellung muss ihre Eingaben eindeutig auf diese Werte abbilden; die neutralen Referenzfälle arbeiten bereits mit 1–127.

Der Sample-Automat MUSS Layerbereiche aus einem ausdrücklich gewählten Mappingprofil oder Nutzervorgaben exportieren. Weder Player noch Exporter dürfen sie alphabetisch aus Namen oder allein aus einer Anzahl von Layern erraten. Das im Chat vorgelegte Snare-Beispiel mit ausschließlich Soft 1–31 ist deshalb ein Strukturausschnitt; als vollständiges spielbares Manifest braucht es die restliche Abdeckung.

## 8. Round Robin und Auswahlroutine

`round_robin` ist ausdrücklich angegeben, beginnt bei 1 und ist innerhalb eines Layers exakt die Menge `1..N`, ohne Lücken oder doppelte Indizes; N maximal 65.535. Dateinamen und Arraypositionen sind dafür ohne Bedeutung.

Der portable v1-Modus ist ausschließlich `sequential`. Pro Kombination `(kit_id, instrument_id, articulation_id, velocity_id)` existiert ein eigener Laufzeitzähler. Bei neuem Aktivieren eines Kits beginnen alle bei 1. Gültiger Treffer: Sample mit aktuellem RR-Index auswählen, anschließend zyklisch auf den nächsten Index gehen. Ein Layer mit einem Sample bleibt bei 1.

Ein gültiger ausgewählter Treffer zählt auch dann, wenn er später im Mixer stumm geschaltet wird. Ungemappte Noten, Velocity 0 und Note-Off erhöhen keinen Zähler. Ein Layerwechsel verändert nicht die Zähler anderer Layer. Transport-Stop/Start und ein Panic zum Stoppen von Voices setzen Zähler nicht automatisch zurück. Für wiederholbare Tests/Offline-Aufträge werden dieselben ausdrücklich definierten Anfangszähler verwendet. Gespeicherte Laufzeitzähler und alternative vom Nutzer gewählte Spielmodi gehören zum Playerzustand, nicht in `kit.json`.

Normative Auswahl bei neutralen Playereinstellungen:

```text
gültige Note/Kanal oder direkte Instrument-/Artikulations-ID
→ eindeutig zugeordnete Artikulation
→ genau ein Layer mit velocity_min <= Velocity <= velocity_max
→ Sample mit dem aktuellen round_robin-Index
→ Gruppen-Choke an alten Voices auslösen
→ neue One-Shot-Voice starten
→ RR-Zähler dieses Layers weiterstellen
```

Ein ungültiges Kit darf nicht durch Erraten, Umsortieren von Bedeutungen oder stilles Entfernen problematischer Einträge scheinbar spielbar gemacht werden.

## 9. Choke-Gruppen: symmetrische Exklusivität

Gruppen werden kitweit separat definiert:

```json
{
  "choke_groups": [
    {"id": "hihat", "fade_ms": 8}
  ]
}
```

Jede Definition benötigt eine eindeutige `id` und `fade_ms`, eine Zahl größer 0 bis einschließlich 1.000 Millisekunden. Eine Artikulation DARF genau einer Gruppe über `choke_group` angehören. Der Verweis MUSS existieren. Fehlt er oder ist er `null`, beeinflusst die Artikulation keine Exklusivgruppe.

**Jeder neue gültige Trigger einer Gruppe blendet alle noch laufenden älteren Voices derselben Gruppe aus, bevor die neue Voice startet.** Das gilt auch zwischen Wiederholungen derselben Artikulation und kanalübergreifend. Die neue Voice blendet sich nicht selbst aus. Für verschiedene Hi-Hats können verschiedene Gruppen benutzt werden.

V1 definiert ausdrücklich eine symmetrische Exklusivgruppe: Closed, Open, Half Open und Pedal derselben Gruppe unterbrechen sich gegenseitig. Gerichtete Regeln wie „Closed schneidet Open ab, Open schneidet Closed nie ab“ gehören nicht zu v1; dafür wird später ein ausgewiesenes Feature beziehungsweise eine neue Formatversion benötigt. `chokes` und `choke_mode` werden nicht als zusätzliche v1-Steuerfelder eingeführt.

Ausblendung: linearer Faktor zusätzlich zur bestehenden Envelope. Bei Wiedergabesamplerate R ist `N = max(1, floor(fade_ms * R / 1000 + 0.5))`. Für den alten Voice-Pegel gilt ab dem Triggerframe zusätzlich `max(0, 1 - j/N)` für Frameabstand j; nach N Frames ist die Voice beendet. Bereits laufendes Choke-Fading wird durch weitere Treffer nicht verlängert. Ereignisse am selben Frame werden in der Reihenfolge des Eingabeereignisstroms verarbeitet; das spätere Ereignis darf die vorher gestartete Voice derselben Gruppe choken.

Unabhängige Artikulationen ohne Gruppe bleiben unberührt. Choke-Fading verändert weder WAV-Datei noch gespeicherten Sample-Gain oder RR-Zähler anderer Layer.

## 10. Gemeinsame Defaults, Pegel und Panorama

`defaults` auf Kit-Ebene DARF enthalten:

- `round_robin_mode`: in v1 ausschließlich `"sequential"`; fehlt: `sequential`.
- `master_gain_db`: Zahl −96 bis +24 dB; fehlt: 0 dB.

`defaults` pro Instrument DARF enthalten:

- `gain_db`: Zahl −96 bis +24 dB; fehlt: 0 dB.
- `pan`: Zahl −1 bis +1; fehlt: 0. −1 links, 0 Mitte, +1 rechts.

Master- und Instrument-Gain sind Wiedergabevorgaben. Ihr linearer gemeinsamer Faktor ist `10^((master_gain_db + gain_db)/20)`. Technischer Export-Gain steckt bereits in den WAVs und wird nicht nochmals angewandt. Es gibt keine automatische Peak-Normalisierung beim Laden oder Triggern und keinen automatisch zusätzlichen Velocity-Amplitudenfaktor; neutral ist dieser Faktor 1. Die Auswahl der aufgenommenen Layer erhält deren natürliche Dynamik.

V1-Pan ist eine einfache lineare Balance: erst Mono nach L/R duplizieren oder Stereo L/R übernehmen, dann `L *= 1 - max(pan, 0)` und `R *= 1 + min(pan, 0)`. In Mittelstellung bleibt Stereo unverändert; die Balance vertauscht oder mischt keine Kanäle. Eine andere Pan-Law darf nicht still als dieselbe Kitvorgabe interpretiert werden.

Tune, Decay, zusätzliche Velocity-Kurven, Mute/Solo, Effekte und andere Live-Eingriffe sind Playerfunktionen und Playerzustand. Gemeinsame Auswahltests verwenden neutrale Einstellungen, insbesondere unveränderte Velocity und keine zusätzliche Velocity-Gainkurve. Ein Player darf die Bedeutung der Kit-IDs und Grenzen auch bei Live-Eingriffen nicht ändern. Polyphoniebedingtes Summenclipping ist kein Anlass, die Kitdateien individuell umzunormalisieren.

## 11. Features und optionale Erweiterungen

`features` enthält **erforderliche** Fähigkeiten, keine unverbindliche Beschreibung. Werte sind eindeutige IDs; Duplikate sind ungültig. Alle konformen v1-Player unterstützen:

| Feature | MUSS deklariert werden, wenn … |
| --- | --- |
| `velocity_layers` | mindestens eine Artikulation mehrere Layer hat |
| `round_robin` | mindestens ein Layer mehrere Samples hat |
| `choke_groups` | Gruppen definiert oder referenziert werden |

Ein Feature darf zur Beschreibung auch deklariert sein, wenn das aktuelle Kit den zugehörigen Mehrfachfall noch nicht nutzt. Fehlt eine verwendete Deklaration, ist das Manifest ungültig. Ein unbekanntes erforderliches Feature muss vor Wiedergabe als **nicht unterstützt** gemeldet werden; niemals ignorieren und falsch spielen.

Unbekannte optionale Felder dürfen ignoriert werden, sofern ihre Ignorierung keine Pflichtbedeutung ändert. Neue Daten, die für korrektes Spielen nötig sind, MÜSSEN deshalb über ein entsprechendes erforderliches Feature oder eine neue Formatversion angekündigt werden. Nur ein zusätzliches unbekanntes Feld reicht dafür nicht. `close_room_layers`, `multi_output`, `alternate_mix` und `body_wires` sind in v1 nicht definiert oder aktiviert.

Das Schema lässt zusätzliche Felder zu. Diese Offenheit legitimiert keine privaten Dialekte mit anderer Velocity-, MIDI- oder Choke-Bedeutung. Breaking Changes an bestehenden Bedeutungen erfordern eine neue Formatversion.

## 12. Optionale Herkunft und Teil-Kits

Das optionale `source`-Objekt DARF informative Texte `generator` und `generator_version`, `processing_file: "processing.json"` sowie `export_scope: "complete"` oder `"partial"` enthalten. Die Verarbeitungshinweise sind keine Wiedergabevoraussetzung; auch ein Verweis auf fehlende `processing.json` macht das Spielkit nicht ungültig.

Ein bewusst exportiertes Teil-Kit enthält nur vollständig spielbare Instrumente/Artikulationen/Layer und vermerkt `source.export_scope: "partial"`. Auch dann gilt die vollständige Velocity-Abdeckung für jede enthaltene Artikulation. Fehlen einzelne RR-Versuche, werden die tatsächlich exportierten Samples im Layer mit neuen zusammenhängenden RR-Indizes versehen; die ursprünglichen Recorderpositionen bleiben ausschließlich in `processing.json` nachvollziehbar. Keine defekten Platzhalter für fehlende WAVs in `kit.json`.

Ohne Herkunftsangaben ist ein ansonsten gültiges Kit spielbar. Kein Player darf aus ihrem Fehlen oder Inhalt eine andere Sampleauswahl ableiten.

## 13. Vollständiges Strukturbeispiel

Dieses Beispiel übernimmt die vorgelegte Snare-Struktur und ergänzt zwei vollständige Bereiche. Die andere Layerzahl und andere Bereichsgrenzen sind ausdrücklich deklarierte Beispieldaten, keine allgemeine Vorgabe. Die referenzierten WAVs sind im Referenz-Kit vorhanden.

```json
{
  "format": "drumbuddy-kit",
  "format_version": 1,
  "kit_id": "example_snare",
  "kit_name": "Snare example",
  "set_id": "olli_set",
  "audio": {"sample_rate": 48000, "bit_depth": 24, "channels": 2},
  "features": ["velocity_layers", "round_robin"],
  "defaults": {"round_robin_mode": "sequential", "master_gain_db": 0.0},
  "instruments": [
    {
      "instrument_id": "snare",
      "display_name": "Snare",
      "size": "14\"",
      "midi": {"default_note": 38},
      "articulations": [
        {
          "articulation_id": "center",
          "display_name": "Center",
          "midi": {"note": 38},
          "choke_group": null,
          "velocity_layers": [
            {
              "velocity_id": "soft", "velocity_min": 1, "velocity_max": 63,
              "samples": [
                {"sample_id": "snare_soft_rr01", "round_robin": 1, "file": "samples/snare_soft_rr01.wav"},
                {"sample_id": "snare_soft_rr02", "round_robin": 2, "file": "samples/snare_soft_rr02.wav"}
              ]
            },
            {
              "velocity_id": "hard", "velocity_min": 64, "velocity_max": 127,
              "samples": [
                {"sample_id": "snare_hard_rr01", "round_robin": 1, "file": "samples/snare_hard_rr01.wav"},
                {"sample_id": "snare_hard_rr02", "round_robin": 2, "file": "samples/snare_hard_rr02.wav"}
              ]
            }
          ]
        }
      ]
    }
  ]
}
```

## 14. Schema, semantische Validierung und Audiodaten

Das [maschinenlesbare Schema](schemas/drumbuddy-kit-v1.schema.json) verwendet JSON Schema Draft 2020-12. Pflichtfelder, Typen, Wertebereiche und optionale Felder sind dort strukturell beschrieben. Die Trennung von Pflichtfeldern und zulässigen zusätzlichen Eigenschaften folgt den [offiziellen JSON-Schema-Regeln für Objekte](https://json-schema.org/understanding-json-schema/reference/object).

**Ein Schema-OK allein reicht nicht für ein gültiges Kit.** Zusätzlich MÜSSEN geprüft werden:

1. Eindeutigkeit der IDs im jeweiligen Geltungsbereich.
2. Eindeutige MIDI-Kanal-/Notenrouten und konsistente `default_note`.
3. Lückenlose, überlappungsfreie Velocity-Abdeckung 1–127 pro Artikulation.
4. RR-Indizes genau 1..N und gültige Choke-Verweise.
5. Vollständige Featuredeklarationen und unterstützte erforderliche Features.
6. Sichere, portable relative Dateiverweise und Verfügbarkeit aller WAVs.
7. Tatsächliches RIFF-/PCM-Format, vollständige Framezahl und gegebenenfalls SHA-256.

Fehlende Pflichtfelder oder Dateien, beschädigte WAVs, ungültige Referenzen und widersprüchliche Zuordnungen sind Fehler. Fehlende Wiedergabefähigkeit für eine neuere Formatversion oder ein erforderliches Feature ist ein verständlicher Nicht-Unterstützt-Status. Kein stiller Ersatz durch ein anderes Sample. Ein fehlendes optionales Herkunftsdokument ist dagegen kein Fehler.

Der [Entwicklungsvalidator](tools/validate_kit.py) ist ein getrenntes Python-Werkzeug, keine Laufzeitbibliothek für Recorder, VST3 oder PWA. Er prüft Struktur, gemeinsame Semantik und WAVs. Seine JSON-Ausgabe enthält `valid` und Fehler mit `code`, `path`, `message`. Stabile Kategorien sind `json`, `json_number`, `schema`, `id`, `duplicate_id`, `midi_collision`, `default_note`, `velocity_range`, `velocity_coverage`, `rr_sequence`, `choke_reference`, `missing_feature`, `unsupported_feature`, `sample_path` und `wav`. Ein Nicht-OK liefert Exitcode 1.

## 15. Referenz-Kit und gemeinsame Prüffälle

[reference_kit/kit.json](reference_kit/kit.json) ist ein vollständiges kleines Kit mit sieben WAVs: Kick, Snare Soft/Hard mit je zwei RR-Samples und Hi-Hat Open/Closed für den Choke-Test. Sämtliche WAVs sind ausdrücklich **synthetische Testsounds**, 48 kHz / PCM 24 Bit / Stereo. Sie sind keine echten Drumaufnahmen oder musikalischen Qualitätsreferenzen. Für das Laden wird keine `processing.json` benötigt.

[reference_kit/README.md](reference_kit/README.md) beschreibt die Inhalte. [generate.py](reference_kit/generate.py) kann genau diese Testdateien wieder erzeugen; es liest oder verändert keine Recorder-Sessions. SHA-256 und Framezahlen stehen im Manifest.

[selection_cases.json](tests/fixtures/kit_contract/selection_cases.json) definiert gemeinsame neutrale Auswahlfälle mit ausdrücklichem Anfangszustand: Velocity-Grenzen, getrennte RR-Zähler, Umschalten zwischen Layern, ungültige Noten/Velocity 0 und Choke-Gruppenaktionen. Diese Datei ist ein Testartefakt außerhalb des Spielmanifests und wird nicht für die Wiedergabe benötigt.

Entwicklungsprüfung vom Projektverzeichnis aus:

```sh
.venv/bin/python -m pip install -r requirements-kit-validation.txt
.venv/bin/python tools/validate_kit.py reference_kit
.venv/bin/python -m unittest tests.test_kit_contract -v
```

`jsonschema` wird nur für diese Entwicklungswerkzeuge benötigt. Die C++-/SDK-Vorgaben des VST3 und die native Recorder-/Sample-Automat-Laufzeit erhalten dadurch keine neue Fremdbibliotheksabhängigkeit.

Die gemeinsamen Tests prüfen außerdem absichtlich ungültige Varianten: doppelte IDs, MIDI-Kollision, Velocity-Lücke/-Überlappung, doppelte RR-Nummer, fehlende Gruppe, unbekanntes Feature, Pfadflucht, fehlende/abgeschnittene WAV und falsches Audioformat. Mono-Override und unbekannte rein optionale Metadaten müssen dagegen funktionieren.

## 16. Abnahme des tatsächlichen Zusammenspiels

Ein Export des Sample-Automaten MUSS diesen Datenvertrag und den Validator bestehen. Danach laden VST3 und die angepasste bestehende PWA **dieselben** Manifest-/WAV-Bytes, führen die gemeinsamen Referenzfälle aus und prüfen Choke-Verhalten, Gain/Pan-Fallbacks und Layerdynamik.

Das Kit MUSS nach Verschieben an einen anderen Ort ohne Recorder- oder Processing-Verzeichnis spielbar sein. Ladezeit und Speicherbedarf werden zusätzlich mit einem vollständigen realen Kit auf den jeweiligen Zielsystemen geprüft. Die synthetischen Fixture-/Validator-Tests sind eine Voraussetzung dafür, aber kein Nachweis einer schon durchgeführten VST3-/Browser-Integration.
