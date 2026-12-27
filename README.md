# Schraubenspecht für GeoWorks 1 – Version 1.0

Ein Denkspiel im Wald: Bunte Hölzer sind auf ein Brett geschraubt. Wer die
Schrauben geschickt in freie Löcher versetzt, lässt ein Holz nach dem anderen
herunterfallen. Der Specht fiebert mit, und manchmal schaut ein Holzwurm aus
einem Loch. Native 8086-Anwendung für GeoWorks 1.* (Ensemble 1.2 / GeoWorks
1.28), entstanden aus
[Schraubenspecht für FreeGEOS](https://github.com/JMGeithain/FreeGEOS-Schraubenspecht).

![Spiel in GeoWorks 1.28](docs/schraubenspecht.gif)

| 64K-Treiber `BB72_64.GEO` | VGA 640 x 480 |
|---|---|
| ![64K](docs/spiel-64k.png) | ![VGA](docs/spiel-vga.png) |

Fertiges Programm: unter *Releases* oder `SPECHT.GEO` hier im Repo. Bedienung und
Installation:
[liesmich.txt](liesmich.txt). Änderungen: [CHANGELOG.md](CHANGELOG.md).

## Anders als unter FreeGEOS

- GeoWorks 1 kennt keine Bitmaps mit eigener Palette. Mit einem Treiber für 32K
  und mehr Farben (steht in der `GEOS.INI`) kommen die Bilder deshalb mit 24 Bit
  auf den Schirm, sonst gerastert mit den 16 Standardfarben. Menü *Optionen*
  schaltet um.
- Schrift ist Berkeley, höchstens 18 Punkt.
- Eine Größe mehr für EGA (640 x 350).
- Töne kommen aus dem PC-Lautsprecher.
- Sterne, Brett und Optionen stehen in `GEOWORKS\STATE\SPECHT.SAV`.

## Quelltext

| Datei | Inhalt |
|---|---|
| `app/specht.c` | Konstanten, Texte, Zustand, Eingaben, Spielstand – **hier anfangen** |
| `app/srlogik.c` | Spielablauf, Zurücknehmen, Tipp, Eingaben |
| `app/srphysik.c` | Schrauben und Hölzer: pendeln, fallen, hängen bleiben |
| `app/srbeweg.c` | Specht, Holzwurm, fliegende Schrauben, Konfetti |
| `app/srbild.c`, `app/srmal.c` | Wald, Brett, Kacheln; Bilder im Speicher zusammensetzen |
| `app/srtafel.c`, `app/srton.c` | Leiste, Knöpfe, Sprechblase, Tafeln; Klänge |
| `app/geruest.nasm`, `app/geos.h` | Verbindung zu GEOS, schnelle Schleifen, Info-Dialog |
| `app/bilder.h`, `app/daten.bin` | Palette und Maße; Bilder, Muster, Bretter (erzeugt von `tools/make_sprites.py`) |
| `tools/bretter.txt` | die 48 Bretter samt Lösungen |
| `tools/pack_geo.py`, `tools/geruest.geo` | baut die GEO-Datei: Programm, Menüs, Hilfe, Symbole, Daten |

Code und Daten liegen zusammen in einem Segment von höchstens 64 KB, der Stapel
(2 KB) woanders. Darum dürfen im C-Teil keine Zeiger auf lokale Variablen
entstehen; alles, wovon eine Adresse gebraucht wird, ist `static`. Die 395 KB
Bilder und Bretter stehen in 23 eigenen Ressourcen, die GEOS erst bei Bedarf lädt
und wieder wegwerfen darf (`KLockRes`, Kernelaufruf 491).

## Bauen und testen

Gebraucht werden `nasm`, `python3` und Open Watcom (`wcc`, `wlink`); das Watcom
aus `~/pcgeos-1-sdk-v2` wird von selbst gefunden.

```sh
sh build.sh            # SPECHT.GEO
sh build.sh alles      # dazu Bilder und Symbol neu (numpy, cairocffi)
sh tests/test.sh       # Emulator-Test (unicorn, pillow), dauert lange
sh tools/make_release.sh 1.0   # ZIP für ein Release nach out/
```

## Stand

Geprüft in GeoWorks 1.28: Basebox mit dem 64K-Treiber `BB72_64.GEO` (1024 x 768),
DOSBox 0.74 mit VGA 640 x 480 und EGA 640 x 350. Start aus dem GeoManager, Maus,
Tasten, Menüs, Hilfe, Info, Fenster verkleinern, minimieren, maximieren,
verlassen und neu starten. Im Emulator-Test ergeben alle 48 Lösungen (829 Züge)
dieselbe Prüfsumme wie unter FreeGEOS, und das schrittweise gezeichnete Bild ist
immer gleich dem ganz neu gezeichneten. Die Töne sind noch nicht angehört.

## Lizenz

Apache-Lizenz 2.0, Copyright 2026 Johannes Möller.
