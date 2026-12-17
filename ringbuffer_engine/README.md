# Ringpuffer-Engine für Echtzeit-Sportanalyse

Modulare, quellen-unabhängige C++17/20 Ringpuffer-Engine. Getestet mit g++ 13
unter `-std=c++17` und `-std=c++20`.

## Architekturüberblick

```
[Beliebige Videoquelle]         [Engine]                [Wiedergabe/Analyse]
scrcpy / DroidCam / USB /   ->  RingBufferEngine    ->   PlaybackController
HDMI-Capture / Datei            (IFrameSink)             (Live/Scrub/Seek)
                                      |
                                 IFrameObserver
                                 (Marker, Analyse, ...)
```

Drei klar getrennte Verantwortlichkeiten:

1. **Quelle** – decodiert Bilddaten irgendwie (scrcpy-Stream, DroidCam-HTTP/RTSP,
   V4L2-Webcam, HDMI-Capture-Karte, ...) und ruft `sink.pushFrame(frame)` auf.
   Jede Quelle kennt nur die schmale Schnittstelle `IFrameSink` – **nicht**
   `RingBufferEngine`. Neue Quellen lassen sich hinzufügen, ohne die Engine
   überhaupt anzufassen.
2. **`RingBufferEngine`** – kennt weder Quelle noch Wiedergabe. Sie nimmt
   Frames entgegen, legt sie in einen vorab allokierten Ringpuffer und
   überschreibt den ältesten Slot, sobald die Kapazität erreicht ist.
3. **`PlaybackController`** – verwaltet nur eine Leseposition (Sequenznummer)
   getrennt vom Schreib-Kopf. Damit sind framegenaues Vor-/Zurückspulen und
   Live-Rückkehr reine Zeiger-Arithmetik ohne Datenkopie.

## Thread-Modell

- **Ein** Schreiber-Thread (die Quelle) ruft `pushFrame()` auf.
- **Beliebig viele** Leser-Threads dürfen gleichzeitig `frameAt()` /
  `PlaybackController` verwenden (z. B. Anzeige-Thread + späterer
  Analyse-Thread parallel).
- Synchronisation über `std::shared_mutex`: Schreiben sperrt exklusiv nur für
  die kurze Dauer des Slot-Updates, Lesen läuft parallel. Bilddaten selbst
  werden nicht kopiert, sondern per `shared_ptr` geteilt – die eigentliche
  Sperre hält also nur Millisekundenbruchteile.
- Sequenznummern sind `uint64_t`, monoton steigend und laufzeit-eindeutig.
  Ein Leser erkennt anhand der Sequenz zuverlässig, ob ein angeforderter
  Frame noch vorhanden, bereits überschrieben oder noch nicht geschrieben ist.

## Konfiguration / RAM-Verbrauch

```cpp
rbe::RingBufferConfig cfg;
cfg.durationSeconds = 15.0;  // 5-30s je nach Wunsch
cfg.maxExpectedFps  = 120;   // Auslegungs-Framerate -> bestimmt Slot-Anzahl
cfg.hardFrameCap    = 0;     // optionale harte Obergrenze, z.B. gegen OOM
```

Kapazität = `durationSeconds * maxExpectedFps` Slots. Der tatsächliche RAM-
Verbrauch ergibt sich aus Slot-Anzahl × Frame-Größe. Beispiel: 1920×1080
BGR24 ≈ 6,2 MB/Frame, 15 s bei 120 fps = 1800 Slots ≈ 11 GB – für ROH-Frames
bei hoher Auflösung ist deshalb in der Praxis meist ein herunterskalierter
Analyse-Stream (z. B. 720p) oder ein leichteres Format (YUV420P statt BGR24)
sinnvoll. `hardFrameCap` deckelt das notfalls zusätzlich hart ab.

`reconfigure()` erlaubt nachträgliches Ändern (z. B. aus einem
Einstellungsdialog) – das ist bewusst ein schwergewichtiger Vorgang, der den
Puffer leert, und daher nicht für den Hot Path gedacht.

## Bedienung der Wiedergabe

```cpp
rbe::PlaybackController pb(engine);

pb.pause();          // an aktueller Live-Position einfrieren
pb.step(-30);        // 30 Frames zurück
pb.step(1);           // 1 Frame vor (framegenau)
pb.seekToSequence(s); // gezielt zu einer Sequenznummer springen (z.B. Marker)
pb.returnToLive();    // sofort zurück zu Live, folgt automatisch weiter
```

