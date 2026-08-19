#pragma once

#include <cstdint>

// Passiver Abgriff (Tee) fuer den komprimierten Rohstream einer Quelle,
// VOR dem Decoder. Gegenstueck zu IFrameSink, das dekodierte Frames
// transportiert - hier fliessen die unveraenderten Stream-Bytes (bei
// scrcpy: headerloser Annex-B-H.264-Elementarstream).
//
// Vertrag fuer Implementierungen:
//   - Alle drei Methoden werden vom Capture-Thread der Quelle aufgerufen.
//     Sie duerfen NICHT blockieren (kein Disk-I/O, kein Warten) - schwere
//     Arbeit gehoert auf einen eigenen Thread der Implementierung.
//   - data ist nur fuer die Dauer des Aufrufs gueltig (Eigentum bleibt
//     beim Aufrufer); wer die Bytes behalten will, muss kopieren.
//   - Chunk-Grenzen sind beliebig (Socket-Reads), NICHT an NAL-Unit-
//     oder Access-Unit-Grenzen ausgerichtet.
//   - Fehler der Implementierung duerfen den Capture-Datenfluss nicht
//     beeinflussen (keine Exceptions nach aussen werfen).
class IStreamTap {
public:
    virtual ~IStreamTap() = default;

    // Stream beginnt (Verbindung steht, erste Bytes folgen).
    virtual void onStreamStart() = 0;

    // Naechster roher Byte-Chunk, exakt so wie vom Transport gelesen.
    virtual void onStreamData(const uint8_t* data, int size) = 0;

    // Stream ist beendet (Stop oder Fehler). Muss die Verarbeitung
    // abschliessen, bevor der Aufruf zurueckkehrt (z.B. Datei
    // finalisieren) - danach kommen keine Daten mehr.
    virtual void onStreamEnd() = 0;
};
