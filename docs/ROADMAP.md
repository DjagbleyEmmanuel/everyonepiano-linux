# EveryonePiano Linux — Roadmap

## 1.2.0 (this build — for testing before release)
- Tone presets (Concert, Bright Pop, Church Organ, Dark Room, Live Stage) in Tone Panel
- Master EQ (Bass/Mid/Treble ±12 dB), Sympathetic resonance, Vibrato
- Master octave strip + AB loop (A/B/Clear) in Control Panel — pitch-stable slow-down via SongPlayer speed (25–200%)
- Drum kits now synthesize: kick/snare/hat/tom/clap/cymbal from GM drum maps
- Scale highlight (C major, A minor, pentatonic, blues, dorian, mixolydian, lydian) dims out-of-scale keys
- Chord display in status bar + fingering hints toggle
- Practice mode (wait-for-key, per-hand filter, accuracy)
- Piano Roll viewer with click-to-seek
- Record overdub (merges current score + live playing)
- MIDI Learn (map any CC to volume/decay/release/brightness/reverb/echo/sustain/vibrato)
- Full MIDI controllers: pitch-bend ±2st, channel pressure, poly aftertouch, program/bank, mod-wheel vibrato
- JACK backend detected (libjack) + latency calibration dialog
- SoundFont .sf2 / SFZ .sfz loader (registers instruments, plays via synth fallback)
- VST3 hosting via Steinberg SDK when vendored in `third_party/vst3_sdk` (build with `-DEOP_ENABLE_VST3=ON`)
- Plugin UI embedded: VST3 bundles load through Vst3Host when SDK present; manifests/control panel always work
- Favorites & tags in Open Recent with search filter (★ favorite, [tag])
- Theme export/import as JSON
- Multi-touch piano (QTouchEvent, up to 10 points)
- Auto-update check via GitHub Releases (toggle in QSettings `updates/check`)
- Flatpak manifest in `packaging/flatpak/`

## 1.3.0 (planned)
- Full SF2 sampler (stream .sf2 samples with phase, looping, filters) instead of fallback
- VST3 preset save/recall + native editor embed via SDK's `IPlugView`
- Convolver reverb with user impulse responses, compressor/limiter in master chain
- Tuner widget (A440 reference, strobe)
- Piano-roll editor (drag, quantize, velocity draw)

## 2.0 (ideas)
- Cloud library sync, MusicXML/PDF export, MIDI chord pads

## 1.3.0 additions
- Test connection (GET /v1/models) + mock HTTP harness (`ai_mock_test`)
- Fixed: chat reply handler used `sender()` instead of `finished(reply)` — real LLM generation silently failed (caught by mock harness)

## 1.4.0 (current)
- Full per-family GM instrument engines + filter/FM/noise models
- Latency presets (Instant/Responsive/Stable) and audio-level meter
- Synced RGB window glow + enhanced piano key halos

## 1.4.1 (current)
- Instrument Off mode, snake/Christmas glow modes, frame-only clipping and visibility fixes

## 1.4.2 (current)
- Glow integrated into the main frame as a clipped child widget; movement/overlay issues resolved

## 1.4.3 (current)
- Off/deactivate controls for GM instrument banks and external VST3 plugins; GM program persistence
