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

    // ---------------------------------------------------------
    // Timeline (scrubbarer RingBuffer-Bereich, KEINE Marker -
    // Marker gehoeren ausschliesslich zum spaeteren MPV-Analyseplayer)
    // ---------------------------------------------------------

    // Zeichnet die Timeline-Leiste in das uebergebene Rechteck
    // (Client-Koordinaten). dc ist derselbe Back-Buffer-DC wie fuer das
    // Video, damit alles in einem BitBlt auf den Bildschirm kommt.
    void drawTimeline(HDC dc, const RECT& timelineRect);

    // Rechnet eine X-Position (Client-Koordinaten) innerhalb von
    // lastTimelineRect_ in 0.0..1.0 um und scrubbt den PlaybackController
    // dorthin. Kein Effekt, falls x ausserhalb des zuletzt gezeichneten
    // Timeline-Rechtecks liegt (lastTimelineRect_ ist dann leer/0).
    void scrubTimelineToX(int x);

    // ---------------------------------------------------------
    // Maus-Bedienleiste (ruft ausschliesslich vorhandene
    // PlaybackController-Funktionen auf, siehe onToolbarButtonPressed())
    // ---------------------------------------------------------

    enum class ToolbarButton {
        JumpToStart,
        PlayBackward,
        PlayForward,
        FreezeStop,
        JumpToEnd,
        LiveFreezeToggle,
        Count
    };

    // Zeichnet die Bedienleiste in das uebergebene Rechteck (Client-
    // Koordinaten) und aktualisiert lastButtonRects_ fuer die
    // nachfolgenden Maus-Hit-Tests.
    void drawToolbar(HDC dc, const RECT& toolbarRect);

    // Prueft, ob (x, y) auf einem der zuletzt gezeichneten Buttons liegt,
    // und loest ggf. dessen Aktion aus. Gibt true zurueck, falls ein
    // Button getroffen wurde (Aufrufer soll dann kein Analyse-Overlay-
    // Event mehr auswerten).
    bool handleToolbarClick(int x, int y);

    // Zentrale Dispatch-Stelle: uebersetzt einen Button (oder Hotkey) in
    // exakt den gleichen PlaybackController-Aufruf. Wird sowohl von
    // handleToolbarClick() als auch von den entsprechenden Hotkey-Faellen
    // in handleMessage() aufgerufen, damit Maus und Tastatur garantiert
    // identisch reagieren.
    void onToolbarButtonPressed(ToolbarButton button);

    void applyWindowMode(ViewerWindowMode mode);
    void applyAlwaysOnTop(bool enabled);

    void ensureBackBuffer(
        HDC windowDc,
        int width,
        int height
    );

    void releaseBackBuffer();

    // ---------------------------------------------------------
    // Phase 2 Layout-Prototyp: drei einklappbare Leisten unterhalb des
    // Videos (Analyse / Playback / Status), siehe docs/viewer/
    // VIEWER_ROADMAP.md. Reine Darstellungs-/Klapplogik - fuer den
    // Playback-Inhalt werden ausschliesslich die bereits vorhandenen
    // drawTimeline()/drawToolbar()-Funktionen wiederverwendet, keine neue
    // Analyse- oder Playback-Logik.
    // ---------------------------------------------------------

    enum class ViewerBar {
        Analysis,
        Playback,
        Status
    };

    // Zeichnet den immer sichtbaren Header (Titel + Auf-/Zuklapp-Pfeil)
    // einer Leiste in das uebergebene Rechteck und merkt sich dessen
    // Position fuer den nachfolgenden Klick-Hit-Test (siehe
    // handleBarHeaderClick()).
    void drawBarHeader(
        HDC dc,
        const RECT& rect,
        ViewerBar bar,
        const char* label,
        bool expanded
    );

    // Zeichnet einen einfachen Platzhalter-Inhalt (nur Text, keine
    // Interaktion) fuer die Analyse-/Status-Leiste. Bewusst ohne jede
    // Analyse-/Playback-Logik - dient ausschliesslich dazu, den Layout-
    // Prototypen sichtbar/testbar zu machen (siehe Auftrag: "Ziel dieses
    // Schrittes ist ausschliesslich: Layout sichtbar testen koennen").
    void drawPlaceholderContent(
        HDC dc,
        const RECT& rect,
        const char* label
    );

    // Prueft, ob (x, y) auf einem der drei zuletzt gezeichneten Bar-
    // Header liegt, und toggelt ggf. dessen Auf-/Zugeklappt-Zustand. Gibt
    // true zurueck, falls ein Header getroffen wurde (Aufrufer soll dann
    // keinen weiteren Klick - Toolbar/Timeline/Analyse-Overlay - mehr
    // auswerten). Hat bewusst Vorrang vor allen anderen Klick-Zielen.
    bool handleBarHeaderClick(int x, int y);

    // ---------------------------------------------------------
    // Analyse-Leiste (siehe docs/viewer/VIEWER_ROADMAP.md, Abschnitt 2+3):
    // Werkzeug-Buttons (Navigation/NONE + sechs Analysewerkzeuge) und
    // Persistenz-Auswahl fuer neu erstellte Objekte. Reine UI-Schicht -
    // ruft ausschliesslich vorhandene AnalysisTool-Funktionen auf
    // (setMode()/setPersistenceMode()), keine neue Analyse-Logik.
    // ---------------------------------------------------------

    // Reihenfolge = Reihenfolge der Buttons von links nach rechts und
    // Zyklus-Reihenfolge des Hotkeys L.
    static constexpr analysis::ToolMode kAnalysisToolOrder[] = {
        analysis::ToolMode::None,
        analysis::ToolMode::PlacingPoint,
        analysis::ToolMode::DrawingLine,
        analysis::ToolMode::MeasuringAngle,
        analysis::ToolMode::Selecting,
        analysis::ToolMode::DrawingHorizontalGridline,
        analysis::ToolMode::DrawingVerticalGridline,
    };

    static constexpr size_t kAnalysisToolCount =
        sizeof(kAnalysisToolOrder) / sizeof(kAnalysisToolOrder[0]);

    // Zeichnet den Inhalt der Analyse-Leiste und merkt sich die Button-
    // Rechtecke fuer handleAnalysisBarClick().
    void drawAnalysisBar(HDC dc, const RECT& rect);

    // Prueft, ob (x, y) im zuletzt gezeichneten Inhalt der Analyse-Leiste
    // liegt. Treffer auf einen Werkzeug-Button waehlt das Werkzeug, Treffer
    // auf die Persistenz-Auswahl oeffnet deren Menue. Gibt true zurueck,
    // sobald der Klick irgendwo in der Leiste lag (auch zwischen den
    // Buttons) - er darf dann NICHT als Analyse-Klick ins Bild durchfallen.
    bool handleAnalysisBarClick(HWND hwnd, int x, int y);

    // Gemeinsamer Einstieg fuer Button-Klick, Hotkey L und Ziffern-Hotkeys,
    // damit Maus und Tastatur garantiert identisch reagieren.
    void selectAnalysisTool(analysis::ToolMode mode);

    // Oeffnet direkt unter der Persistenz-Auswahl ein Popup-Menue mit
    // Frame/Persistent/BufferWide (aktueller Modus mit Haken).
    void showPersistenceMenu(HWND hwnd);

