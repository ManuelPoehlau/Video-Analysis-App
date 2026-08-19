#pragma once

#include <cstdint>

// Nicht besitzender Blick auf einen dekodierten Frame.
// Der Decoder besitzt den Speicher (z.B. Zeilenpuffer aus sws_scale) und
// garantiert dessen Gültigkeit nur für die Dauer von IFrameSink::onFrame().
// Wenn der Sink den Frame behalten will, muss er ihn selbst kopieren.
struct FrameView {
    const uint8_t* data;   // z.B. BGR24, tight- oder stride-gepackt
    int width;
    int height;
    int strideBytes;       // Bytes pro Zeile (kann > width * bytesPerPixel sein)
    int64_t ptsUs;         // Timestamp in Mikrosekunden, wie von der Quelle geliefert
};