`step()`/`seekToSequence()` klemmen automatisch auf den tatsächlich noch
verfügbaren Bereich (`oldestAvailableSequence()` … `latestSequence()`) – ein
Rückspulen über den Pufferanfang hinaus ist also ungefährlich.

## Anbindung einer neuen Quelle

Eine Quelle braucht **keine gemeinsame Basisklasse** außer Zugriff auf
`rbe::IFrameSink&`. Minimalbeispiel für z. B. eine scrcpy-Quelle:

```cpp
class ScrcpySource {
public:
    ScrcpySource(rbe::IFrameSink& sink, /* scrcpy-spezifische Parameter */);
    void start(); // eigener Decode-Thread, ruft pro Bild:
                   // sink_.pushFrame(rbe::Frame(meta, buffer));
    void stop();
private:
    rbe::IFrameSink& sink_;
};
```

DroidCam, USB-Webcam (V4L2) oder HDMI-Capture folgen demselben Muster mit
jeweils eigenem Decoder/Protokoll. Die Engine muss dafür nie verändert
werden – das ist der ganze Sinn der `IFrameSink`-Grenze.

## Vorgesehene Erweiterungspunkte

- **Marker**: eigene Klasse implementiert `IFrameObserver`, hält bei
  `onFrameAvailable()` nur die Sequenznummer + Zeitstempel fest (kein
  Framekopieren!) und legt sie in eine Marker-Liste. Springen zu einem
  Marker = `playback.seekToSequence(markerSeq)`.
- **Zeitlupenwiedergabe**: eine weitere, vom `PlaybackController` unabhängige
  Steuerschicht, die `step(1)` in einstellbarem Zeitintervall statt in
  Echtzeit aufruft (z. B. jede 100 ms einen Frame statt jede 1000/fps ms).
  Da der Controller nur Sequenznummern verwaltet, ist Zeitlupe reine
  Anzeige-Taktung, keine Datenverarbeitung.
- **Analysefunktionen** (z. B. Wurferkennung, Pose-Auswertung später): als
  weiterer `IFrameObserver`, der Frames/Sequenzen in eine eigene
  Worker-Queue entkoppelt, um den Schreib-Pfad nicht zu blockieren – die
  Observer-Schnittstelle ist genau dafür vorgesehen.
- **Mehrere gleichzeitige Wiedergaben**: da `PlaybackController` zustandslos
  bezüglich Bilddaten ist (nur eine Sequenznummer), können beliebig viele
  Instanzen denselben `RingBufferEngine` parallel lesen (z. B. Trainer-
  Ansicht und Analyse-Ansicht gleichzeitig, unabhängig voneinander pausiert).

## Bild-Pipe für externe Konsumenten (`FrameFeedServer`, capture_service)

`examples/FrameFeedServer.hpp` ist der erste echte `IFrameObserver`: Er gibt das jeweils **neueste** Bild über die
Named Pipe `\\.\pipe\ScrcpyDartTrainerFrames` an einen lokalen Konsumenten (das MediaPipe-Experiment in
Mirai-Bastel, `experiments/face_tracking_mediapipe/phone_source.py`). Der Konsument fragt `NEXT <lastSeq> <timeoutMs>`,
der Dienst antwortet mit einem 64-Byte-Kopf (Sequenz, `captureTime` und Sendezeit in steady_clock-µs, Breite, Höhe,
Stride, Format, Bytes) plus den BGR24-Pixeln, oder nach `timeoutMs` mit Status 1 (kein neueres Bild).

- Keine Warteschlange: `onFrameAvailable()` tauscht nur einen `shared_ptr`; der Capture-Thread wartet nie auf den
  Konsumenten. Verpasste Bilder = Lücken in der Sequenz.
- Die Steuer-Pipe `ScrcpyDartTrainerCapture` und das AHK bleiben unverändert; der Konsument startet die Kamera bei
  Bedarf mit denselben Befehlen (`CONFIGURE ... bufferSeconds=1`, `START`, `STOP`).
- `CONFIGURE bufferSeconds=<s>` stellt die Ringpufferlänge ab dem nächsten START ein (Default 25 s fürs Training;
  1 s reicht fürs Face Tracking: 1280×720 ca. 110 MB statt ca. 2 GB).
- Pausierter Viewer (Space/Step) = keine neuen Bilder, auch nicht für den Konsumenten.

Architektur-Audit: Mirai-Bastel `docs/research/PHONE_CAMERA_MEDIAPIPE_SOURCE_AUDIT_2026-12-17.md`.

## Erste echte Quelle: scrcpy-Fenster per Fenstertitel (Windows)

