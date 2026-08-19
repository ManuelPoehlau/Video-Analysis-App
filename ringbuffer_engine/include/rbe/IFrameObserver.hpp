#pragma once

#include "Frame.hpp"

namespace rbe {

// Erweiterungspunkt fuer spaetere Funktionen: Marker-Setzen, Live-Analyse,
// Zeitlupen-Trigger, automatische Ereigniserkennung usw.
//
// Beobachter werden SYNCHRON aus dem Schreib-Pfad heraus benachrichtigt
// (also im Kontext des Threads, der pushFrame() aufruft). Ein Beobachter
// darf daher niemals blockierend oder rechenintensiv arbeiten - stattdessen
// sollte er den Frame (oder nur dessen Metadaten/Sequenznummer) in eine
// eigene Queue legen und in einem eigenen Worker-Thread verarbeiten.
class IFrameObserver {
public:
    virtual ~IFrameObserver() = default;
    virtual void onFrameAvailable(const Frame& frame) = 0;
};

} // namespace rbe
