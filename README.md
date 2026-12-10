# Fourier Piano

A real-time 3-octave additive Fourier synthesizer and interactive piano built with **C++17** and **Qt 6** (`Widgets` + `Multimedia`) for **BMCC CSC 211 Honors**.

## Features

- **Main Menu & Studio View**: Dedicated menu card (`Enter Piano`, expandable `Controls & Notation`, `Quit`) switching smoothly to the synthesizer view.
- **Additive Fourier Synthesis Engine**: Real-time 12-harmonic waveform generator (`H1–H12` sliders) with adjustable string decay, inharmonicity (`Stretch B`), unison string detune (`Detune`), hammer brightness (`Hammer`), and sustain pedal (`Space`).
- **Live Waveform Scope**: Real-time audio oscilloscope showing the synthesized output waveform.
- **3-Octave Interactive Keyboard (`C3–B5`)**: Playable by mouse click/drag or computer keyboard, with mapped key labels displayed directly on every key.
- **Text Sequencer & Polyphonic WAV Export**: Supports individual notes, simultaneous chords (`[d38]`), rests (`-` or space), tempo control, looping, and offline `.wav` export (`Save WAV`).
- **Architecture Diagrams**: Includes `Fourier_Piano_Flowchart.drawio` and `Fourier_Piano_UML.drawio`.

## Keyboard Controls

| Octave | White Keys | Black Keys (Sharps) |
| --- | --- | --- |
| **Lower (`C3–B3`)** | `Z` `X` `C` `V` `B` `N` `M` | `1` `2` &nbsp;|&nbsp; `3` `4` `5` |
| **Middle (`C4–B4`)** | `A` `S` `D` `F` `G` `H` `J` | `W` `E` &nbsp;|&nbsp; `T` `Y` `U` |
| **Upper (`C5–B5`)** | `K` `L` `;` `'` `,` `.` `/` | `6` `7` &nbsp;|&nbsp; `8` `9` `0` |

- **`Space`**: Toggle sustain pedal.

## Building

Requires **CMake 3.16+**, a **C++17** compiler, and **Qt 6** (`Widgets`, `Multimedia`).

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 4
```

Or open `CMakeLists.txt` directly in **Qt Creator** and click **Run**.

## Project Files

- `CMakeLists.txt` — CMake build configuration
- `main.cpp` — Application entry point
- `piano.h`, `pian.cpp` — Additive Fourier synthesizer engine, note frequency table, sequence parser, and WAV exporter
- `mainwindow.h`, `mainwindow.cpp` — Qt 6 UI (`MainWindow`, `PianoKeyboardWidget`, `WaveformWidget`, `AudioStreamDevice`)
- `Fourier_Piano_Flowchart.drawio`, `Fourier_Piano_UML.drawio` — Flowchart and UML class/architecture diagrams
