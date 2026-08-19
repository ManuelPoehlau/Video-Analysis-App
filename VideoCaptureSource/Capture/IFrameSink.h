#pragma once

#include <string>
#include "FrameView.h"

// Wird von RingBufferEngine implementiert.
// Kennt keine Videoquelle, keinen Decoder, kein FFmpeg, kein scrcpy/adb.
class IFrameSink {
public:
    virtual ~IFrameSink() = default;

    // Wird aufgerufen, wenn eine neue Sitzung beginnt oder sich die
    // Auflösung ändert (z.B. Geräte-Rotation). Vor dem ersten onFrame()
    // garantiert mindestens ein Aufruf.
    virtual void onSessionStart(int width, int height) = 0;

    // Wird pro dekodiertem Frame aufgerufen, synchron im Thread der Quelle.
    // Muss schnell sein (kopieren/puffern, keine schwere Verarbeitung),
    // um die Quelle nicht auszubremsen.
    virtual void onFrame(const FrameView& frame) = 0;

    // Verbindung verloren / Decoder-Fehler / Quelle beendet sich unerwartet.
    virtual void onSourceError(const std::string& message) = 0;
};
