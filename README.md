# EveryonePiano Linux 1.1.0

Maintainer: **Priderock-Elohimmanuel** · https://github.com/DjagbleyEmmanuel/everyonepiano-linux

A native Linux player and learning tool for Everyone Piano `.eop` scores,
written in C++17 + Qt 6. It plays `.eop` files with a built-in piano
synthesizer — no SoundFont, plugin host, or Windows runtime required.

## Features

- 88-key piano + original computer-keyboard map (clickable, drag-to-gliss,
  hover/press 3D animations, tooltips with note/degree names).
- Falling-note waterfall and grand-staff views with per-hand colors.
- `.eop` v200/v201/v301 reading, plus recording your own performance back
  to `.eop` (v301).
- MIDI and WAV export. WAV renders the current preset/transpose/speed/hands,
  exactly as you hear it in the preview.
- Per-hand controls: transpose, octave shift, dynamics, sustain, hand
  on/off, speed, metronome (sample-accurate click, follows score tempo).
- Loop playback (`F8`), all-notes-off panic (`Ctrl+Shift+O`).
- Drag-and-drop `.eop`, recent files, bundled *Ode to Joy* demo (`Ctrl+D`).
- Real MIDI keyboards via ALSA (`Settings > MIDI Input`, incl. a virtual
  port for other apps), key offset and sustain pedal CC64.
- Custom computer-key mappings (`Settings > Gaming Mode`, `KEY=NOTE` lines).
- Five interface themes (Dark, Midnight, Forest, Sunset, Classic),
  keypress fade/glow effects with left/right colors, optional waterfall
  background picture.

## Shortcuts

| Key | Action |
|-----|--------|
| `F5` / `F6` / `F7` | Play-pause / Stop / Record |
| `F8` / `F9` / `F11` | Loop / Metronome / Fullscreen |
| `Ctrl+Shift+O` | All notes off (panic) |
| `Ctrl+,` / `Ctrl+D` / `Ctrl+E` | Options / Demo / Export MIDI |
| `Ctrl+Shift+E` | Export WAV |
| `Space` | Play / pause |
| `←`/`→` | Seek ∓/± 5 s |
| `Ctrl+←`/`→` | Seek ∓/± 1 s |
| `Ctrl+↑`/`↓` | Transpose ± 1 semitone |
| `↑`/`↓` | Volume ± 5 % |
| `Esc` | Stop + silence all notes |

## Build (Ubuntu 24.04+)

```sh
sudo apt install cmake ninja-build pkg-config libqt6core6 libqt6gui6 \
  libqt6widgets6 libqt6multimedia6 libqt6svg6 libasound2-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/everyonepiano-linux
```

Development helpers (screenshots, export/audio tests):

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DEOP_BUILD_DEV_TOOLS=ON
cmake --build build -j
QT_QPA_PLATFORM=offscreen ./build/ui_shot demo.eop out.png dark 1280 860
./build/export_test demo.eop
./build/live_audio_test
```

## Install / `.deb`

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
cd build && cpack -G DEB
sudo dpkg -i everyonepiano-linux_*_amd64.deb
```

## MIDI

Connect a keyboard with ALSA or PipeWire, open
**Settings → MIDI Input → Refresh**, pick the port, and play. Choose
**Virtual input** to expose an "EveryonePiano Linux" input port that other
apps (DAWs, drum machines) can send to.

## License

MIT — see `LICENSE`. The bundled demo is an original public-domain
rendering of *Ode to Joy*; all other artwork is drawn in-app.

## Tone shaping (1.1.0)

**Audio → Tone shaping…** (`Ctrl+T`) exposes live controls that apply while you
play, so the instrument can be tuned by ear without restarting:

| Control | Range | Effect |
|---|---|---|
| Tone length | 25–400 % | how long a struck note rings |
| Cut after release | 5–600 ms | silence after letting go of a key |
| Hold while pressed | 0–95 % | keeps a note going while the key is down |
| Brightness | 30–220 % | harmonic tilt, dark ↔ bright |
| Chorus detune | 0–40 cents | gentle widening |
| Reverb / Room size | 0–100 % | Schroeder reverb wet level and decay |
| Echo / Spacing / Repeats | 0–100 %, 40–900 ms, 0–85 % | delay effects |

Settings persist between sessions.

## Instruments

All **63 sound banks / 1,036 programs** and **21 drum kits** from the VMPK
instrument database (General MIDI, Roland GS, Yamaha XG), selectable from
**Audio → Instrument…** (`Ctrl+I`) with filtering and audition.

## Changelog

### 1.1.0
- Live tone shaping panel (decay, release, sustain, brightness, detune, reverb, echo)
- Full VMPK instrument database: 63 banks / 1,036 programs, 21 drum kits
- Third-party plugin system with `Plugins` menu, zip install and manifest reader
- Neon Pulse and Aurora themes; themes now recolour the piano, key map, waterfall and staff
- Fixed: MIDI import dropped every note on channels 1-15 (165 of 3,837 notes played)
- Fixed: repeated same-pitch notes were cut short during playback
- Fixed: key labels could show a key that did not play that note
- Fixed: keyboard letters opened menu accelerators instead of playing
- Faster, tighter note release (no more lingering echo)
- App now always starts with an empty session; recent files are preserved
