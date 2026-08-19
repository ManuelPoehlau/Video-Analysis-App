#pragma once

#include "Frame.hpp"

namespace rbe {

// Das ist die GESAMTE Schnittstelle, die eine Videoquelle kennen muss.
// Jede Quelle (scrcpy, DroidCam, USB-Webcam, HDMI-Capture, Dateiwiedergabe,
// Testgenerator, ...) implementiert ihre eigene Beschaffungs-/Decodierlogik
// unabhaengig und ruft am Ende lediglich pushFrame() auf.
//
// Die Engine selbst kennt umgekehrt NICHTS von der Quelle - kein Threading-
// Modell, kein Protokoll, kein Codec. Diese Entkopplung ist bewusst so
// gewaehlt, damit neue Quellen ergaenzt werden koennen, ohne die
// Ringpuffer-Engine anzufassen.
class IFrameSink {
public:
    virtual ~IFrameSink() = default;

    // Wird von der Quelle fuer jeden neu decodierten Frame aufgerufen.
    // Muss von einem beliebigen Thread aus sicher aufrufbar sein
    // (die Engine ist dafuer verantwortlich, sich selbst zu synchronisieren).
    virtual void pushFrame(Frame frame) = 0;
};

} // namespace rbe