private:
    PlaybackController& playback_;

    std::string title_;
    int refreshHz_;

    static constexpr UINT kSetWindowModeMessage = WM_APP + 1;
    static constexpr UINT kSetAlwaysOnTopMessage = WM_APP + 2;

    HWND hwnd_ = nullptr;

    // Hoehe der Timeline-Leiste unterhalb des Videos, in Pixeln (Client-
    // Koordinaten). Die Videoflaeche wird um diesen Betrag verkleinert.
    static constexpr int kTimelineHeight = 28;

    // Nominelle Framerate fuer die Echtzeit-Wiedergabe (Pfeiltasten
    // hoch/runter). Sollte in etwa der tatsaechlichen Aufnahme-FPS der
    // Quelle entsprechen - aktuell als fester Wert angenommen (siehe
    // Projektnotizen: FPS in der Praxis auf 30 fixiert). Bei Bedarf spaeter
    // durch einen tatsaechlichen Quellwert ersetzen (z.B. aus den
    // Frame-Metadaten oder der RingBufferConfig).
    static constexpr double kDefaultPlaybackFps = 30.0;

    // true zwischen WM_LBUTTONDOWN und WM_LBUTTONUP, wenn der Klick in
    // der Timeline-Leiste begonnen hat - laesst WM_MOUSEMOVE dann weiter
    // scrubben, auch wenn die Maus kurzzeitig die Leiste verlaesst.
    bool scrubbingTimeline_ = false;

    // Zuletzt in onPaint()/drawTimeline() berechnetes Timeline-Rechteck
    // (Client-Koordinaten), fuer die Maus-Hit-Tests in
    // WM_LBUTTONDOWN/WM_MOUSEMOVE. Breite/Hoehe 0, solange noch nichts
    // gezeichnet wurde.
    RECT lastTimelineRect_{};

    // Hoehe der Maus-Bedienleiste unterhalb der Timeline, in Pixeln.
    static constexpr int kToolbarHeight = 34;

    // Zuletzt in onPaint()/drawToolbar() berechnete Button-Rechtecke
    // (Client-Koordinaten), Index = ToolbarButton. Breite/Hoehe 0 fuer
    // Eintraege, solange noch nichts gezeichnet wurde.
    RECT lastButtonRects_[static_cast<size_t>(ToolbarButton::Count)]{};

    // ---------------------------------------------------------
    // Phase 2 Layout-Prototyp: Bar-Zustand (Analyse/Playback/Status)
    // ---------------------------------------------------------

    // Hoehe des immer sichtbaren Bar-Headers (Titel + Auf-/Zuklapp-Pfeil).
    static constexpr int kBarHeaderHeight = 22;

    // Hoehe des Platzhalter-Inhalts der Analyse- bzw. Status-Leiste, wenn
    // aufgeklappt. Die Playback-Leiste hat keinen eigenen Konstanten-Wert
    // dafuer - ihr Inhalt ist die bestehende Timeline+Bedienleiste
    // (kTimelineHeight + kToolbarHeight, siehe oben).
    static constexpr int kAnalysisContentHeight = 34;
    static constexpr int kStatusContentHeight = 24;

    // Initial sind alle drei Leisten aufgeklappt (siehe Auftrag).
    bool analysisBarExpanded_ = true;
    bool playbackBarExpanded_ = true;
    bool statusBarExpanded_ = true;

    // Zuletzt in onPaint()/drawBarHeader() berechnete Header-Rechtecke
    // (Client-Koordinaten), fuer den Klick-Hit-Test in
    // handleBarHeaderClick(). Breite/Hoehe 0, solange nicht gezeichnet.
    RECT lastAnalysisHeaderRect_{};
    RECT lastPlaybackHeaderRect_{};
    RECT lastStatusHeaderRect_{};

    // Zuletzt in drawAnalysisBar() berechnete Rechtecke (Client-
    // Koordinaten). Breite/Hoehe 0, solange die Leiste zugeklappt bzw.
    // noch nicht gezeichnet ist.
    RECT lastAnalysisContentRect_{};
    RECT lastAnalysisToolRects_[kAnalysisToolCount]{};
    RECT lastPersistenceRect_{};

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