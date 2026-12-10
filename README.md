# Fourier Piano (`Fourier Synthesizer`)

**BMCC CSC 211 Honors Project** — A lightweight, real-time 3-octave additive Fourier synthesizer and interactive piano built from scratch in **C++17** and **Qt 6** (`Widgets` + `Multimedia`).

| Student Information | Details |
| --- | --- |
| **Student Name** | Gabriel Malagon |
| **Student ID** | 24779392 |
| **Instructor** | Dr. Azhar |
| **Course** | CSC 211 Honors (BMCC) |
| **Submission Date** | November 17 |
| **Project Title** | Fourier Synthesizer (`Fourier Piano`) |
| **Problem / Topic** | Combating large, bloated synthesizers that depend on heavy pre-recorded audio samples |
| **Core C++ Technology** | Real-time additive DSP streaming (`QIODevice`), `constexpr` lookup tables, `<stdexcept>` exception handling, and binary RIFF/WAVE file I/O |

---

## Inspiration

Most piano and synthesizer applications rely on gigabytes of pre-recorded audio samples or heavy digital audio workstations (DAWs) that assume expensive hardware, large amounts of free disk space, or paid software licenses. Many students and beginners who simply want to explore music or practice piano do not have high-end laptops or want to dedicate significant storage just to play a few notes.

The goal of this project is to build a free, fast, self-contained piano synthesizer that computes musical tones mathematically in real time using Fourier trigonometric summation—making it lightweight enough to run smoothly on modest hardware while remaining open for experimentation.

---

## Project Description

**Fourier Piano** solves the bloat and resource cost of sample-based synthesizers by generating all piano tones dynamically in memory rather than loading pre-recorded sound files:

- **Zero Audio Sample Bloat:** Produces a full 3-octave playable piano (`C3–B5`, 36 keys) using pure additive synthesis and a 2,048-sample sine lookup table instead of large sample packs.
- **Interactive Sound Design:** Shapes timbre in real time through 12 individual harmonic amplitude sliders (`H1–H12`) and physical string/hammer controls (**Decay**, **Stretch B**, **Detune**, **Hammer**, and **Sustain**).
- **Live Visual Feedback:** Includes a real-time **Waveform** oscilloscope (`WaveformWidget`) and an interactive 3-octave keyboard (`PianoKeyboardWidget`) showing every mapped PC key label directly on the piano keys.
- **Main Menu & Controls Guide:** Launches into a menu card (`Enter Piano`, expandable `Controls & Notation`, `Quit`) before entering the studio view.
- **Text Sequencer & Robust File I/O:** Plays and exports melodies containing single notes, simultaneous chords (`[d38]`), and timed rests (`-` or space) to uncompressed 16-bit mono `.wav` files with C++ `<stdexcept>` validation.

---

## Algorithm

The synthesizer splits sound generation, streaming, UI visualization, and file export across `fourierpiano` (`piano.h` / `pian.cpp`) and `MainWindow` / `AudioStreamDevice` (`mainwindow.h` / `mainwindow.cpp`):

1. **Precomputed Lookup Tables (`pian.cpp`):**
   - At construction, `fourierpiano` fills a 2,048-entry sine lookup table (`sinTable_`) sampled over `[0, 2π]` and queries it with linear interpolation (`fastSin`) to avoid expensive `std::sin` calls inside the audio loop.
   - All 36 playable keys (`C3–B5`) map to equal-temperament frequencies in a compile-time `constexpr` table (`kNoteFreqTable`).
2. **Additive Fourier Voice Synthesis (`initVoice` & `nextVoiceSample`):**
   - When a key is pressed, `initVoice` configures up to 12 harmonic partials (`H1–H12`), applying stiff-string inharmonicity so higher partials sharpen realistically:
     $$f_n = n \cdot f_0 \sqrt{1 + B \cdot n^2}$$
     (stopping cleanly below Nyquist at $0.48 \times 44{,}100\text{ Hz}$).
   - Each partial tracks its own phase increment, optional unison detune (`detuneCents` splitting into dual detuned phases `phaseA` and `phaseB`), and per-partial exponential decay (`partialDecayMul`).
   - A 2 ms attack ramp (`88` samples at 44.1 kHz) prevents clicking, while a brief low-pass filtered xorshift noise burst (`< 1100` samples) simulates the felt hammer strike.
3. **16-Voice Polyphonic Streaming & Oscilloscope (`AudioStreamDevice`):**
   - `AudioStreamDevice` subclasses `QIODevice` to feed 44,100 Hz 16-bit mono PCM audio to `QAudioSink`.
   - Up to `16` simultaneous `SynthVoice` instances are protected by `QMutex` (with oldest-voice stealing when full), summed, soft-clipped smoothly via `mix / (1.0f + |mix|)` to prevent digital distortion, and mirrored into a 1,024-sample ring buffer (`scopeRing_`) polled every `33 ms` by `WaveformWidget`.
