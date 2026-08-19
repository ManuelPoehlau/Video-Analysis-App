#pragma once

#include <memory>
#include "IVideoSource.h"
#include "IFrameSink.h"

// Einstiegspunkt für die GUI. Kennt weder adb noch FFmpeg noch scrcpy im
// Detail - das steckt in der konkreten IVideoSource-Implementierung.
// Kennt auch die RingBufferEngine nur über IFrameSink.
class CaptureSession {
public:
    // source: z.B. eine ScrcpyStreamSource-Instanz.
    // sink: z.B. die RingBufferEngine. Muss mindestens so lange leben wie
    // die Session läuft.
    CaptureSession(std::unique_ptr<IVideoSource> source, IFrameSink& sink);
    ~CaptureSession();

    // Reihenfolge (intern, in start()):
    //   1. Quelle starten (adb/Server/Socket/Decoder je nach Implementierung)
    //   2. ab hier laufen onFrame()-Callbacks Richtung sink
    // Liefert false, wenn der Start fehlschlägt.
    bool start();

    // Reihenfolge (intern, in stop()):
    //   1. Quelle stoppen und deren Thread joinen
    //   2. danach kommen garantiert keine weiteren onFrame()-Callbacks mehr
    void stop();

    bool isRunning() const;

private:
    std::unique_ptr<IVideoSource> source_;
    IFrameSink& sink_;
};
