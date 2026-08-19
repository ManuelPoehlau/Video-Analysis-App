#pragma once

#ifdef _WIN32

#include <atomic>
#include <string>
#include <windows.h>

#include "rbe/PlaybackController.hpp"

// Analyse-Overlay: bewusst als eigenstaendiges, vom Capture-/Playback-Stack
// unabhaengiges Modul (siehe Architekturplan). Pfade ggf. an die tatsaechliche
// Ordnerstruktur/CMake-Include-Pfade anpassen, falls /analysis woanders liegt.
#include "analysis/AnalysisRenderer.h"
#include "analysis/AnalysisStore.h"
#include "analysis/AnalysisTimeMeasurement.h"
#include "analysis/AnalysisTool.h"
#include "analysis/AnalysisViewport.h"
#include "PlaybackTimestampProvider.hpp"

namespace rbe {

enum class ViewerWindowMode {
    Normal,
    Maximized,
    Fullscreen
};

class VideoViewer {
public:
    explicit VideoViewer(
        PlaybackController& playback,
        std::string title = "RingBuffer Viewer",
        int refreshHz = 60
    );

    ~VideoViewer();

    VideoViewer(const VideoViewer&) = delete;
    VideoViewer& operator=(const VideoViewer&) = delete;

    // Startet das Fenster und blockiert bis zum Schließen.
    void show();

    void setWindowMode(ViewerWindowMode mode);
    void setAlwaysOnTop(bool enabled);

private:
    static constexpr const wchar_t* kClassName =
        L"RbeVideoViewerWindowClass";

    void registerWindowClass();
    void createWindow();

    static LRESULT CALLBACK staticWndProc(
        HWND hwnd,
        UINT msg,
        WPARAM wParam,
        LPARAM lParam
    );

    LRESULT handleMessage(
        HWND hwnd,
        UINT msg,
        WPARAM wParam,
        LPARAM lParam
    );

    void onPaint(HWND hwnd);

    void applyWindowMode(ViewerWindowMode mode);
    void applyAlwaysOnTop(bool enabled);

    void ensureBackBuffer(
        HDC windowDc,
        int width,
        int height
    );

    void releaseBackBuffer();

private:
    PlaybackController& playback_;

    std::string title_;
    int refreshHz_;

    static constexpr UINT kSetWindowModeMessage = WM_APP + 1;
    static constexpr UINT kSetAlwaysOnTopMessage = WM_APP + 2;

    HWND hwnd_ = nullptr;

    std::atomic<ViewerWindowMode>
        requestedWindowMode_{ViewerWindowMode::Normal};

    std::atomic<bool>
        requestedAlwaysOnTop_{false};

    // ---------------------------------------------------------
    // Fenstermodus
    // ---------------------------------------------------------

    bool fullscreen_ = false;

    // Fenstermodus, der vor Fullscreen aktiv war.
    // Dadurch kann F11 aus Fullscreen wieder genau dorthin
    // zurueckkehren.
    ViewerWindowMode previousWindowMode_ =
        ViewerWindowMode::Normal;

    // Originaler Windows-Fensterzustand vor Fullscreen.
    LONG_PTR windowedStyle_ = 0;
    LONG_PTR windowedExStyle_ = 0;

    WINDOWPLACEMENT windowedPlacement_{
        sizeof(WINDOWPLACEMENT)
    };

    UINT_PTR timerId_ = 0;

    // ---------------------------------------------------------
    // Double Buffering
    // ---------------------------------------------------------

    // onPaint() zeichnet komplett in diesen Speicher-DC.
    // Erst am Ende wird das fertige Bild per BitBlt auf das
    // Fenster kopiert.
    HDC backDc_ = nullptr;
    HBITMAP backBitmap_ = nullptr;
    HBITMAP backBitmapOld_ = nullptr;

    int backWidth_ = 0;
    int backHeight_ = 0;

    // ---------------------------------------------------------
    // Analyse-Overlay
    // ---------------------------------------------------------
    //
    // Bewusst nur ueber die schmalen /analysis-Typen angebunden: der
    // VideoViewer reicht lediglich Frame-Metadaten (Sequenznummer,
    // Breite/Hoehe, aktuelles Bild-Rechteck) durch und ruft am Ende den
    // Renderer auf. Kein Wissen ueber Punkte/Linien/Winkel-Details hier,
    // und die RingBufferEngine/PlaybackController wissen umgekehrt nichts
    // von der Analyse.

    analysis::AnalysisStore analysisStore_;
    analysis::AnalysisTool analysisTool_{analysisStore_};

    // Adapter fuer die Zeitmessung (siehe PlaybackTimestampProvider.hpp);
    // konstruiert nach playback_, da er eine Referenz darauf haelt.
    PlaybackTimestampProvider timestampProvider_{playback_};

    // Id der zuletzt abgeschlossenen Zeitmessung, fuer die Titel-Anzeige.
    analysis::ObjectId lastTimeMarkId_ = analysis::kInvalidObjectId;

    // Zuletzt in onPaint() berechnetes Bild-Rechteck (ohne Letterboxing-
    // Balken) plus Frame-Aufloesung. Wird fuer die Umrechnung von Fenster-
    // auf Frame-Koordinaten bei Mausereignissen benoetigt.
    // frameWidth/frameHeight == 0 bedeutet: noch kein gueltiges Bild
    // gezeichnet, Mausereignisse werden dann ignoriert.
    analysis::FrameViewport lastFrameViewport_{};
};

} // namespace rbe

#endif // _WIN32