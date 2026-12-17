# Parameter- und State-Vertrag 0.2

Parameter-IDs sind permanent. Die bisherigen IDs bleiben unverändert:

| Bereich | ID-Regel | Werte |
| --- | --- | --- |
| Global | `0x100..0x104` | Master, globale Velocity-Kurve, globales Tune, Panic, RR-Modus |
| Instrument alt | `0x1000 + slot*6 + p` | Gain, Pan, Tune, Decay, Mute, Solo |
| Instrument erweitert | `0x2000 + slot*7 + p` | Ausgang, Velocity-Kurve, Velocity-Stärke, drei Grenzen, Variation |
| Instrument Zusatz | `0x3000 + slot*3 + p` | MIDI-Note, Stoppnote, Stimmenlimit |

Instrumente werden für ein unverändertes ID-Set alphabetisch nach `instrument_id` stabil auf Slots gelegt. Der State selbst speichert Einstellungen zusätzlich nach Instrument-ID. Parameter-IDs oder die beiden Basisbereiche dürfen in späteren Versionen nicht umnummeriert werden.

## Bereiche

| Parameter | Bereich | Standard | Glättung |
| --- | --- | --- | --- |
| Master | −96…+12 dB | −12 dB | 5 ms |
| Instrument Gain | −96…+24 dB | 0 dB Offset | 5 ms |
| Pan/Balance | −1…+1 | 0 | 5 ms |
| Tune | −12…+12 Halbtöne | 0 | pro Voice/Parameteränderung |
| Decay | 0…20 s bis −60 dB | 0 = natürlich | pro Sample |
| Output | 0…6 | Main | diskret |
| Velocity-Kurve | −1…+1 | 0 | pro Trigger |
| Velocity-Stärke | 0…1 | 0 | pro Trigger |
| Grenzen | 2…127, streng steigend | 32/64/96 | pro Trigger |
| Variation | 0…1 | 0,1 | pro Trigger |

Die globale SOFT/HARD-Kurve wird zuerst angewandt. Danach gilt pro Instrument mit `c` im Bereich −1…+1:

```text
mapped = round(127 * (velocity / 127) ^ (2 ^ c))
velocity_gain = (1 - strength) + strength * mapped / 127
```

Benutzergrenzen ersetzen für Artikulationen mit zwei bis vier Layern deren Auswahlgrenzen; die Layerreihenfolge folgt ihrer ursprünglichen aufsteigenden Velocity-Untergrenze. Variation wählt pro Voice unabhängig maximal ±1,5 dB und ±10 Cent, jeweils mit dem Variationswert skaliert.

Random-RR wählt gleichverteilt und schließt den zuletzt gespielten Take desselben Layers aus. RR-Zähler, Zufallszustand und laufende Voices werden nicht gespeichert. Ein neuer Bounce darf bewusst eine neue Variante ergeben.

## State

Der äußere Binärcontainer bleibt `DBVS` Version 2; dessen JSON-Nutzlast ist `state_version: 3`. v1-Master-State und v2-JSON werden beim Laden migriert. Gespeichert werden Kit-ID/-Pfad, alle globalen Werte, RR-Modus sowie sämtliche Instrumentwerte einschließlich MIDI-, Stoppnoten- und Stimmenlimit. Unbekannte zukünftige State-Versionen werden abgelehnt, ohne den aktuellen Zustand zu überschreiben.
