#pragma once

// Verbindet die beiden bisher unabhaengigen Module:
//   - VideoCaptureSource (IFrameSink mit onSessionStart/onFrame/onSourceError,
//     FrameView mit rohem Pointer+Stride+ptsUs)
//   - RingBufferEngine (rbe::IFrameSink mit pushFrame(rbe::Frame), Frame
//     mit shared_ptr<vector<uint8_t>>+FrameMeta)
//
// Bewusst als duenner Adapter, kein neues drittes Interface: beide Module
// bleiben komplett unabhaengig voneinander kompilierbar (VideoCaptureSource
// kennt rbe nicht, rbe kennt VideoCaptureSource nicht). Diese eine Datei ist
// die einzige, die beide Header inkludiert.

#include <chrono>
#include <cstring>
#include <iostream>
#include <memory>
#include <vector>

#include "IFrameSink.h"   // VideoCaptureSource
#include "rbe/IFrameSink.hpp"
#include "rbe/Frame.hpp"

class ScrcpyCaptureSink : public IFrameSink {
public:
    explicit ScrcpyCaptureSink(rbe::IFrameSink& rbeSink) : rbeSink_(rbeSink) {}

    void onSessionStart(int width, int height) override {
        std::cout << "[VideoCaptureSource] Session gestartet: "
                  << width << "x" << height << "\n";
    }

    void onFrame(const FrameView& frame) override {
        // Kopie noetig: FrameView.data ist nur fuer die Dauer dieses Aufrufs
        // gueltig (Eigentum bleibt beim Decoder), rbe::Frame braucht einen
        // eigenen, unabhaengigen shared_ptr-Puffer.
        //
        // Bewusst auf dicht gepacktes BGR24 (width*3) normalisieren: GDI
        // StretchDIBits/BI_RGB erwartet DWORD-Zeilen, und ein groesserer
        // FFmpeg-Stride ohne Anpassung erzeugt schraeges Bild / Farbsaeume.
        const int srcStride = frame.strideBytes;
        const int dstStride = frame.width * 3;
        auto buffer = std::make_shared<std::vector<uint8_t>>(
            static_cast<size_t>(dstStride) * static_cast<size_t>(frame.height));

        if (srcStride == dstStride) {
            std::memcpy(buffer->data(), frame.data, buffer->size());
        } else {
            for (int y = 0; y < frame.height; ++y) {
                std::memcpy(buffer->data() + static_cast<size_t>(y) * dstStride,
                            frame.data + static_cast<size_t>(y) * srcStride,
                            static_cast<size_t>(dstStride));
            }
        }

        rbe::FrameMeta meta;
        // Bewusst Ankunftszeit an der Engine (steady_clock), nicht
        // frame.ptsUs uebernehmen: ptsUs ist eine system_clock-Epochenzeit
        // (siehe H264Decoder), FrameMeta.captureTime ist eine monotone
        // steady_clock-Zeit - beide sind nicht ineinander umrechenbar.
        // Genau das Muster, das WindowCaptureSource.hpp bereits verwendet.
        meta.captureTime = std::chrono::steady_clock::now();
        meta.width = frame.width;
        meta.height = frame.height;
        meta.stride = static_cast<size_t>(dstStride);
        meta.format = rbe::PixelFormat::BGR24;

        rbeSink_.pushFrame(rbe::Frame(meta, buffer));
    }

    void onSourceError(const std::string& message) override {
        std::cerr << "[VideoCaptureSource] Fehler: " << message << "\n";
    }

private:
    rbe::IFrameSink& rbeSink_;
};