`examples/WindowCaptureSource.hpp` + `examples/window_capture_demo.cpp` sind
eine erste echte Quelle (kein Fake mehr): sie greifen den Bildinhalt eines
bestehenden Fensters per Titel-Teilstring ab (z. B. das scrcpy-Fenster) und
speisen ihn genauso in die Engine ein wie `FakeCameraSource` – die Engine
merkt keinen Unterschied.

**Wichtig:** Dieser Teil ist reiner WinAPI-Code und konnte in der
Entwicklungsumgebung (Linux) nicht kompiliert/getestet werden – nur der
Windows-unabhängige Teil wurde geprüft. Die erste echte Kompilierung bei dir
ist der eigentliche Test.

Vorbereitung: scrcpy mit festem, eindeutigem Fenstertitel starten:
```
scrcpy --window-title="ScrcpyCapture"
```

Bauen (nur unter Windows/MinGW, braucht `gdi32`/`user32`):
```bash
g++ -std=c++20 -O2 -Iinclude -Iexamples src/RingBufferEngine.cpp src/PlaybackController.cpp examples/window_capture_demo.cpp -lgdi32 -luser32 -pthread -o window_capture_demo.exe
./window_capture_demo.exe "ScrcpyCapture" 30
```

Das Programm sucht das Fenster, sammelt ein paar Sekunden Frames und
speichert danach einen Frame als `capture_test.bmp` – öffne die Datei und
prüfe **visuell**, ob wirklich dein Handybild zu sehen ist. Falls das Bild
schwarz bleibt: das ist ein bekanntes Risiko bei GPU-gerendertem Content
(scrcpy nutzt SDL2/OpenGL) – der Code nutzt bereits `PW_RENDERFULLCONTENT`
dagegen, aber falls es trotzdem nicht klappt, ist der nächste Schritt eine
Windows Graphics Capture API / DXGI Desktop Duplication basierte Quelle
(aufwändiger, aber zuverlässiger bei Hardware-Rendering).

## Stresstests

`examples/stress_test.cpp` prüft automatisiert (PASS/FAIL statt "schauen und
hoffen"):

- **Test 1**: lange bei 30 fps laufen lassen, dann Pause / 500 Frames zurück /
  500 vor / Live — prüft Sequenz-Konsistenz und Klemmen an den Puffergrenzen.
- **Test 2**: Last bei 120 fps über einen Zeitraum, mit RSS-Speicher-Ausgabe
  pro Sekunde (für CPU% zusätzlich Task-Manager/htop parallel beobachten).
- **Test 3**: Kapazität 600, 5000 Frames am Stück ohne Wartezeit — prüft, dass
  Frame 1 wirklich weg ist und Frame 4401 tatsächlich der älteste ist.

```bash
g++ -std=c++20 -O2 -Iinclude -Iexamples src/*.cpp examples/stress_test.cpp -pthread -o rbe_stress_test

./rbe_stress_test test3            # Überlauf-Test (dauert Sekundenbruchteile)
./rbe_stress_test test1 300        # 5 Minuten bei 30fps, dann Scrub-Check
./rbe_stress_test test2 60         # 1 Minute bei 120fps, dabei Task-Manager beobachten
./rbe_stress_test all              # alle drei kurz hintereinander (Schnellcheck)
```

Unter MSYS2/MinGW zusätzlich `-lpsapi` anhängen, damit der Speicherverbrauch
korrekt ausgelesen werden kann:

```bash
g++ -std=c++20 -O2 -Iinclude -Iexamples src/*.cpp examples/stress_test.cpp -pthread -lpsapi -o rbe_stress_test.exe
```

## Build

```bash
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
cmake --build .
./rbe_example
```

Alternativ direkt mit g++ getestet:

```bash
g++ -std=c++20 -O2 -Iinclude src/*.cpp examples/main.cpp -pthread -o rbe_example
```

## Dateien

```
include/rbe/Frame.hpp             Frame-Datenstruktur (unveränderlich, shared_ptr-basiert)
include/rbe/IFrameSink.hpp        Schnittstelle, die Quellen kennen (pushFrame)
include/rbe/IFrameObserver.hpp    Erweiterungspunkt für Marker/Analyse
include/rbe/RingBufferEngine.hpp  Kern-Ringpuffer, thread-sicher
include/rbe/PlaybackController.hpp Leseposition: Live/Pause/Step/Seek
src/RingBufferEngine.cpp
src/PlaybackController.cpp
examples/main.cpp                 Dummy-Quelle + Producer/Consumer-Demo
CMakeLists.txt
```
