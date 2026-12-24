# HANDOFF – SAUNA

Stand: 11.12.2026 · Branch `klangkern` (Entwurfs-PR) · Klangkern steht, Hörrunde 1 läuft. Nächster Schritt: swtdr34mz' Feedback zu den Hörbeispielen einarbeiten, danach das JUCE-Plugin und die GUI.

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

## Recherche Klangcharakter (11.12.2026)
- Der Steampipe stammt von Martijn Zwartjes (112dB) und geht auf sein Reaktor-Ensemble **SteamPipe** (2004, Reaktor-Library) zurück.
  Laut NI-Handbuch (Classic Instrument Guide) läuft der Pipe-Pfad: getunte Delay → **Allpass (an/aus, eigene Stimmung gegen die Delay =
  Glas/Metall/Glocken, DIFFUSION = hallartige Streuung wie Luft an harter Rohrwand)** → Saturator (Sättigung ↔ Clipping) → MW-Filter
  (1-Pol HP + 1-Pol LP, je Stellung Wheel unten/oben + Keytrack). FeedBack: RT, DAMP, **K-TRACK (hohe Töne stärker gedämpft)**. ERR = kleine
  zufällige Verstimmung. Hall R66: Predelay, L/R-Versatz, Size, Zeit, LP, Low/High-Dämpfung, Zeit und Pan per Sinus- **und** Zufalls-LFO moduliert.
