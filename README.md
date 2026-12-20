# Scrcpy Dart Trainer

Desktop-Tool (Windows) für die Videoanalyse von Dartwürfen: Handy-Kamera per
scrcpy als Livebild mit Delay, Marker per Hotkey, automatische Clips und
framegenaue Analyse mit Zeichenwerkzeugen.

## Aufbau

| Ordner | Inhalt |
|---|---|
| `ScrcpyTrainer/` | AutoHotkey-v2-Oberfläche. Einstieg: `ScrcpyTrainer_V0_7_8.ahk` (bindet `Core/` und `UI/` ein). |
| `ringbuffer_engine/` | C++20-Kern: Ringpuffer, Wiedergabe, Live-Viewer und `rbe_capture_service` (Backend, das die AHK-Oberfläche per Named Pipe steuert). Details im eigenen README. |
| `VideoCaptureSource/Capture/` | scrcpy-Stream über adb holen, H.264 mit FFmpeg dekodieren, Session als `session.mkv` mitschneiden. |
| `analysis/` | Analyse-Overlay (Punkte, Linien, Winkel, Hilfslinien, Zeitmessung), wird in den Viewer eingebunden. Logik-Test: `test_analysis_logic.cpp`. |
| `docs/` | Viewer-Roadmap und älterer Projektstatus. |

Die drei C++-Ordner müssen nebeneinander liegen; `ringbuffer_engine/CMakeLists.txt`
findet die anderen beiden über `../analysis` und `../VideoCaptureSource/Capture`.

## Bauen (MSYS2 UCRT64)

Am einfachsten per Doppelklick auf `ringbuffer_engine/build_ringbuffer.bat`: konfiguriert mit CMake/Ninja und baut `rbe_capture_service.exe` nach `ringbuffer_engine/build/` (braucht MSYS2 unter `C:\msys64`).

Oder von Hand:

```bash
cd ringbuffer_engine
mkdir build && cd build
cmake .. -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build .
```

Kompilierte Programme, Build-Ordner und Session-Daten gehören nicht ins Repo
(siehe `.gitignore`).

## Roadmaps

- Gesamt: `ScrcpyTrainer/Docs/VideoAnalysisTool/VideoAnalysisTool_Roadmap.md`
- Live-Viewer: `docs/viewer/VIEWER_ROADMAP.md`

## Branches

Gearbeitet wird nur auf `main`.
