#pragma once

class IFrameSink;

// Wird von ScrcpyStreamSource implementiert (später ggf. von weiteren
// Quellen). Liefert ausschließlich Frames + Fehler/Status an den Sink.
// Enthält bewusst keine GUI-, Ringbuffer- oder Marker-Logik.
class IVideoSource {
public:
    virtual ~IVideoSource() = default;

    // Startet die Quelle asynchron (eigener Thread intern). Liefert false,
    // wenn der Start unmittelbar fehlschlägt (z.B. adb nicht erreichbar).
    // Frames/Fehler kommen danach ausschließlich über 'sink'.
    virtual bool start(IFrameSink& sink) = 0;

    // Stoppt die Quelle und wartet, bis der interne Thread beendet ist.
    // Danach werden keine sink-Callbacks mehr ausgelöst.
    virtual void stop() = 0;

    virtual bool isRunning() const = 0;
};