- Der Hall des Hardware-Steampipe kommt sehr wahrscheinlich aus derselben Linie wie 112dB Redline Reverb (Kern aus Zwartjes' Rev-6/Space Master):
  ein einziger Kernalgorithmus, warm, dicht, sehr wenig CPU. Testberichte: „fantastischer Hall“, lange reiche Fahnen; Demos fast immer mit viel Hall.
- Reviews: roh/organisch, kann schnell chaotisch kippen (Feedback); trocken immer noch gut.
- Konsequenz für SAUNA: Allpass-Diffusion im Rohr, Dämpfung mit Keytrack, ERR/Drift je Stimme, Hall komplett neu (Eingangsdiffusion,
  dichte modulierte FDN mit Zufallsmodulation, weiche Dämpfung) – das ist der „superweich und detailliert“-Teil.
- swtdr34mz nimmt Referenzaufnahmen auf (siehe Liste im Chat 11.12.): nur als Maßstab für den Charakter, keine Presets nachbauen.

## Runde 2 (11.12.2026, nach swtdr34mz' Referenzaufnahmen SP_1–SP4)
- Analyse der Aufnahmen: lange, gehaltene Flächen, sehr breiter Hall (Seite ≥ Mitte), saubere Obertonlinien bis ~4 kHz mit
  dunklem Rauschteppich dazwischen, fast nichts über 6 kHz. SAUNA war zu verrauscht zwischen den Obertönen → DC/Noise und Noise-Cutoff
  tiefer, Keytrack höher, LPF etwas offener (+38 st).
- Stimmen rechnen mit doppelter Abtastrate (OS = 2), der Bus geht einmal per Half-Band (47 Taps) zurück: weniger Körnigkeit in der Sättigung.
- Neu im Rohr: DIFFUSION + DIFFUSION TUNE (Schroeder-Allpass, Länge gegen das Rohr gestimmt, wie im Reaktor-Original), DECAY KEYTRACK,
  DRIFT mit langsamem Wandern je Stimme.
- REVERBERATOR neu: Figure-8-Plattentank (Dattorro-Topologie), Eingangsdiffusion, Sinus- + Zufallsmodulation (SPIN), BASS/TREBLE im Tank,
  SIZE bis „Kathedrale“ (T60 bis 45 s), MIX 0..100 % nass (gleiche Leistung). swtdr34mz: massiver Hall ist Pflicht.
- Firmware 1.1 des Originals: Voice Spread (haben wir), LFO 0,01–50 Hz (übernommen).
- GUI-Referenz: swtdr34mz' Foto vom 11.12. (Panel frontal auf schwarzem Grund).

## Runde 3 (11.12.2026): Realismus – swtdr34mz will alles in die erste Version
- EXCITER: STEAM (Original), REED (Rohrblatt-Tabelle, geschlossenes Ende), JET (Jet-Delay + Kubik; Phase der Kreuzung
  analytisch kompensiert, Rest-Faktor 1,152 gemessen, dann Auto Tune), LIPS (resonante Lippe als Bandpass, Öffnung lässt
  den Atem stoßweise durch; Rohr doppelt so lang, die Lippe wählt den Naturton). Pegel je Modus angeglichen (MG[]).
- EMBOUCHURE (Biss / Jetlänge / Lippenspannung), BELL (Höhen-Abstrahlung, nur im Gehörten), BRASSINESS (Wellenaufsteilung:
  Delay wird mit dem Druck kürzer), CHIFF (Anblasgeräusch durch den Steam-Filter), Atemrauschen reitet auf der Schwingung.
- Artikulation: Zungenstoß nach Velocity, Legato = kurzer Atem-Einbruch statt Neueinsatz. VIBRATO koppelt Tonhöhe, Pegel und
  Helligkeit, setzt nach dem Ansatz ein. ENSEMBLE: im Unison setzen die Stimmen zufällig 4–34 ms versetzt ein.
- MPE: Bend-Bereich eigener Parameter (48), Slide ruht in der Mitte (bipolar), Standard: Druck/Breath → Steam,
  Slide → Embouchure, Wheel → LPF (Überblasen). Osmose-Profil: im Plugin als Preset-Hinweis/Menü noch bauen.
- Auto Tune merkt sich pro Exciter und Taste. Tests: jeder Exciter über 4 Oktaven ±15 Cent, Screaming je Exciter.

## Plugin + GUI (11.12.2026, abends)
- JUCE-Plugin steht: src/PluginProcessor.* (Parameter in echten Einheiten, MPE-Kanäle, PLAY = C3 halten, Meter, Presets .sna in
  Documents/SAUNA/Presets, Import/Ordner/Speichern im Display-Menü), src/PluginEditor.* (Panel 1600 x 990, Layout 1:1 nach dem Foto
  des Originals vermessen: Faktor 1600/2440 auf Fotopixel), src/ui/SaunaUi.* (Michroma als Panel-Schrift, OFL; 7-lappige Glanzknöpfe als
  Höhenfeld-Render, drehen sich als Ganzes, 10 Bilder pro 51,4°-Periode, Lampe links; Tasten mit roter LED; OLED hinter Rauchglas).
  Infrastruktur aus DROHNE (Workflows, .pkg, swtd-remote, SectionZoom, WindowSize, SwtdHelp).
- STUDIO-Taste (zwischen den Encodern) klappt die linke Panelhälfte um: EXCITER (STEAM/REED/JET/LIPS + EMBOUCHURE, BELL, BRASSINESS,
  CHIFF), PIPE (Diffusion, Comp, Voice Spread, SYM B), EXPRESSION-Matrix 4 x 6, PLAYING (Vibrato, Bend-Bereiche).
- Belegung: EXT./W-Platz = MPE-Taste, TUNE-Taste = Auto Tune, SYNC = LFO auf Host-Tempo, LFO SELECT wählt, welche LFO die vier Knöpfe
  stellen; Ziel per Klick aufs Display. Encoder links = Programm (Klick: Liste), rechts = Exciter (Klick: STUDIO).
- Factory: Init + 3 SIGNATURE (HOT STONES Poly, AUFGUSS Pad, KESSELDRUCK Bass). tools/demo/signature.cpp rendert sie.
- Screenshot: `cmake -B b -DSAUNA_SNAPSHOT=ON && cmake --build b --target SaunaShot && xvfb-run -a -s "-screen 0 1920x1080x24"
  b/SaunaShot_artefacts/Release/SaunaShot out.png 1.0 <programm> <studio 0/1>` (ZOOM=n: eine Sektion).
- GUI nach swtdr34mz' Vorgabe (11.12., 21:52) neu: Knopf = BA-55s Erica-Glanzknopf (Höhenfeld mit Rock, 7 Lappen, Studio-Fenster
  in der Spiegelung, Lampe RECHTS OBEN, Schatten nach links unten, 36 Winkel pro Größe im Hintergrund-Pool), Panel = HOLYMOLYs
  Pulverlack (coatHeight/makeCoat/makeGlint, Lampe gespiegelt im Lack, hier rechts oben) über Face, Band und Platten, Druck darüber.
  Tasten/LEDs/Display-Glas auf die Lampe rechts oben umgestellt, Art.cpp-LAMP (Holz) ebenso. Meter-LEDs: Glow im eigenen Kasten.
