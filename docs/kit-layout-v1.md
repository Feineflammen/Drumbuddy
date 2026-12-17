# DrumBuddy Kit-Layout v1

Ein Kit darf neben `kit.json` optional `layout.json` und transparente PNG-Dateien enthalten. Das Layout ist ausschließlich Darstellung; MIDI-, Velocity-, RR- und Choke-Bedeutung bleibt allein im Kit-v1-Vertrag.

```json
{
  "layout_version": 1,
  "canvas_width": 1200,
  "canvas_height": 800,
  "background": "ui/background.jpg",
  "instruments": [
    {
      "instrument_id": "kick",
      "image": "ui/kick.png",
      "image_active": "ui/kick_active.png",
      "x": 430,
      "y": 430,
      "width": 340,
      "height": 300,
      "z": 10
    }
  ]
}
```

`instrument_id` muss eine Instrument-ID aus `kit.json` sein. Koordinaten und Größen beziehen sich auf die Layout-Leinwand. Kleinere `z`-Werte werden zuerst gezeichnet; beim Klick gewinnt das oberste sichtbare Instrument. Der Klick gilt nur bei einem Alpha-Wert größer 8. Mitte bedeutet hohe, Rand niedrige Velocity.

`background` und `image_active` sind optional. Der Hintergrund wird zuerst über die gesamte Leinwand gezeichnet. Eine Aktiv-Ebene liegt bei einem Anschlag über dem normalen Instrument und blendet in ungefähr 250 ms aus; mehrere Instrumente können gleichzeitig leuchten. Fehlt `image_active`, zeichnet die Oberfläche einen orangen Ersatzumriss. Ältere Layouts nur mit `image` bleiben gültig.

Bildpfade sind kit-relative `/`-Pfade, dürfen keine Rückwärtsschritte oder absoluten Angaben enthalten und müssen nach kanonischer Auflösung innerhalb des Kitverzeichnisses bleiben. WIC dekodiert PNG und JPG als premultiplied BGRA. Instrumentbilder benötigen für pixelgenaues Hit-Testing einen Alphakanal. Empfohlen sind gleicher Blickwinkel, gleiches Licht, transparenter Hintergrund und konsistente Auflösung/Skalierung über alle Kits.

Fehlt `layout.json`, zeigt DrumBuddy automatisch seine native Fallback-Kitfläche. Ein fehlerhaftes Layout verhindert nicht das Laden oder Spielen des Audiokits.
