# Projektstatus: VideoCaptureSource + RingBufferEngine + ScrcpyDartTrainer

Stand: siehe Datum der letzten Änderung dieser Datei. Drei Module, bewusst
unabhängig voneinander gehalten, über dünne Adapter/IPC verbunden.

```
ScrcpyDartTrainer (AHK)  --Named Pipe-->  rbe_capture_ipc_server.exe
                                                  |
                                    CaptureSession (Orchestrator)
                                          /              \
                              IVideoSource                IFrameSink
                                   |                            |
                          ScrcpyStreamSource         ScrcpyCaptureSink (Adapter)
                           /            \                       |
                    AdbTransport    H264Decoder          RingBufferEngine
                    (adb reverse,    (FFmpeg,                   |
                     scrcpy-server)   BT.709 fix)       PlaybackController
                                                                 |
                                                           VideoViewer (GDI)
```

Ordner (Geschwister unter `C:\Users\Manuel\Projects\`):
- `VideoCaptureSource\Capture\` — eigenständiges Modul, kennt scrcpy/adb/FFmpeg
- `ringbuffer_engine\` — eigenständiges Modul, kennt VideoCaptureSource NICHT
  direkt (nur über `examples\ScrcpyCaptureSink.hpp` als Adapter)


## 1. VideoCaptureSource (Ordner `Capture\`)

**Zweck:** scrcpy als reine Video-Bibliothek anzapfen, ohne PrintWindow/BitBlt.

**Status: fertig, end-to-end verifiziert.**

- `IVideoSource` / `IFrameSink` / `FrameView` — öffentliche, stabile Interfaces
- `CaptureSession` — Orchestrator (Start-/Stopp-Reihenfolge)
- `AdbTransport` — adb push, **adb reverse** (nicht forward — siehe Learnings),
  scrcpy-Server im Standalone-Modus (`raw_stream=true`), `accept()` mit
  Timeout statt Connect-Retry-Schleife, thread-sicheres `interrupt()`
- `H264Decoder` — FFmpeg-Parser+Decoder (kein Demuxer nötig, headerloser
  Elementarstream), `sws_scale` nach BGR24, **BT.709-Farbraum-Fallback**
  (nicht BT.601 — siehe Learnings)
- Kamera-Unterstützung (`video_source=camera`, `camera_id`/`camera_size`/
  `camera_fps`/`camera_high_speed`) von Cursor ergänzt


## 2. RingBufferEngine (Ordner `ringbuffer_engine\`)

**Status: Integration mit VideoCaptureSource fertig, Live-Viewer funktioniert.**

- `ScrcpyCaptureSink.hpp` (in `examples\`) — Adapter: implementiert
  `IFrameSink`, ruft `rbe::IFrameSink::pushFrame()` auf. Zeitstempel bewusst
  neu mit `steady_clock::now()` gesetzt (nicht `FrameView.ptsUs` übernehmen —
  inkompatible Uhrentypen)
- `VideoViewer` (Win32/GDI) — Pause/Play/Frame-Stepping, **Double-Buffering**
  gegen Flackern, Letterboxing gegen Seitenverhältnis-Verzerrung
- Tastatursteuerung: Space (Pause/Live), Pfeiltasten (1 Frame),
  **Shift+Pfeiltaste** (15 Frames ≈ 0,5s bei 30fps), Esc (beenden)
- CMake-Targets: `rbe_scrcpy_ringbuffer_demo`, `rbe_scrcpy_camera_viewer`,
  `rbe_capture_ipc_server`


## 3. ScrcpyDartTrainer-Integration (IPC-Bridge)

**Zweck:** Alte Marker-Logik (zeitbasiert) durch framegenaue Sequenznummern
ersetzen, alten Screen-Capture-Weg irgendwann komplett ablösen.

**Status: Schritt 1 fertig und getestet.**

- `rbe_capture_ipc_server.exe` — Named Pipe `\\.\pipe\ScrcpyDartTrainerCapture`,
  gleiches Transportmuster wie die bestehende mpv-IPC-Anbindung
- Kommandos (Schritt 1, nur lesend): `START`, `STOP`, `STATUS`, `CURRENT_SEQ`
- `Core\CaptureIpc.ahk` — AHK-seitige Anbindung:
  - `CaptureIpcSendCommand()` — rohe Pipe-Kommunikation
  - `CaptureIpcGetCurrentSeq()` — für Marker-Setzen
  - `CaptureIpcEnsureServerRunning()` — startet den Server-Prozess automatisch,
    falls nicht schon aktiv, wartet bis zu ~15s auf Bereitschaft
  - `CaptureIpcStart()` / `CaptureIpcStop()` — Server sicherstellen + Kommando
  - Test-Hotkeys **F7** (Start) / **F8** (Stop), temporär zum isolierten Testen
- `F9` (Marker setzen) liefert jetzt `seq` zusätzlich zu `time`, mit
  Fallback-Verhalten ("ohne Sequenz"), falls Server nicht erreichbar


## Nächste Schritte (offen)

1. **F7/F8 durchtesten**, bestätigen dass `CaptureIpcEnsureServerRunning()`
   den Server zuverlässig automatisch hochfährt (kein manuelles
   MSYS2/PowerShell mehr nötig)
2. **`CaptureIpcStart()`/`CaptureIpcStop()` in den echten Trainings-Start/-Stop
   einhängen** (statt der F7/F8-Testhotkeys) — dafür wird der tatsächliche
   Trainings-Start/-Stop-Code aus `Core\` gebraucht
3. **Altes scrcpy-Fenster im Trainings-Tool ablösen** — aktuell laufen bei
   gleichzeitigem Betrieb zwei unabhängige Video-Sessions zum selben Gerät
   gegeneinander (siehe Learnings); langfristig sollte `VideoViewer` die
   Live-Ansicht im Training komplett übernehmen
4. **`H264Encoder`** (Schritt 2) — Frames → MP4-Datei, Gegenstück zum
   `H264Decoder`, für den nächsten Schritt gebraucht
5. **`DUMP_CLIP <von> <bis> <pfad>`** (Schritt 3) — Kommando im IPC-Server
   verdrahten, sobald der Encoder steht; ersetzt den bisherigen
   `session_scrub.mp4`-Transkodier-Umweg durch framegenauen Export direkt
   aus dem Ringbuffer
6. Danach: Marker-Sprung (`N`/`P` zum nächsten/vorherigen Marker) statt
   Maus-Timeline — bewusst zurückgestellt, bis klar ist, ob automatische
   Ereigniserkennung (Bewegungsanalyse) den Haupt-Workflow ohnehin ändert


## Wichtige Learnings (falls das Problem nochmal auftaucht)

- **`adb reverse` statt `adb forward`** verwenden: `adb forward` + eigene
  `connect()`-Retry-Schleife ist laut scrcpy-Doku selbst der race-anfällige
  Fallback-Modus. Mit `adb reverse` (wir lauschen zuerst, Server verbindet
  sich zu uns) + `accept()` mit Timeout gibt es diese Race Condition
  grundsätzlich nicht.
- **BT.709 statt BT.601** als Farbraum-Fallback in `H264Decoder`, wenn der
  Stream keinen Farbraum signalisiert — Android-Kamera-Streams sind in HD
  praktisch immer BT.709, auch unsignalisiert. Falscher Fallback erzeugt
  feine violette/magenta Ränder an Kontrastkanten.
- **Kein `-static` beim Linken gegen FFmpeg** (MSYS2-Build hat Hardware-
  Backends wie QuickSync/VAAPI/Vulkan-shaderc einkompiliert, die beim
  statischen Linken tausende zusätzliche Symbole nach sich ziehen). Nur
  `-static-libgcc -static-libstdc++`, FFmpeg dynamisch linken (DLLs müssen
  zur Laufzeit über `PATH` erreichbar sein, z.B. `C:\msys64\ucrt64\bin`).
- **CMake-Generator "MinGW Makefiles" funktioniert in MSYS2-UCRT64 nicht** —
  `-G Ninja` verwenden (`pacman -S mingw-w64-ucrt-x86_64-ninja`).
- **Xiaomi-Zeitlupenmodus (120fps) ist über Standard-Android-APIs nicht
  erreichbar** — läuft über eine proprietäre MIUI-Pipeline, nicht über
  Camera2. `scrcpy --list-camera-sizes` zeigt nur, was über Camera2 wirklich
  verfügbar ist (bei diesem Gerät: nur Frontkamera bis 240fps, Rückkamera
  max. 120fps@1280x720 oder 30fps@voller Auflösung).
- **GDI-Flackern**: `onPaint()` direkt aufs Fenster zeichnen (statt in einen
  Off-Screen-Bitmap) erzeugt sichtbares Aufblitzen. Immer Double-Buffering
  bei häufigen Repaints.
- **Zwei gleichzeitige scrcpy-Sessions zum selben Gerät** kollidieren
  (Ressourcenkonflikt) — beim Testen darauf achten, nicht altes Tool und
  neuen Server parallel zu starten.