- Noch offen für den Release: Manual auf der Homepage (tools/manuals/content.py, Slug sauna) + Tooltips daraus, Welcome-Card,
  Homepage-Karte, Feinschliff der Knopf-Optik nach swtdr34mz' Blick, Osmose-Test (MPE-Bend 48 Standard).

## Offen / nächste Schritte
1. swtdr34mz' Hörfeedback (Runde 1 = die 8 MP3s vom 11.12.) einarbeiten. Danach Init + 3 SIGNATURE (Poly, Pad, Bass) nach Recherche.
2. JUCE-Plugin: Infrastruktur aus DROHNE übernehmen (CMake/JUCE 8, build.yml mit Mac nur bei Release/PR, Auto-Release, Mac-.pkg,
   Linux VST3/LV2/Standalone, Windows nur VST3). Repo ist **öffentlich** → Windows/Mac-Builds laufen gratis mit.
3. GUI nach Baustandard 2a: Vorbild = Steampipe-Panel (swtdr34mz hat am 11.12. Fotos geschickt: schwarzes Pulverlack-Panel, graue Rahmenlinien,
   Sektionen ENVELOPE / GENERATOR / FEEDBACK / SATURATION / PATCH / DELAY BOX / FILTER / VOICE / REVERBERATOR / LFO, schwarze
   7-kantige Glanzknöpfe, rote Tasten-LEDs, OLED mit TUNE / HP COMP / LP COMP, Holzseiten). Eigener Dreh bei Farben, Vorschau zeigen.
   Die Fotos sind von Thomann (nicht ins Repo legen).
4. Ideen: .spp-Import der Steampipe-Presets (Format ansehen, 224 Byte), externe Audio-Anregung (EXT./W) als Effekt-Modus.

## Bauen / Hören
```
cmake -S tests -B build-tests && cmake --build build-tests && build-tests/engine_tests
build-tests/demo out/    # WAVs pro Preset + Pegel/CPU
```

## Bug check against the known release bugs (11.12.2026)
- FL close hang: no statics alive (knob pool, coat/glint caches, fonts freed in Resources dtor, ImageCache released) – ok.
- Crackle on knob moves: loop coefficients, push, volume, diffusion (20 ms, fractional), mix/master and the whole reverb (200 ms glide) now smoothed per sample. Sweep test /tmp/clicks: only Tune (semitone steps), LIPS embouchure (natural register jump) left.
- Start size / saved scale: 4K → 100 %, 1366×768 → 869×538; remembered size clamped to screen – ok.
- Knobs rotate as a whole (pre-rendered 36 angles), GUI CPU low (background cached per page/scale, knob pictures on ThreadPool(2)).
- Idle: render() returns early when no voice, reverb asleep – ok.
- Right-click host menu changes no parameter; pluginval strictness 8 (Linux VST3) SUCCESS.
- NEW: auto tune looked every 24 control steps regardless of rate → at 192 kHz too slow, REED/LIPS +19 c. Now every ~8 ms at any rate; test `sample rates` (44.1/96/192 kHz, every exciter) catches it.

## 11.12.2026 late
- Wood cheeks: stained oak like the original photos (colour measured, pale pores), tint overlay removed.
- LFO SELECT looked see-through: ledDot left a translucent colour set, drawImage took its opacity. paintKnob now sets opacity 1.
- Preset order: Init, KESSELDRUCK (opens with it), HOT STONES, AUFGUSS. Tests/demo look presets up by name.
- Crackle with KESSELDRUCK, huge room + filter sweep: output ran into the soft knee at 0.5 and the old limiter (0.4 ms attack on the peak envelope) moved the gain inside the wave. Now 1 ms look-ahead limiter at 0.62 (gain smoothed, latency reported), knee 0.64, reverb wet x1.0 instead of x1.4. Test bigRoomSweep.
- Release click (LIPS, mono glide, LPF open): x.fb jumped from DECAY to RELEASE t60 on note off inside the lip junction. Now cFb smoothed (20 ms). Test releaseClick (every exciter).
- MPE with a real controller: not tested in-house, left to users (feedback via Discord). Before release still: manual + tooltips, Welcome card, homepage card.

