# Changes

## Unreleased

## 1.8
- Fix: when a DAW resets all controllers (CC 121) the sustain pedal is up again, no note stays held. <!-- no-announce -->

## 1.7
- MPE: the slide (CC 74) no longer shuts the filter on controllers that start it at 0 (like the Osmose). New MPE SLIDE menu: UP ONLY (new default), AROUND KNOB (the old way, kept by older projects) or OFF, plus its depth. <!-- no-announce -->

## 1.6
- Windows: dragging the window's corner is smooth again. One picture is stretched, and drawn sharp the moment you stop. <!-- no-announce -->

## 1.5
- Windows: the open window needs less CPU while knobs move, by automation or MIDI. It looks the same as before. <!-- no-announce -->
- While you drag the window's corner the panel is only stretched, and drawn sharp again the moment you stop. <!-- no-announce -->

## 1.4
- MIDI Learn keeps the channel: the same CC on two channels can drive two controls (CH1 CC45 and CH2 CC45); CCs learned before still answer on every channel <!-- no-announce -->
- Fix: a knob turned with the mouse wheel just before the window closes no longer loses its automation in the DAW <!-- no-announce -->

## 1.3
- A synced LFO's SPEED shows its note value (1/4, 1/8 ...) in the display instead of a number. <!-- no-announce -->

## 1.2
- Fix: knobs and the mouse wheel send the DAW one clean automation move each (no stuck touch, no jagged curve); trackpad scrolling no longer races; the phone remote keeps the order of quick moves. <!-- no-announce -->

## 1.1
- Fix: the window opens again at once - the drawn panel stays ready while the plugin is loaded instead of being drawn anew every time <!-- no-announce -->

## 1.0
- Version 1.0: version numbers are now the same scheme across all plugins. <!-- no-announce -->

## 0.2
- Windows: no longer needs the Visual C++ runtime installed – fixes the plugin not showing up in some DAWs (e.g. Ableton Live on Windows 10). <!-- no-announce -->

## 0.1.13
- Look: the Ko-fi cup has a rim now. <!-- no-announce -->

## 0.1.12
- New: a small Ko-fi button beside the ? (and "Support me on Ko-fi" in its menu). <!-- no-announce -->
- New: the Mac app has its own icon. <!-- no-announce -->
- Fix: built with JUCE 8.0.15 (window under Wine). <!-- no-announce -->

## 0.1.11
- Much lighter on the CPU, above all in UNISON: the pipes' auto tune takes turns instead of all measuring at once (that caused the spikes), measures more cleverly and looks less often once a note is in tune. Well under half the CPU in UNISON, the spikes gone. Same sound, same tuning

## 0.1.10
- New sound, from recordings of the hardware: the knobs and the pipe now behave like a measured Erica Synths Steampipe. The pipe takes its time to speak and rings on after the key, it is darker and opens up at the top of PIPE LPF, the steam envelope's times follow the hardware's knobs, SATURATION gets louder
- New OG key: back to SAUNA's first sound. Projects and saved patches from before load with OG on, so they sound as they did
- REED, JET and LIPS keep the same pitch at 96 and 192 kHz (LIPS could jump up at 192 kHz)

## 0.1.9
- Fix: a fast swipe on the phone remote could crash the DAW; a wrong key from one device no longer locks out your phone. <!-- no-announce -->
- Fix: program changes no longer click for a moment; MPE no longer switches itself on after a stuck note; MIDI Learn now writes clean automation; a project keeps its program by name. <!-- no-announce -->

## 0.1.8
- Fix: presets you moved or deleted (e.g. the Legacy folder) no longer come back on the next start or update. <!-- no-announce -->

## 0.1.7
- PUSH now works with every exciter (REED, JET and LIPS too): how hard the pipe pushes back on the mouth. With STEAM its range is 0 to full (the old lower half was silent)
- The four exciters now sit at about the same volume, so switching EXCITER no longer jumps in level
- HIGHPASS and LOWPASS keep the pipe sounding at their ends (their silent ends are trimmed)

## 0.1.6
- Knobs no longer flick backwards for a moment while turning (seen with MIDI controllers); the sound was never affected

## 0.1.5
- MIDI Learn in the plugin itself: right click on a control, "MIDI Learn", move a knob on your controller - works in every DAW (Ableton too) and the Standalone; "Forget MIDI" removes it; saved with the project <!-- no-announce -->

## 0.1.4
- New REVERB key (next to PLAY and TUNE): out, the reverb is switched off completely and uses no CPU; MASTER VOLUME keeps working
- MIX at 0 also switches the reverb off by itself

## 0.1.3
- Fixed: old hover-tip texts could stay on screen over the panel after the tip faded out (Windows, e.g. Studio One) until the window was resized. <!-- no-announce -->

## 0.1.2
- HiDPI screens (e.g. Cubase on Windows at 150 % or 200 %): the window fits the screen again, resize corner included

## 0.1.1
- Switching MODE (POLY, MONO, UNISON) or the patch while keys are held no longer leaves notes hanging: held notes fade out

## 0.1.0
- First release: a physical modelling synth in the spirit of the Erica Synths Steampipe
- Steam blown into a pipe with feedback: push-pull, saturation, harmonics, split and polarity, auto tune across the keyboard
- Four exciters: steam, reed, jet and lips, with embouchure, bell and brassiness
- Real articulation: tongued attacks, legato slurs, chiff, breath noise that follows the tone, natural vibrato, ensemble unison
- REVERBERATOR: a lush plate hall with spin, from a room to cathedral-size tails
- STUDIO page: the exciters, the pipe's fine controls and an expression matrix for wheel, pressure, breath and slide
- MPE: pressure as breath, slide as embouchure, bend per note. MPE players, tell us on Discord how it feels
- Init and three SIGNATURE sounds: KESSELDRUCK, HOT STONES, AUFGUSS; a one-time welcome card on the first start
- Tooltips and a manual for every control, section zoom, any window size, right-click for MIDI learn
- Hearing guard: look-ahead limiter under -3 dBFS, harsh highs ridden, no CPU while nothing plays

