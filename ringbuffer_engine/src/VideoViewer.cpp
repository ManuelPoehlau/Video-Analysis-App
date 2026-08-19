#ifdef _WIN32

#include "VideoViewer.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <utility>
#include <vector>
#include <windowsx.h> // GET_X_LPARAM / GET_Y_LPARAM

namespace rbe {

VideoViewer::VideoViewer(
    PlaybackController& playback,
    std::string title,
    int refreshHz)
    :
    playback_(playback),
    title_(std::move(title)),
    refreshHz_(refreshHz)
{
    // Startmodus fuers Analyse-Werkzeug, damit der erste Klick nach dem
    // Start direkt einen Punkt setzt (statt im wirkungslosen ToolMode::None
    // zu landen). Mit L kann waehrend der Laufzeit umgeschaltet werden.
    analysisTool_.setMode(analysis::ToolMode::PlacingPoint);
}


VideoViewer::~VideoViewer()
{
    releaseBackBuffer();

    if (hwnd_ && IsWindow(hwnd_))
        DestroyWindow(hwnd_);
}


void VideoViewer::ensureBackBuffer(
    HDC windowDc,
    int width,
    int height)
{
    if (backDc_ &&
        width == backWidth_ &&
        height == backHeight_)
    {
        return;
    }

    releaseBackBuffer();

    if (width <= 0 || height <= 0)
        return;

    backDc_ = CreateCompatibleDC(windowDc);

    backBitmap_ =
        CreateCompatibleBitmap(
            windowDc,
            width,
            height
        );

    backBitmapOld_ =
        static_cast<HBITMAP>(
            SelectObject(
                backDc_,
                backBitmap_
            )
        );

    backWidth_ = width;
    backHeight_ = height;
}


void VideoViewer::releaseBackBuffer()
{
    if (backDc_)
    {
        if (backBitmapOld_)
        {
            SelectObject(
                backDc_,
                backBitmapOld_
            );

            backBitmapOld_ = nullptr;
        }

        DeleteDC(backDc_);
        backDc_ = nullptr;
    }

    if (backBitmap_)
    {
        DeleteObject(backBitmap_);
        backBitmap_ = nullptr;
    }

    backWidth_ = 0;
    backHeight_ = 0;
}


void VideoViewer::show()
{
    registerWindowClass();
    createWindow();

    if (!hwnd_)
        return;

    applyAlwaysOnTop(
        requestedAlwaysOnTop_.load(
            std::memory_order_acquire
        )
    );

    applyWindowMode(
        requestedWindowMode_.load(
            std::memory_order_acquire
        )
    );

    ShowWindow(
        hwnd_,
        SW_SHOW
    );

    UpdateWindow(hwnd_);

    // Ohne dies erhaelt das Fenster u.U. nicht sofort den
    // Tastaturfokus (abhaengig davon, welcher Prozess/welches
    // Fenster gerade aktiv ist, wenn der Viewer gestartet wird).
    // WM_KEYDOWN/WM_SYSKEYDOWN kommen aber nur beim fokussierten
    // Fenster an - ohne SetForegroundWindow()/SetFocus() reagieren
    // F10/F11/Space/Pfeiltasten dann erst, nachdem man einmal von
    // Hand ins Fenster geklickt hat.
    SetForegroundWindow(hwnd_);
    SetFocus(hwnd_);

    UINT interval =
        refreshHz_ > 0
        ? static_cast<UINT>(1000 / refreshHz_)
        : 16;

    timerId_ =
        SetTimer(
            hwnd_,
            1,
            interval,
            nullptr
        );

    MSG msg;

    while (GetMessage(
        &msg,
        nullptr,
        0,
        0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
}


void VideoViewer::setWindowMode(
    ViewerWindowMode mode)
{
    requestedWindowMode_.store(
        mode,
        std::memory_order_release
    );

    if (hwnd_)
    {
        PostMessageW(
            hwnd_,
            kSetWindowModeMessage,
            static_cast<WPARAM>(mode),
            0
        );
    }
}


void VideoViewer::setAlwaysOnTop(
    bool enabled)
{
    requestedAlwaysOnTop_.store(
        enabled,
        std::memory_order_release
    );

    if (hwnd_)
    {
        PostMessageW(
            hwnd_,
            kSetAlwaysOnTopMessage,
            enabled ? 1 : 0,
            0
        );
    }
}


void VideoViewer::applyWindowMode(
    ViewerWindowMode mode)
{
    if (!hwnd_)
        return;


    // =========================================================
    // FULLSCREEN
    // =========================================================

    if (mode == ViewerWindowMode::Fullscreen)
    {
        if (fullscreen_)
            return;

        // Zustand vor Fullscreen merken.
        if (IsZoomed(hwnd_))
        {
            previousWindowMode_ =
                ViewerWindowMode::Maximized;
        }
        else
        {
            previousWindowMode_ =
                ViewerWindowMode::Normal;
        }


        // Originalen Windows-Fensterzustand sichern.
        windowedStyle_ =
            GetWindowLongPtrW(
                hwnd_,
                GWL_STYLE
            );

        windowedExStyle_ =
            GetWindowLongPtrW(
                hwnd_,
                GWL_EXSTYLE
            );

        windowedPlacement_.length =
            sizeof(WINDOWPLACEMENT);

        GetWindowPlacement(
            hwnd_,
            &windowedPlacement_
        );


        // Monitor bestimmen, auf dem sich das
        // Viewer-Fenster befindet.
        HMONITOR monitor =
            MonitorFromWindow(
                hwnd_,
                MONITOR_DEFAULTTONEAREST
            );

        MONITORINFO monitorInfo{
            sizeof(MONITORINFO)
        };

        GetMonitorInfoW(
            monitor,
            &monitorInfo
        );


        // Fensterrahmen entfernen.
        SetWindowLongPtrW(
            hwnd_,
            GWL_STYLE,
            WS_POPUP | WS_VISIBLE
        );


        // Auf gesamte Monitorflaeche setzen.
        SetWindowPos(
            hwnd_,
            HWND_TOP,
            monitorInfo.rcMonitor.left,
            monitorInfo.rcMonitor.top,
            monitorInfo.rcMonitor.right -
                monitorInfo.rcMonitor.left,
            monitorInfo.rcMonitor.bottom -
                monitorInfo.rcMonitor.top,
            SWP_FRAMECHANGED |
            SWP_NOOWNERZORDER
        );


        // Taskleiste nur im echten Fullscreen verstecken.
        HWND taskbar =
            FindWindowW(
                L"Shell_TrayWnd",
                nullptr
            );

        if (taskbar)
        {
            ShowWindow(
                taskbar,
                SW_HIDE
            );
        }


        fullscreen_ = true;

        return;
    }


    // =========================================================
    // FULLSCREEN VERLASSEN
    // =========================================================

    if (fullscreen_)
    {
        // Originalen Fensterstil wiederherstellen.
        //
        // WICHTIG: windowedStyle_ wurde beim Eintritt in den
        // Fullscreen-Modus mit GetWindowLongPtrW() gesichert.
        // War das Fenster zu diesem Zeitpunkt maximiert, enthaelt
        // windowedStyle_ noch das WS_MAXIMIZE-Bit. Wuerden wir es
        // unveraendert zurueckschreiben, waere das Fenster augenblicklich
        // wieder "maximiert", obwohl der tatsaechlich gewuenschte
        // Zielmodus (mode) etwas anderes sein kann (z.B. Normal). Das
        // WS_MAXIMIZE-Bit wird daher hier entfernt - der korrekte
        // Maximiert/Normal-Zustand wird weiter unten explizit ueber
        // ShowWindow(mode) gesetzt.
        SetWindowLongPtrW(
            hwnd_,
            GWL_STYLE,
            windowedStyle_ & ~static_cast<LONG_PTR>(WS_MAXIMIZE)
        );

        SetWindowLongPtrW(
            hwnd_,
            GWL_EXSTYLE,
            windowedExStyle_
        );


        // Frame neu berechnen.
        SetWindowPos(
            hwnd_,
            nullptr,
            0,
            0,
            0,
            0,
            SWP_NOMOVE |
            SWP_NOSIZE |
            SWP_NOZORDER |
            SWP_FRAMECHANGED
        );


        // Urspruengliche Position und Groesse wiederherstellen.
        //
        // showCmd wird bewusst auf SW_SHOWNORMAL erzwungen: Wir wollen
        // hier nur den normalen (nicht maximierten) Fensterbereich
        // (rcNormalPosition) uebernehmen, in korrekten Workspace-
        // Koordinaten (das rechnet SetWindowPlacement fuer uns um).
        // Der eigentliche Ziel-Modus (Normal vs. Maximized) wird gleich
        // im Anschluss ueber ShowWindow(mode) gesetzt - so entsteht kein
        // Zwischenschritt, der kurzzeitig den alten, u.U. falschen
        // Maximiert-Zustand aus windowedPlacement_ zeigt.
        windowedPlacement_.showCmd = SW_SHOWNORMAL;

        SetWindowPlacement(
            hwnd_,
            &windowedPlacement_
        );


        // Taskleiste wieder anzeigen.
        HWND taskbar =
            FindWindowW(
                L"Shell_TrayWnd",
                nullptr
            );

        if (taskbar)
        {
            ShowWindow(
                taskbar,
                SW_SHOW
            );
        }


        fullscreen_ = false;
    }


    // =========================================================
    // NORMAL / MAXIMIZED
    // =========================================================

    if (mode == ViewerWindowMode::Maximized)
    {
        ShowWindow(
            hwnd_,
            SW_MAXIMIZE
        );
    }
    else
    {
        ShowWindow(
            hwnd_,
            SW_RESTORE
        );

        // ShowWindow(SW_RESTORE) ist hier oft ein No-Op: Das Fenster
        // wurde weiter oben bereits per SetWindowPlacement() in den
        // normalen (nicht maximierten) Zustand versetzt, es gibt also
        // nichts mehr "wiederherzustellen". Ohne echten Zustandswechsel
        // aktiviert/fokussiert Windows das Fenster dabei nicht von
        // selbst (anders als beim SW_MAXIMIZE-Zweig oben, wo ein
        // echter Zustandswechsel stattfindet) - deshalb hier explizit
        // nachhelfen, sonst bleibt z.B. nach Fullscreen -> Windowed
        // der Tastaturfokus auf einem anderen Fenster haengen.
        SetForegroundWindow(hwnd_);
        SetFocus(hwnd_);
    }
}


void VideoViewer::applyAlwaysOnTop(
    bool enabled)
{
    if (!hwnd_)
        return;

    SetWindowPos(
        hwnd_,
        enabled
            ? HWND_TOPMOST
            : HWND_NOTOPMOST,
        0,
        0,
        0,
        0,
        SWP_NOMOVE |
        SWP_NOSIZE |
        SWP_NOACTIVATE
    );
}


void VideoViewer::registerWindowClass()
{
    static bool registered = false;

    if (registered)
        return;


    WNDCLASSW wc{};

    wc.lpfnWndProc =
        &VideoViewer::staticWndProc;

    wc.hInstance =
        GetModuleHandleW(nullptr);

    wc.lpszClassName =
        kClassName;

    wc.hCursor =
        LoadCursor(
            nullptr,
            IDC_ARROW
        );

    wc.hbrBackground =
        nullptr;


    RegisterClassW(&wc);

    registered = true;
}


void VideoViewer::createWindow()
{
    std::wstring wtitle(
        title_.begin(),
        title_.end()
    );


    hwnd_ =
        CreateWindowExW(
            0,
            kClassName,
            wtitle.c_str(),
            WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT,
            CW_USEDEFAULT,
            1280 + 16,
            720 + 59,
            nullptr,
            nullptr,
            GetModuleHandleW(nullptr),
            this
        );
}


LRESULT CALLBACK VideoViewer::staticWndProc(
    HWND hwnd,
    UINT msg,
    WPARAM wParam,
    LPARAM lParam)
{
    VideoViewer* self = nullptr;


    if (msg == WM_NCCREATE)
    {
        auto* cs =
            reinterpret_cast<CREATESTRUCTW*>(
                lParam
            );

        self =
            reinterpret_cast<VideoViewer*>(
                cs->lpCreateParams
            );

        SetWindowLongPtrW(
            hwnd,
            GWLP_USERDATA,
            reinterpret_cast<LONG_PTR>(
                self
            )
        );
    }
    else
    {
        self =
            reinterpret_cast<VideoViewer*>(
                GetWindowLongPtrW(
                    hwnd,
                    GWLP_USERDATA
                )
            );
    }


    if (self)
    {
        return self->handleMessage(
            hwnd,
            msg,
            wParam,
            lParam
        );
    }


    return DefWindowProcW(
        hwnd,
        msg,
        wParam,
        lParam
    );
}


LRESULT VideoViewer::handleMessage(
    HWND hwnd,
    UINT msg,
    WPARAM wParam,
    LPARAM lParam)
{
    switch (msg)
    {
        case WM_ERASEBKGND:
            return 1;


        case WM_TIMER:

            InvalidateRect(
                hwnd,
                nullptr,
                FALSE
            );

            return 0;


        case kSetWindowModeMessage:

            applyWindowMode(
                static_cast<ViewerWindowMode>(
                    wParam
                )
            );

            return 0;


        case kSetAlwaysOnTopMessage:

            applyAlwaysOnTop(
                wParam != 0
            );

            return 0;


        // =====================================================
        // F10: Normal <-> Maximiert bzw. Fullscreen -> Maximiert
        //
        // Windows behandelt F10 (ohne weitere Modifier) intern wie
        // eine System-Taste (aehnlich Alt): das Event kommt daher
        // als WM_SYSKEYDOWN an, NICHT als WM_KEYDOWN. Ohne diesen
        // Case landet es ungefangen in DefWindowProc, was den
        // (unsichtbaren) System-Menu-Tastaturmodus aktiviert -
        // dadurch wirkten zuvor auch andere Tasten (z.B. F11)
        // direkt danach teilweise "verschluckt" bzw. erratisch,
        // bis man den Menuemodus z.B. per Klick wieder verlassen
        // hat.
        // =====================================================

        case WM_SYSKEYDOWN:

            if (wParam == VK_F10)
            {
                if (fullscreen_)
                {
                    // Aus Fullscreen heraus geht F10 gezielt in
                    // den maximierten Zustand (nicht zurueck in
                    // den vorherigen Zustand - dafuer ist F11 da).
                    setWindowMode(
                        ViewerWindowMode::Maximized
                    );
                }
                else if (IsZoomed(hwnd))
                {
                    setWindowMode(
                        ViewerWindowMode::Normal
                    );
                }
                else
                {
                    setWindowMode(
                        ViewerWindowMode::Maximized
                    );
                }

                return 0;
            }

            break;


        case WM_KEYDOWN:

            switch (wParam)
            {
                // =================================================
                // F11: Fullscreen an/aus
                // =================================================

                case VK_F11:

                    if (fullscreen_)
                    {
                        // Zurueck zum Zustand vor Fullscreen.
                        setWindowMode(
                            previousWindowMode_
                        );
                    }
                    else
                    {
                        // Aktuellen Zustand merken.
                        previousWindowMode_ =
                            IsZoomed(hwnd)
                            ? ViewerWindowMode::Maximized
                            : ViewerWindowMode::Normal;

                        setWindowMode(
                            ViewerWindowMode::Fullscreen
                        );
                    }

                    return 0;


                // =================================================
                // SPACE: Live <-> Pause
                // =================================================

                case VK_SPACE:

                    if (playback_.mode() ==
                        PlaybackMode::Live)
                    {
                        playback_.pause();
                    }
                    else
                    {
                        playback_.returnToLive();
                    }

                    return 0;


                // =================================================
                // LINKS / RECHTS: Einzelbild
                // SHIFT = 15 Frames
                // =================================================

                case VK_LEFT:

                    if (GetKeyState(VK_SHIFT) & 0x8000)
                    {
                        playback_.step(-15);
                    }
                    else
                    {
                        playback_.step(-1);
                    }

                    return 0;


                case VK_RIGHT:

                    if (GetKeyState(VK_SHIFT) & 0x8000)
                    {
                        playback_.step(15);
                    }
                    else
                    {
                        playback_.step(1);
                    }

                    return 0;


                // =================================================
                // L: Analyse-Werkzeug wechseln
                // (Punkt setzen/verschieben -> Linie -> Winkel -> Auswahl ->
                // Horizontale Gridline -> Vertikale Gridline -> ...)
                // =================================================

                case 'L':
                {
                    analysis::ToolMode next;

                    switch (analysisTool_.mode())
                    {
                        case analysis::ToolMode::PlacingPoint:
                            next = analysis::ToolMode::DrawingLine;
                            break;

                        case analysis::ToolMode::DrawingLine:
                            next = analysis::ToolMode::MeasuringAngle;
                            break;

                        case analysis::ToolMode::MeasuringAngle:
                            next = analysis::ToolMode::Selecting;
                            break;

                        case analysis::ToolMode::Selecting:
                            next = analysis::ToolMode::DrawingHorizontalGridline;
                            break;

                        case analysis::ToolMode::DrawingHorizontalGridline:
                            next = analysis::ToolMode::DrawingVerticalGridline;
                            break;

                        default:
                            next = analysis::ToolMode::PlacingPoint;
                            break;
                    }

                    analysisTool_.setMode(next);

                    InvalidateRect(
                        hwnd,
                        nullptr,
                        FALSE
                    );

                    return 0;
                }


                // =================================================
                // P: Persistenz-Modus fuer NEU erstellte Objekte
                // umschalten (FRAME <-> PERSISTENT). Aendert NICHT
                // bereits vorhandene Objekte - nur was ab jetzt neu
                // erstellt wird.
                // =================================================

                case 'P':
                {
                    bool nowPersistent =
                        analysisTool_.persistenceMode() !=
                        analysis::PersistenceMode::Persistent;

                    analysisTool_.setPersistenceMode(
                        nowPersistent
                            ? analysis::PersistenceMode::Persistent
                            : analysis::PersistenceMode::Frame
                    );

                    InvalidateRect(
                        hwnd,
                        nullptr,
                        FALSE
                    );

                    return 0;
                }


                // =================================================
                // I / O: Zeitmessung Start/Ende markieren
                // (an der jeweils aktuellen Wiedergabeposition)
                // =================================================

                case 'I':

                    analysisTool_.markTimeStart();

                    InvalidateRect(
                        hwnd,
                        nullptr,
                        FALSE
                    );

                    return 0;


                case 'O':
                {
                    analysis::ObjectId newMark =
                        analysisTool_.markTimeEnd();

                    if (newMark != analysis::kInvalidObjectId)
                    {
                        lastTimeMarkId_ = newMark;
                    }

                    InvalidateRect(
                        hwnd,
                        nullptr,
                        FALSE
                    );

                    return 0;
                }


                // =================================================
                // Entf: aktuelle Auswahl (Punkt/Linie/Winkel) loeschen
                // =================================================

                case VK_DELETE:

                    analysisTool_.deleteSelection();

                    InvalidateRect(
                        hwnd,
                        nullptr,
                        FALSE
                    );

                    return 0;
            }

            break;


        // =====================================================
        // Analyse-Overlay: Mauseingabe
        //
        // Wird nur an das Analyse-Tool weitergereicht, wenn onPaint()
        // bereits ein gueltiges Bild-Rechteck berechnet hat
        // (lastFrameViewport_). Vorher (z.B. kurz nach dem Start, bevor
        // der erste Frame da ist) werden Klicks einfach ignoriert.
        // =====================================================

        case WM_LBUTTONDOWN:

            if (lastFrameViewport_.frameWidth > 0 &&
                lastFrameViewport_.frameHeight > 0)
            {
                analysisTool_.setCurrentSequence(
                    playback_.currentSequence()
                );

                bool shiftHeld = (wParam & MK_SHIFT) != 0;
                bool ctrlHeld = (wParam & MK_CONTROL) != 0;

                analysisTool_.onMouseDown(
                    static_cast<double>(GET_X_LPARAM(lParam)),
                    static_cast<double>(GET_Y_LPARAM(lParam)),
                    lastFrameViewport_,
                    shiftHeld,
                    ctrlHeld
                );

                InvalidateRect(
                    hwnd,
                    nullptr,
                    FALSE
                );
            }

            return 0;


        case WM_MOUSEMOVE:

            if (lastFrameViewport_.frameWidth > 0 &&
                lastFrameViewport_.frameHeight > 0)
            {
                bool ctrlHeld = (wParam & MK_CONTROL) != 0;

                bool changed = analysisTool_.onMouseMove(
                    static_cast<double>(GET_X_LPARAM(lParam)),
                    static_cast<double>(GET_Y_LPARAM(lParam)),
                    lastFrameViewport_,
                    ctrlHeld
                );

                if (changed)
                {
                    InvalidateRect(
                        hwnd,
                        nullptr,
                        FALSE
                    );
                }
            }

            return 0;


        case WM_LBUTTONUP:

            analysisTool_.onMouseUp();

            return 0;


        case WM_PAINT:

            onPaint(hwnd);

            return 0;


        case WM_DESTROY:

            if (timerId_)
            {
                KillTimer(
                    hwnd,
                    timerId_
                );

                timerId_ = 0;
            }

            PostQuitMessage(0);

            return 0;
    }


    return DefWindowProcW(
        hwnd,
        msg,
        wParam,
        lParam
    );
}


void VideoViewer::onPaint(
    HWND hwnd)
{
    PAINTSTRUCT ps;

    HDC hdc =
        BeginPaint(
            hwnd,
            &ps
        );


    RECT client;

    GetClientRect(
        hwnd,
        &client
    );


    int destW =
        client.right -
        client.left;

    int destH =
        client.bottom -
        client.top;


    ensureBackBuffer(
        hdc,
        destW,
        destH
    );

    HDC drawDc =
        backDc_
        ? backDc_
        : hdc;


    auto frame =
        playback_.currentFrame();


    // =========================================================
    // Fenstertitel aktualisieren
    // =========================================================

    {
        char titleBuf[256];
        char analysisBuf[160];

        const char* modeStr =
            playback_.mode() ==
                PlaybackMode::Live
            ? "LIVE"
            : "PAUSE";


        if (frame)
        {
            std::snprintf(
                titleBuf,
                sizeof(titleBuf),
                "Scrcpy Camera  [%s]  seq=%llu  (-%llu)  %dx%d",
                modeStr,
                static_cast<unsigned long long>(
                    frame->meta().sequence
                ),
                static_cast<unsigned long long>(
                    playback_.framesBehindLive()
                ),
                frame->meta().width,
                frame->meta().height
            );
        }
        else
        {
            std::snprintf(
                titleBuf,
                sizeof(titleBuf),
                "Scrcpy Camera  [%s]  (warte auf Frames...)",
                modeStr
            );
        }


        // -------------------------------------------------
        // Analyse-Overlay-Status (Werkzeug + Zeitmessung)
        // -------------------------------------------------

        const char* toolStr;
        char toolBuf[32];

        switch (analysisTool_.mode())
        {
            case analysis::ToolMode::DrawingLine:
                toolStr = "Linie";
                break;

            case analysis::ToolMode::MeasuringAngle:
                toolStr = "Winkel";
                break;

            case analysis::ToolMode::Selecting:
                std::snprintf(
                    toolBuf,
                    sizeof(toolBuf),
                    "Auswahl (%zu)",
                    analysisTool_.selection().selectionCount()
                );
                toolStr = toolBuf;
                break;

            case analysis::ToolMode::DrawingHorizontalGridline:
                toolStr = "Horiz. Gridline";
                break;

            case analysis::ToolMode::DrawingVerticalGridline:
                toolStr = "Vert. Gridline";
                break;

            default:
                toolStr = "Punkt";
                break;
        }

        // Persistenz-Modus fuer NEU erstellte Objekte (P zum Umschalten).
        // Bereits vorhandene Objekte behalten ihren Modus unveraendert -
        // diese Anzeige betrifft nur, was ab jetzt neu erstellt wird.
        const char* persistStr =
            analysisTool_.persistenceMode() ==
                analysis::PersistenceMode::Persistent
            ? "PERSISTENT"
            : "FRAME";

        if (analysisTool_.hasPendingTimeStart())
        {
            std::snprintf(
                analysisBuf,
                sizeof(analysisBuf),
                "  |  Analyse: %s [%s]  |  Zeit: Start markiert (O=Ende)",
                toolStr,
                persistStr
            );
        }
        else if (lastTimeMarkId_ != analysis::kInvalidObjectId)
        {
            const analysis::AnalysisTimeMark* mark =
                analysisStore_.findTimeMark(lastTimeMarkId_);

            if (mark)
            {
                double durationSeconds =
                    analysis::computeTimeMarkDurationSeconds(
                        *mark,
                        timestampProvider_
                    );

                std::int64_t frameSpan =
                    analysis::timeMarkFrameSpan(*mark);

                std::snprintf(
                    analysisBuf,
                    sizeof(analysisBuf),
                    "  |  Analyse: %s [%s]  |  Zeit: %lld Frames = %.3f s",
                    toolStr,
                    persistStr,
                    static_cast<long long>(frameSpan),
                    durationSeconds
                );
            }
            else
            {
                std::snprintf(
                    analysisBuf,
                    sizeof(analysisBuf),
                    "  |  Analyse: %s [%s]  |  Zeit: I=Start O=Ende",
                    toolStr,
                    persistStr
                );
            }
        }
        else
        {
            std::snprintf(
                analysisBuf,
                sizeof(analysisBuf),
                "  |  Analyse: %s [%s]  |  Zeit: I=Start O=Ende",
                toolStr,
                persistStr
            );
        }

        std::strncat(
            titleBuf,
            analysisBuf,
            sizeof(titleBuf) - std::strlen(titleBuf) - 1
        );


        std::wstring wtitle(
            titleBuf,
            titleBuf +
                std::strlen(titleBuf)
        );

        SetWindowTextW(
            hwnd,
            wtitle.c_str()
        );
    }


    // =========================================================
    // Frame zeichnen
    // =========================================================

    if (frame &&
        destW > 0 &&
        destH > 0)
    {
        const auto& meta =
            frame->meta();


        const auto* ptr =
            frame->data().data();


        // -----------------------------------------------------
        // Seitenverhaeltnis beibehalten
        // -----------------------------------------------------

        const double srcAspect =
            static_cast<double>(meta.width) /
            static_cast<double>(
                meta.height > 0
                    ? meta.height
                    : 1
            );


        const double dstAspect =
            static_cast<double>(destW) /
            static_cast<double>(destH);


        int drawW = destW;
        int drawH = destH;

        int offX = 0;
        int offY = 0;


        if (dstAspect > srcAspect)
        {
            drawH = destH;

            drawW =
                static_cast<int>(
                    destH *
                    srcAspect +
                    0.5
                );

            if (drawW < 1)
                drawW = 1;

            offX =
                (destW - drawW) / 2;
        }
        else
        {
            drawW = destW;

            drawH =
                static_cast<int>(
                    destW /
                    srcAspect +
                    0.5
                );

            if (drawH < 1)
                drawH = 1;

            offY =
                (destH - drawH) / 2;
        }


        // -----------------------------------------------------
        // Hintergrund
        // -----------------------------------------------------

        FillRect(
            drawDc,
            &client,
            static_cast<HBRUSH>(
                GetStockObject(
                    BLACK_BRUSH
                )
            )
        );


        SetStretchBltMode(
            drawDc,
            HALFTONE
        );

        SetBrushOrgEx(
            drawDc,
            0,
            0,
            nullptr
        );


        // -----------------------------------------------------
        // Debug-Ausgabe
        // -----------------------------------------------------

        static int counter = 0;

        if (++counter % 60 == 0)
        {
            size_t middle =
                (
                    static_cast<size_t>(
                        meta.height / 2
                    ) *
                    meta.width +
                    (meta.width / 2)
                ) * 3;


            std::cout
                << "Viewer Frame "
                << meta.sequence
                << " "
                << meta.width
                << "x"
                << meta.height
                << " oben=("
                << static_cast<int>(ptr[0])
                << ","
                << static_cast<int>(ptr[1])
                << ","
                << static_cast<int>(ptr[2])
                << ") Mitte=("
                << static_cast<int>(ptr[middle])
                << ","
                << static_cast<int>(ptr[middle + 1])
                << ","
                << static_cast<int>(ptr[middle + 2])
                << ")"
                << std::endl;
        }


        // -----------------------------------------------------
        // DIB
        // -----------------------------------------------------

        BITMAPINFO bmi{};

        bmi.bmiHeader.biSize =
            sizeof(BITMAPINFOHEADER);

        bmi.bmiHeader.biWidth =
            meta.width;

        bmi.bmiHeader.biHeight =
            -meta.height;

        bmi.bmiHeader.biPlanes =
            1;

        bmi.bmiHeader.biBitCount =
            24;

        bmi.bmiHeader.biCompression =
            BI_RGB;


        // -----------------------------------------------------
        // DWORD-aligned stride
        // -----------------------------------------------------

        const int packedStride =
            meta.width * 3;

        const int dibStride =
            (packedStride + 3) & ~3;


        const uint8_t* blitPtr =
            ptr;

        std::vector<uint8_t> packed;


        if (meta.stride !=
            static_cast<size_t>(dibStride))
        {
            packed.resize(
                static_cast<size_t>(
                    dibStride
                ) *
                meta.height,
                0
            );


            for (int y = 0;
                 y < meta.height;
                 ++y)
            {
                const size_t srcOff =
                    static_cast<size_t>(y) *
                    (
                        meta.stride > 0
                        ? meta.stride
                        : static_cast<size_t>(
                            packedStride
                        )
                    );


                const size_t dstOff =
                    static_cast<size_t>(y) *
                    dibStride;


                std::memcpy(
                    packed.data() + dstOff,
                    ptr + srcOff,
                    static_cast<size_t>(
                        packedStride
                    )
                );
            }


            blitPtr =
                packed.data();
        }


        // -----------------------------------------------------
        // Bild ins Fenster
        // -----------------------------------------------------

        int result =
            StretchDIBits(
                drawDc,
                offX,
                offY,
                drawW,
                drawH,
                0,
                0,
                meta.width,
                meta.height,
                blitPtr,
                &bmi,
                DIB_RGB_COLORS,
                SRCCOPY
            );


        if (result == GDI_ERROR)
        {
            std::cout
                << "StretchDIBits Fehler: "
                << GetLastError()
                << std::endl;
        }


        // -----------------------------------------------------
        // Analyse-Overlay
        // -----------------------------------------------------
        //
        // Zusaetzliche GDI-Zeichenoperationen ueber das bereits gezeichnete
        // Bild - das VideoFrame-Datenobjekt selbst (ptr/blitPtr) wird dabei
        // nicht angefasst. lastFrameViewport_ wird hier aktualisiert, damit
        // WM_LBUTTONDOWN/WM_MOUSEMOVE dieselbe Fenster<->Frame-Umrechnung
        // verwenden wie das zuletzt gezeichnete Bild (inkl. Letterboxing-
        // Versatz offX/offY).

        lastFrameViewport_.windowLeft = offX;
        lastFrameViewport_.windowTop = offY;
        lastFrameViewport_.windowWidth = drawW;
        lastFrameViewport_.windowHeight = drawH;
        lastFrameViewport_.frameWidth = meta.width;
        lastFrameViewport_.frameHeight = meta.height;

        analysisTool_.setCurrentSequence(meta.sequence);

        analysis::AnalysisRenderer::draw(
            drawDc,
            analysisStore_,
            meta.sequence,
            lastFrameViewport_,
            analysisTool_.selection(),
            analysisTool_.gridlinePreview()
        );
    }
    else
    {
        // Kein Frame vorhanden - Viewport als ungueltig markieren, damit
        // WM_LBUTTONDOWN/WM_MOUSEMOVE Klicks in der Zwischenzeit ignorieren
        // statt mit einer veralteten Umrechnung zu arbeiten.
        lastFrameViewport_.frameWidth = 0;
        lastFrameViewport_.frameHeight = 0;

        FillRect(
            drawDc,
            &client,
            static_cast<HBRUSH>(
                GetStockObject(
                    BLACK_BRUSH
                )
            )
        );
    }


    // =========================================================
    // Double Buffer auf den Bildschirm kopieren
    // =========================================================

    if (drawDc != hdc)
    {
        BitBlt(
            hdc,
            0,
            0,
            destW,
            destH,
            drawDc,
            0,
            0,
            SRCCOPY
        );
    }


    EndPaint(
        hwnd,
        &ps
    );
}

} // namespace rbe

#endif // _WIN32