4. **Sequencer Parsing & Binary WAV File Output (`nextSequenceStep` & `exportWav`):**
   - `nextSequenceStep` tokenizes single notes, bracketed simultaneous chords (`[...]`), and `-`/space rests for both live timer playback and offline rendering.
   - `exportWav` renders the entire polyphonic sequence (plus a half-second release tail), validates inputs (`filename`, positive duration, non-empty sequence), writes a 44-byte `RIFF`/`WAVEfmt`/`data` header and 16-bit PCM payload using `std::ofstream` (`std::ios::binary`), and throws `std::invalid_argument` or `std::runtime_error` if validation or disk I/O fails—caught in `MainWindow` with user alerts (`try` / `catch`).

---

## Challenges

- **Real-Time Synthesis Performance vs. UI Responsiveness:** Summing 12 partials (plus detuned unison pairs) across 16 voices at 44,100 samples/sec while keeping Qt widgets responsive required replacing per-sample `std::sin` calls with a linearly interpolated sine table, skipping synthesis cleanly during silence (`!anyVoiceActive`), preallocating waveform polyline buffers, and throttling scope updates to `~30 FPS` (`33 ms`).
- **Thread-Safe Audio & GUI State Sharing:** Pressed keys, sustain toggles, and slider changes originate on the Qt UI thread while `AudioStreamDevice::readData` pulls buffers asynchronously from the audio thread. Protecting voice state and the ring buffer with scoped `QMutexLocker` guards and `std::atomic<bool>` idle flags eliminated audio race conditions.
- **Polyphonic Clipping & Musical Naturalness:** Summing multiple simultaneous notes (chords and sustained notes) easily overflows 16-bit PCM range, while pure harmonic multiples sound organ-like. Applying smooth soft saturation (`mix / (1 + |mix|)`), inharmonic string stretching (`Stretch B`), unison detuning, and a short hammer transient produced a balanced, piano-like tone.
- **Safe File Export & Error Reporting:** Silent write failures in `std::ofstream` previously allowed the UI to report success even when a file failed to save or the sequence had no playable tokens. Adding `<stdexcept>` validation (`throw` in `exportWav`, `try` / `catch` in `MainWindow`) ensured clean error feedback without adding exception overhead to the real-time audio callback.

---

## Accomplishments

- Designed and implemented a complete, dependency-light desktop **Fourier Piano** in **C++17** and **Qt 6** with zero external audio assets.
- Mapped all **36 piano keys (`C3–B5`)** to physical PC keyboard keys and rendered dynamic on-key keyboard labels directly inside `PianoKeyboardWidget::paintEvent`.
- Implemented custom Qt widgets (`WaveformWidget`, `PianoKeyboardWidget`), real-time `QIODevice` audio synthesis, polyphonic chord/rest sequencing, and binary RIFF/WAVE file export with C++ exception handling (`try` / `catch`).
- Produced full software design documentation in draw.io (`Fourier_Piano_Flowchart.drawio` and `Fourier_Piano_UML.drawio`).

---

## Future Directions

- **Hardware MIDI Support:** Add live MIDI keyboard input with note velocity sensitivity.
- **Instrument Presets & ADSR Editor:** Save and load harmonic presets (e.g., grand piano, electric piano, organ, harpsichord) alongside customizable attack/decay/sustain/release envelopes.
- **Standard `.mid` Import/Export:** Expand the sequencer and file I/O layer to read and write standard MIDI files in addition to text notation.
- **Interactive Export Dialog:** Add a `QFileDialog` save prompt so users can pick custom output directories and filenames for exported `.wav` tracks.

---

## Keyboard Controls

| Octave | White Keys | Black Keys (Sharps) |
| --- | --- | --- |
| **Lower (`C3–B3`)** | `Z` `X` `C` `V` `B` `N` `M` | `1` `2` &nbsp;\|&nbsp; `3` `4` `5` |
| **Middle (`C4–B4`)** | `A` `S` `D` `F` `G` `H` `J` | `W` `E` &nbsp;\|&nbsp; `T` `Y` `U` |
| **Upper (`C5–B5`)** | `K` `L` `;` `'` `,` `.` `/` | `6` `7` &nbsp;\|&nbsp; `8` `9` `0` |

- **`Space`**: Toggle sustain pedal.
- **Mouse**: Click or drag across any key on the 3-octave keyboard.
- **Sequencer Notation**: Lowercase `c–b` (`C3–B3`), uppercase `C–B` / `1–5` (`C4–B4`), `H–O` / `6–0` (`C5–B5`), `-` or space for rest, `[abc]` for chords.

---

## Building

Requires **CMake 3.16+**, a **C++17** compiler, and **Qt 6** (`Widgets`, `Multimedia`).

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 4
```

Or open `CMakeLists.txt` directly in **Qt Creator** and click **Run**.

---

## Project Files

- `CMakeLists.txt` — CMake build configuration
- `main.cpp` — Application entry point
- `piano.h`, `pian.cpp` — Additive Fourier synthesizer engine, `constexpr` note frequency table, sequence parser, and WAV exporter with `<stdexcept>` validation
- `mainwindow.h`, `mainwindow.cpp` — Qt 6 UI (`MainWindow`, `PianoKeyboardWidget`, `WaveformWidget`, `AudioStreamDevice`)
- `Fourier_Piano_Flowchart.drawio`, `Fourier_Piano_UML.drawio` — Flowchart and UML architecture diagrams