## Released
- v0.1.0 out on 12.12.2026 (Windows, macOS .pkg/.zip, Linux). Homepage card + manual (manuals/sauna/), Discord post in #vst. Next changes: new branch, notes under ## Unreleased.
- HiDPI fix (Cubase 15, Windows 11 report): editor overrides setScaleFactor, refits with host scale vs display scale; SwtdHelp fitToScreen counts the editor transform (rechecks at 300 and 1500 ms). Snapshot HIDPI=1 checks 1/1.5/2/3. To roll out to all plugins (swtd-common) once confirmed.

## 13.12.2026 evening: REVERB key (Discord wish)
- REVERB key in the PLAY/TUNE box (PLAY 1280, TUNE 1356, REVERB 1432; lit = reverb on, drives R_BYPASS).
- Engine: `revOff` = bypass or MIX < 0.0005 → wet fades to 0, dry to 1, then `rev.clear()`; the reverb is not computed until switched on again. `Engine::reverbRunning()` for tests; test `reverbOff` (no click, not computed, MASTER still works, comes back).
- Manual (content.py sauna: REVERB ON, MIX, MASTER VOLUME) and TipsText.h updated.

## 14.12.2026: knobs flicked, controls audit (PR #7 knob-flick, PR controls-audit)
- Knob pointer jumped one lobe back at the 36-step wrap (SaunaUi.cpp paintKnob: qi not q for the angle). BA-55 had the same; fixed there by another chat (PR #18).
- Audit (/tmp/audit/audit.cpp sweeps every knob on a held C3): PUSH only worked with STEAM; now pushD scales the pipe's push-back in REED/JET (1 + 0.6 push) and LIPS (2^((push-0.42)*1.6), 0.42 = as before). PUSH range 0..1, HPF max +6, LPF min +6 (LFO depth keeps the old spans in pm()).
- Exciter levels matched: EXC_LEVEL {1, 0.24, 0.2, 1.3}; KESSELDRUCK P_VOL 0.85 -> 0.654 (sounds as before).
- JET only speaks with enough GAIN (like a flute); left as it is.
- Test controlsDoSomething.

## Rule (14.12.2026): the current sound stays the default – recordings only go into an OG mode
- A user records the real Steampipe with C0PYC4T (device ERICA STEAMPIPE, 1.6.0). Whatever we learn from those
  recordings must NOT change SAUNA's current sound. It goes into a new OG switch (a parameter, off by default, saved
  with the patch): OG on = as close to the hardware as the recordings show. Old projects and the factory presets keep
  sounding exactly as now. Test: with OG off, the output is bit-identical to the engine before OG (render a reference).

## 15.12.2026: hardware voicing as the default, OG = the first voicing (PR og-mode, on hold until the owner says go)
- Owner's call: the measured sound is the default (P_OG = 0); the OG key brings back the first voicing (bit-identical at 48 kHz). Projects (no p_og in the state) and .sna patches without p_og load with OG = 1. Owner will compare and may drop OG later.
- PIPE LPF in the hardware voicing: SAUNA's knob over the hardware's 47..100 % (bottom weak, not silent).
- Fix in both voicings: the LIPS resonance width no longer depends on the sample rate (rr = 0.997^(96000/vsr)); 48 kHz unchanged.
- Recordings: a user's Steampipe via C0PYC4T 1.6.0 (default patch FINE run, 5 full runs on presets 2-6, PRESETS run programs 6-70; 1-5 and the last 8 may follow). Local copies were in /tmp/sp (not in the repo).
- P_OG (last parameter, default 0, saved with the patch, OG key left of the display). Off: bit-identical (143 test notes compared against the engine before).
- On (engine.cpp, all behind `og`): steam A/D/R curves from the measurements; attack floor 0.09 s * (f0/131)^-0.75 (the pipe's speaking time); pipe ring-down after the key T60 >= 9 * 0.37 s * (f0/131)^-0.55; PIPE LPF: SAUNA's knob laid over the hardware's 44..100 % (ogLpf / ogLpfDb: weak start, dark plateau, bright last eighth); SATURATION +35 % level.
- Match (hardware / OG): rise at C3 0.13/0.12 s, C2 0.20/0.23; release ring C3 0.37/0.24; brightness (centroid) C2 1186/1260 Hz (normal 3017).
- Harness: /tmp/og (sim.cpp renders C0PYC4T steps, hw.py measures, cmp.py compares). Test ogMode.
- Next: the owner listens; the rest of the presets could refine OG (each preset's brightness and ring).
