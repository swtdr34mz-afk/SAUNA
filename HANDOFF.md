# HANDOFF – SAUNA

Stand: 11.12.2026 · Branch `klangkern` (Entwurfs-PR) · Klangkern steht, Hörrunde 1 läuft. Nächster Schritt: Toms Feedback zu den Hörbeispielen einarbeiten, danach das JUCE-Plugin und die GUI.

## Was es ist
Der erste Physical-Modelling-Synth der Reihe, nach dem Vorbild des Erica Synths Steampipe (8 Stimmen, keine Oszillatoren).
Aufbau wie im Handbuch des Originals: STEAM (Generator: DC/Luftdruck + gefiltertes Rauschen, ADSR) → PIPE (Delay Box mit Feedback:
HP/LP im Loop, Sättigung soft/hard + Symmetrie A/B, PUSH = Push-Pull, das lässt die Pfeife schwingen, STIFFNESS/HARMONICS, SPLIT, POLARITY)
→ REVERBERATOR. 5 LFOs (je ein Ziel), Ausdruck: Wheel/Druck/Breath (CC2)/Slide (CC74) auf Steam, Pitch, LPF, HPF, Reverb. MPE (an, Kanal 1 global).

## Was steht (Branch klangkern)
- `dsp/` (ohne JUCE): `params.inc` (alle Parameter in echten Einheiten), `engine.cpp`, `presets.cpp` (Init + 7 Skizzen für die Hörrunde).
- **Stimmung:** Die Loop-Filter verstimmen (Phasenlaufzeit). Statisch kompensiert über die Obertöne 2–12, gewichtet nach Lautstärke
  (gezupft/gestrichen sitzt so). Schwingt die Pfeife (PUSH), rasten die Obertöne am Grundton ein → **AUTO TUNE** (Parameter `p_autotune`, an):
  die Stimme misst alle ~8 ms per Autokorrelation die gehörte Periode im eigenen Delay und zieht die Länge nach, pro Taste gelernt (`tuneMem`).
  Ergebnis: alle Presets innerhalb ±12 Cent (Test), meist ±3.
- Gehörschutz: NaN → Stille + Neustart, DC-Filter, Höhen über 5 kHz werden heruntergeregelt, weiche Decke bei −3 dBFS.
- Leerlauf: Stimmen enden von selbst, Hall schläft nach ~0,7 s Stille ein → keine Rechenlast.
- CPU: ~3–9 % eines Kerns bei 4–5 Stimmen (Rail Horn im Unison am teuersten).
- `tests/engine_tests.cpp`: Presets (endlich, ≤ −3 dBFS, Stimmen enden, schläft ein), Stimmung über 4 Oktaven, Blockgrößen, Screaming-Patch
  (alle Extreme, Polarity/Sym-Modus/Split), langes Release, MPE-Bend pro Note. `tools/demo/demo.cpp` rendert pro Preset eine Phrase als WAV.

## Offen / nächste Schritte
1. Toms Hörfeedback (Runde 1 = die 8 MP3s vom 11.12.) einarbeiten. Danach Init + 3 SIGNATURE (Poly, Pad, Bass) nach Recherche.
2. JUCE-Plugin: Infrastruktur aus DROHNE übernehmen (CMake/JUCE 8, build.yml mit Mac nur bei Release/PR, Auto-Release, Mac-.pkg,
   Linux VST3/LV2/Standalone, Windows nur VST3). Repo ist **öffentlich** → Windows/Mac-Builds laufen gratis mit.
3. GUI nach Baustandard 2a: Vorbild = Steampipe-Panel (Tom hat am 11.12. Fotos geschickt: schwarzes Pulverlack-Panel, graue Rahmenlinien,
   Sektionen ENVELOPE / GENERATOR / FEEDBACK / SATURATION / PATCH / DELAY BOX / FILTER / VOICE / REVERBERATOR / LFO, schwarze
   7-kantige Glanzknöpfe, rote Tasten-LEDs, OLED mit TUNE / HP COMP / LP COMP, Holzseiten). Eigener Dreh bei Farben, Vorschau zeigen.
   Die Fotos sind von Thomann (nicht ins Repo legen).
4. Ideen: .spp-Import der Steampipe-Presets (Format ansehen, 224 Byte), externe Audio-Anregung (EXT./W) als Effekt-Modus.

## Bauen / Hören
```
cmake -S tests -B build-tests && cmake --build build-tests && build-tests/engine_tests
build-tests/demo out/    # WAVs pro Preset + Pegel/CPU
```
