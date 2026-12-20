#ifdef _WIN32

#include "VideoViewer.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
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

            // Treibt die Echtzeit-Wiedergabe (Pfeiltasten hoch/runter) an -
            // kein Effekt, falls gerade keine Echtzeit-Wiedergabe laeuft.
            playback_.advancePlayback();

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
                // (identisch zum "Live/Freeze"-Button der Bedienleiste)
                // =================================================

                case VK_SPACE:

                    onToolbarButtonPressed(
                        ToolbarButton::LiveFreezeToggle
                    );

                    return 0;


                // =================================================
                // LINKS / RECHTS: Einzelbild
                // SHIFT = 15 Frames
                // CTRL+SHIFT = Anfang/Ende des Puffers (identisch zu den
                // entsprechenden Bedienleiste-Buttons)
                // =================================================

                case VK_LEFT:
                {
                    bool shiftHeld = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                    bool ctrlHeld = (GetKeyState(VK_CONTROL) & 0x8000) != 0;

                    if (ctrlHeld && shiftHeld)
                    {
                        onToolbarButtonPressed(
                            ToolbarButton::JumpToStart
                        );
                    }
                    else if (shiftHeld)
                    {
                        playback_.step(-15);
                    }
                    else
                    {
                        playback_.step(-1);
                    }

                    return 0;
                }


                case VK_RIGHT:
                {
                    bool shiftHeld = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                    bool ctrlHeld = (GetKeyState(VK_CONTROL) & 0x8000) != 0;

                    if (ctrlHeld && shiftHeld)
                    {
                        onToolbarButtonPressed(
                            ToolbarButton::JumpToEnd
                        );
                    }
                    else if (shiftHeld)
                    {
                        playback_.step(15);
                    }
                    else
                    {
                        playback_.step(1);
                    }

                    return 0;
                }


                // =================================================
                // HOCH / RUNTER: Echtzeit-Wiedergabe vorwaerts/rueckwaerts
                // ab der aktuellen Position (identisch zu den
                // entsprechenden Bedienleiste-Buttons). Stoppt
                // automatisch am jeweiligen Pufferende, kehrt NICHT zu
                // Live zurueck - derselbe Wurf kann danach erneut mit
                // HOCH abgespielt werden.
                // =================================================

                case VK_UP:

                    onToolbarButtonPressed(
                        ToolbarButton::PlayForward
                    );

                    return 0;


                case VK_DOWN:

                    onToolbarButtonPressed(
                        ToolbarButton::PlayBackward
                    );

                    return 0;


                // =================================================
                // L: Analyse-Werkzeug wechseln, in derselben Reihenfolge
                // wie die Buttons der Analyse-Leiste (Navigation -> Punkt
                // -> Linie -> Winkel -> Auswahl -> Horizontale Linie ->
                // Vertikale Linie -> Navigation ...).
                // =================================================

                case 'L':
                {
                    size_t current = 0;

                    for (size_t i = 0; i < kAnalysisToolCount; ++i)
                    {
                        if (kAnalysisToolOrder[i] == analysisTool_.mode())
                        {
                            current = i;
                            break;
                        }
                    }

                    selectAnalysisTool(
                        kAnalysisToolOrder[(current + 1) % kAnalysisToolCount]
                    );

                    InvalidateRect(
                        hwnd,
                        nullptr,
                        FALSE
                    );

                    return 0;
                }


                // =================================================
                // P: Persistenz-Modus fuer NEU erstellte Objekte
                // umschalten (Frame -> Persistent -> BufferWide -> ...).
                // Aendert NICHT bereits vorhandene Objekte - nur was ab
                // jetzt neu erstellt wird. Gilt NICHT fuer Gridlines
                // (die sind strukturell immer zeitunabhaengig sichtbar).
                // =================================================

                case 'P':
                {
                    analysis::PersistenceMode next;

                    switch (analysisTool_.persistenceMode())
                    {
                        case analysis::PersistenceMode::Frame:
                            next = analysis::PersistenceMode::Persistent;
                            break;

                        case analysis::PersistenceMode::Persistent:
                            next = analysis::PersistenceMode::BufferWide;
                            break;

                        default:
                            next = analysis::PersistenceMode::Frame;
                            break;
                    }

                    analysisTool_.setPersistenceMode(next);

                    InvalidateRect(
                        hwnd,
                        nullptr,
                        FALSE
                    );

                    return 0;
                }


                // =================================================
                // E: ausgewaehlten Winkel editieren (Before/After) -
                // siehe AnalysisTool::beginEditSelectedAngle(). Wirkt nur,
                // wenn genau ein Winkel aktuell ausgewaehlt ist.
                // =================================================

                case 'E':

                    if (analysisTool_.beginEditSelectedAngle())
                    {
                        InvalidateRect(
                            hwnd,
                            nullptr,
                            FALSE
                        );
                    }

                    return 0;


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
        {
            int mouseX = GET_X_LPARAM(lParam);
            int mouseY = GET_Y_LPARAM(lParam);

            // Bar-Header (Auf-/Zuklappen von Analyse/Playback/Status)
            // haben Vorrang vor allem anderen - inkl. Bedienleiste,
            // Timeline und Analyse-Overlay.
            if (handleBarHeaderClick(mouseX, mouseY))
            {
                InvalidateRect(
                    hwnd,
                    nullptr,
                    FALSE
                );

                return 0;
            }

            // Analyse-Leiste (Werkzeug-Buttons, Persistenz-Auswahl).
            if (handleAnalysisBarClick(hwnd, mouseX, mouseY))
            {
                InvalidateRect(
                    hwnd,
                    nullptr,
                    FALSE
                );

                return 0;
            }

            // Bedienleiste hat ebenfalls Vorrang vor dem Analyse-Overlay
            // (analog zur Timeline). Prueft alle Button-Rechtecke und
            // loest bei Treffer die zugehoerige Aktion aus.
            if (handleToolbarClick(mouseX, mouseY))
            {
                InvalidateRect(
                    hwnd,
                    nullptr,
                    FALSE
                );

                return 0;
            }

            // Timeline hat Vorrang vor dem Analyse-Overlay: liegt der
            // Klick innerhalb des zuletzt gezeichneten Timeline-
            // Rechtecks, wird gescrubbt statt ein Analyse-Objekt
            // gesetzt/verschoben.
            if (lastTimelineRect_.right > lastTimelineRect_.left &&
                mouseY >= lastTimelineRect_.top &&
                mouseY < lastTimelineRect_.bottom)
            {
                scrubbingTimeline_ = true;
                scrubTimelineToX(mouseX);

                InvalidateRect(
                    hwnd,
                    nullptr,
                    FALSE
                );

                return 0;
            }

            if (lastFrameViewport_.frameWidth > 0 &&
                lastFrameViewport_.frameHeight > 0)
            {
                analysisTool_.setCurrentSequence(
                    playback_.currentSequence()
                );

                bool shiftHeld = (wParam & MK_SHIFT) != 0;
                bool ctrlHeld = (wParam & MK_CONTROL) != 0;

                analysisTool_.onMouseDown(
                    static_cast<double>(mouseX),
                    static_cast<double>(mouseY),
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
        }


        case WM_MOUSEMOVE:

            if (scrubbingTimeline_)
            {
                if ((wParam & MK_LBUTTON) != 0)
                {
                    scrubTimelineToX(GET_X_LPARAM(lParam));

                    InvalidateRect(
                        hwnd,
                        nullptr,
                        FALSE
                    );
                }
                else
                {
                    // Maustaste wurde ausserhalb des Fensters losgelassen
                    // (kein WM_LBUTTONUP angekommen) - Scrubbing sicher
                    // beenden statt haengen zu bleiben.
                    scrubbingTimeline_ = false;
                }

                return 0;
            }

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

            if (scrubbingTimeline_)
            {
                scrubbingTimeline_ = false;
                return 0;
            }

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

    int fullDestH =
        client.bottom -
        client.top;


    // ---------------------------------------------------------
    // Phase 2 Layout-Prototyp: drei einklappbare Leisten unterhalb des
    // Videos (Analyse / Playback / Status). Jede Leiste besteht aus einem
    // immer sichtbaren Header (kBarHeaderHeight) plus optionalem Inhalt,
    // der nur bei aufgeklappter Leiste mitgerechnet wird. Die
    // Playback-Leiste enthaelt dabei unveraendert die bestehende
    // Timeline (kTimelineHeight) + Bedienleiste (kToolbarHeight) - siehe
    // Zeichnen der Leisten weiter unten in dieser Funktion.
    // ---------------------------------------------------------

    int analysisWantedH =
        kBarHeaderHeight +
        (analysisBarExpanded_ ? kAnalysisContentHeight : 0);

    int playbackWantedH =
        kBarHeaderHeight +
        (playbackBarExpanded_ ? (kTimelineHeight + kToolbarHeight) : 0);

    int statusWantedH =
        kBarHeaderHeight +
        (statusBarExpanded_ ? kStatusContentHeight : 0);

    // Bei sehr kleinen Fenstern werden die Leisten - analog zum bisherigen
    // Timeline/Toolbar-Clamping - der Reihe nach (Analyse zuerst) auf den
    // verfuegbaren Platz begrenzt, damit die Videoflaeche nie negativ
    // wird.
    int remaining = fullDestH;

    int analysisBarH =
        std::min(analysisWantedH, remaining);
    remaining -= analysisBarH;

    int playbackBarH =
        std::min(playbackWantedH, std::max(0, remaining));
    remaining -= playbackBarH;

    int statusBarH =
        std::min(statusWantedH, std::max(0, remaining));
    remaining -= statusBarH;

    int destH =
        std::max(0, remaining);


    ensureBackBuffer(
        hdc,
        destW,
        fullDestH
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

            case analysis::ToolMode::None:
                toolStr = "Navigation";
                break;

            default:
                toolStr = "Punkt";
                break;
        }

        // Persistenz-Modus fuer NEU erstellte Objekte (P zum Umschalten).
        // Bereits vorhandene Objekte behalten ihren Modus unveraendert -
        // diese Anzeige betrifft nur, was ab jetzt neu erstellt wird.
        const char* persistStr;

        switch (analysisTool_.persistenceMode())
        {
            case analysis::PersistenceMode::Persistent:
                persistStr = "PERSISTENT";
                break;

            case analysis::PersistenceMode::BufferWide:
                persistStr = "BUFFER-WIDE";
                break;

            default:
                persistStr = "FRAME";
                break;
        }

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

std::cout
    << "GDI: "
    << meta.width << "x" << meta.height
    << " stride=" << meta.stride
    << std::endl;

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
    // Analyse-/Playback-/Status-Leisten (Phase 2 Layout-Prototyp)
    // =========================================================
    //
    // Werden unabhaengig davon gezeichnet, ob gerade ein Frame vorhanden
    // ist (wie zuvor bei Timeline/Toolbar), damit die Leisten auch
    // waehrend "warte auf Frames..." sichtbar/bedienbar bleiben.

    int barY = destH;

    // --- Analyse -------------------------------------------------

    if (analysisBarH > 0)
    {
        RECT headerRect{
            0,
            barY,
            destW,
            barY + std::min(kBarHeaderHeight, analysisBarH)
        };

        drawBarHeader(
            drawDc,
            headerRect,
            ViewerBar::Analysis,
            "ANALYSE",
            analysisBarExpanded_
        );

        int contentH =
            analysisBarH - (headerRect.bottom - headerRect.top);

        if (contentH > 0)
        {
            RECT contentRect{
                0,
                headerRect.bottom,
                destW,
                headerRect.bottom + contentH
            };

            drawAnalysisBar(
                drawDc,
                contentRect
            );
        }
        else
        {
            lastAnalysisContentRect_ = RECT{0, 0, 0, 0};
        }
    }
    else
    {
        lastAnalysisHeaderRect_ = RECT{0, 0, 0, 0};
        lastAnalysisContentRect_ = RECT{0, 0, 0, 0};
    }

    barY += analysisBarH;


    // --- Playback --------------------------------------------------
    //
    // Inhalt ist unveraendert die bestehende Timeline + Bedienleiste
    // (drawTimeline()/drawToolbar()) - hier nur neu positioniert
    // innerhalb der Playback-Leiste statt fest am unteren Fensterrand.

    if (playbackBarH > 0)
    {
        RECT headerRect{
            0,
            barY,
            destW,
            barY + std::min(kBarHeaderHeight, playbackBarH)
        };

        drawBarHeader(
            drawDc,
            headerRect,
            ViewerBar::Playback,
            "PLAYBACK",
            playbackBarExpanded_
        );

        int contentH =
            playbackBarH - (headerRect.bottom - headerRect.top);

        if (contentH > 0)
        {
            int timelineH =
                std::min(kTimelineHeight, contentH);

            int toolbarH =
                std::min(
                    kToolbarHeight,
                    std::max(0, contentH - timelineH)
                );

            if (timelineH > 0)
            {
                RECT timelineRect{
                    0,
                    headerRect.bottom,
                    destW,
                    headerRect.bottom + timelineH
                };

                lastTimelineRect_ = timelineRect;

                drawTimeline(
                    drawDc,
                    timelineRect
                );
            }
            else
            {
                lastTimelineRect_ = RECT{0, 0, 0, 0};
            }

            if (toolbarH > 0)
            {
                RECT toolbarRect{
                    0,
                    headerRect.bottom + timelineH,
                    destW,
                    headerRect.bottom + timelineH + toolbarH
                };

                drawToolbar(
                    drawDc,
                    toolbarRect
                );
            }
            else
            {
                for (auto& rect : lastButtonRects_)
                {
                    rect = RECT{0, 0, 0, 0};
                }
            }
        }
        else
        {
            lastTimelineRect_ = RECT{0, 0, 0, 0};

            for (auto& rect : lastButtonRects_)
            {
                rect = RECT{0, 0, 0, 0};
            }
        }
    }
    else
    {
        lastPlaybackHeaderRect_ = RECT{0, 0, 0, 0};
        lastTimelineRect_ = RECT{0, 0, 0, 0};

        for (auto& rect : lastButtonRects_)
        {
            rect = RECT{0, 0, 0, 0};
        }
    }

    barY += playbackBarH;


    // --- Status ------------------------------------------------------

    if (statusBarH > 0)
    {
        RECT headerRect{
            0,
            barY,
            destW,
            barY + std::min(kBarHeaderHeight, statusBarH)
        };

        drawBarHeader(
            drawDc,
            headerRect,
            ViewerBar::Status,
            "STATUS",
            statusBarExpanded_
        );

        int contentH =
            statusBarH - (headerRect.bottom - headerRect.top);

        if (contentH > 0)
        {
            RECT contentRect{
                0,
                headerRect.bottom,
                destW,
                headerRect.bottom + contentH
            };

            drawPlaceholderContent(
                drawDc,
                contentRect,
                "Statusanzeige (Platzhalter - folgt in Phase 2)"
            );
        }
    }
    else
    {
        lastStatusHeaderRect_ = RECT{0, 0, 0, 0};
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
            fullDestH,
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


void VideoViewer::drawBarHeader(
    HDC dc,
    const RECT& rect,
    ViewerBar bar,
    const char* label,
    bool expanded)
{
    // Etwas heller als der Timeline-/Toolbar-/Platzhalter-Hintergrund,
    // damit der Header optisch als eigenstaendiger Klick-Bereich erkennbar
    // bleibt.
    HBRUSH backgroundBrush =
        CreateSolidBrush(RGB(45, 45, 45));

    FillRect(
        dc,
        &rect,
        backgroundBrush
    );

    DeleteObject(backgroundBrush);


    HFONT font =
        static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));

    HGDIOBJ oldFont =
        SelectObject(dc, font);

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(220, 220, 220));

    const int margin = 8;

    RECT labelRect = rect;
    labelRect.left += margin;

    std::wstring wlabel(
        label,
        label + std::strlen(label)
    );

    DrawTextW(
        dc,
        wlabel.c_str(),
        -1,
        &labelRect,
        DT_LEFT | DT_VCENTER | DT_SINGLELINE
    );

    // Auf-/Zuklapp-Pfeil rechtsbuendig im selben Header-Rechteck.
    RECT indicatorRect = rect;
    indicatorRect.right -= margin;

    const wchar_t* indicator =
        expanded
        ? L"\u25B2" // ▲
        : L"\u25BC"; // ▼

    DrawTextW(
        dc,
        indicator,
        -1,
        &indicatorRect,
        DT_RIGHT | DT_VCENTER | DT_SINGLELINE
    );

    SelectObject(dc, oldFont);


    // Rechteck fuer den nachfolgenden Klick-Hit-Test merken
    // (siehe handleBarHeaderClick()).
    RECT* target = nullptr;

    switch (bar)
    {
        case ViewerBar::Analysis:
            target = &lastAnalysisHeaderRect_;
            break;

        case ViewerBar::Playback:
            target = &lastPlaybackHeaderRect_;
            break;

        case ViewerBar::Status:
            target = &lastStatusHeaderRect_;
            break;
    }

    if (target)
        *target = rect;
}


void VideoViewer::drawPlaceholderContent(
    HDC dc,
    const RECT& rect,
    const char* label)
{
    // Bewusst nur Text, keinerlei Interaktion - dient ausschliesslich
    // dazu, den Layout-Prototypen (Groesse/Auf-Zuklappen der Leisten)
    // sichtbar zu machen. Echte Inhalte (Analyse-Werkzeugleiste,
    // Statusanzeige) folgen in einem spaeteren Schritt.
    HBRUSH backgroundBrush =
        CreateSolidBrush(RGB(32, 32, 32));

    FillRect(
        dc,
        &rect,
        backgroundBrush
    );

    DeleteObject(backgroundBrush);


    HFONT font =
        static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));

    HGDIOBJ oldFont =
        SelectObject(dc, font);

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(150, 150, 150));

    const int margin = 8;

    RECT textRect = rect;
    textRect.left += margin;

    std::wstring wlabel(
        label,
        label + std::strlen(label)
    );

    DrawTextW(
        dc,
        wlabel.c_str(),
        -1,
        &textRect,
        DT_LEFT | DT_VCENTER | DT_SINGLELINE
    );

    SelectObject(dc, oldFont);
}


bool VideoViewer::handleBarHeaderClick(
    int x,
    int y)
{
    auto hit = [x, y](const RECT& r)
    {
        return r.right > r.left &&
            x >= r.left && x < r.right &&
            y >= r.top && y < r.bottom;
    };

    if (hit(lastAnalysisHeaderRect_))
    {
        analysisBarExpanded_ = !analysisBarExpanded_;
        return true;
    }

    if (hit(lastPlaybackHeaderRect_))
    {
        playbackBarExpanded_ = !playbackBarExpanded_;
        return true;
    }

    if (hit(lastStatusHeaderRect_))
    {
        statusBarExpanded_ = !statusBarExpanded_;
        return true;
    }

    return false;
}


namespace {

const wchar_t* analysisToolLabel(analysis::ToolMode mode)
{
    switch (mode)
    {
        case analysis::ToolMode::None:
            return L"Navigation";

        case analysis::ToolMode::PlacingPoint:
            return L"Punkt";

        case analysis::ToolMode::DrawingLine:
            return L"Linie";

        case analysis::ToolMode::MeasuringAngle:
            return L"Winkel";

        case analysis::ToolMode::Selecting:
            return L"Auswahl";

        case analysis::ToolMode::DrawingHorizontalGridline:
            return L"Horiz. Linie";

        case analysis::ToolMode::DrawingVerticalGridline:
            return L"Vert. Linie";
    }

    return L"";
}


const wchar_t* persistenceLabel(analysis::PersistenceMode mode)
{
    switch (mode)
    {
        case analysis::PersistenceMode::Frame:
            return L"Frame";

        case analysis::PersistenceMode::Persistent:
            return L"Persistent";

        case analysis::PersistenceMode::BufferWide:
            return L"BufferWide";
    }

    return L"";
}


bool rectContains(const RECT& r, int x, int y)
{
    return r.right > r.left &&
        x >= r.left && x < r.right &&
        y >= r.top && y < r.bottom;
}


void fillRectColor(HDC dc, const RECT& rect, COLORREF color)
{
    HBRUSH brush = CreateSolidBrush(color);
    FillRect(dc, &rect, brush);
    DeleteObject(brush);
}

} // namespace


void VideoViewer::drawAnalysisBar(
    HDC dc,
    const RECT& rect)
{
    lastAnalysisContentRect_ = rect;

    for (auto& r : lastAnalysisToolRects_)
    {
        r = RECT{0, 0, 0, 0};
    }

    lastPersistenceRect_ = RECT{0, 0, 0, 0};

    // Gleicher Hintergrund wie die uebrigen Leisten-Inhalte.
    fillRectColor(dc, rect, RGB(32, 32, 32));

    const int margin = 4;
    const int gap = 4;
    // Zusaetzlicher Abstand zwischen "Navigation" (kein Analysewerkzeug)
    // und den eigentlichen Werkzeugen, damit NONE optisch abgesetzt ist.
    const int navGap = 12;
    const int persistenceWidth = 160;
    const int maxToolWidth = 90;

    const int top = rect.top + 3;
    const int bottom = rect.bottom - 3;

    if (bottom <= top)
        return;

    const int totalWidth = rect.right - rect.left;

    // Persistenz-Auswahl rechtsbuendig - wird bei sehr schmalen Fenstern
    // weggelassen, damit die Werkzeug-Buttons Vorrang haben.
    bool showPersistence =
        totalWidth >= persistenceWidth + 2 * margin + 7 * 40;

    int toolsRight =
        rect.right - margin -
        (showPersistence ? persistenceWidth + 2 * gap : 0);

    int availableForTools =
        toolsRight - (rect.left + margin) -
        static_cast<int>(kAnalysisToolCount - 1) * gap -
        (navGap - gap);

    if (availableForTools <= 0)
        return;

    int toolWidth =
        std::min(
            maxToolWidth,
            availableForTools / static_cast<int>(kAnalysisToolCount)
        );

    HFONT font =
        static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));

    HGDIOBJ oldFont =
        SelectObject(dc, font);

    SetBkMode(dc, TRANSPARENT);

    int x = rect.left + margin;

    for (size_t i = 0; i < kAnalysisToolCount; ++i)
    {
        analysis::ToolMode mode = kAnalysisToolOrder[i];
        bool active = (analysisTool_.mode() == mode);

        RECT buttonRect{x, top, x + toolWidth, bottom};
        lastAnalysisToolRects_[i] = buttonRect;

        // Aktives Werkzeug: kraeftige Akzentfarbe + weisse Schrift, damit
        // es "immer eindeutig markiert" ist (Roadmap Abschnitt 2).
        fillRectColor(
            dc,
            buttonRect,
            active ? RGB(0, 120, 215) : RGB(55, 55, 55)
        );

        SetTextColor(
            dc,
            active ? RGB(255, 255, 255) : RGB(210, 210, 210)
        );

        RECT textRect = buttonRect;

        DrawTextW(
            dc,
            analysisToolLabel(mode),
            -1,
            &textRect,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS
        );

        x += toolWidth + (i == 0 ? navGap : gap);
    }

    if (showPersistence)
    {
        RECT persistRect{
            rect.right - margin - persistenceWidth,
            top,
            rect.right - margin,
            bottom
        };

        lastPersistenceRect_ = persistRect;

        fillRectColor(dc, persistRect, RGB(55, 55, 55));

        wchar_t buf[64];

        std::swprintf(
            buf,
            sizeof(buf) / sizeof(buf[0]),
            L"Persistenz: %ls  \u25BC",
            persistenceLabel(analysisTool_.persistenceMode())
        );

        SetTextColor(dc, RGB(230, 230, 230));

        RECT textRect = persistRect;

        DrawTextW(
            dc,
            buf,
            -1,
            &textRect,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS
        );
    }

    SelectObject(dc, oldFont);
}


bool VideoViewer::handleAnalysisBarClick(
    HWND hwnd,
    int x,
    int y)
{
    if (!rectContains(lastAnalysisContentRect_, x, y))
        return false;

    for (size_t i = 0; i < kAnalysisToolCount; ++i)
    {
        if (rectContains(lastAnalysisToolRects_[i], x, y))
        {
            selectAnalysisTool(kAnalysisToolOrder[i]);
            return true;
        }
    }

    if (rectContains(lastPersistenceRect_, x, y))
    {
        showPersistenceMenu(hwnd);
        return true;
    }

    // Klick in die Leiste, aber neben die Buttons: verschlucken.
    return true;
}


void VideoViewer::selectAnalysisTool(
    analysis::ToolMode mode)
{
    // setMode() verwirft eine unfertige Aktion (Linien-Start, Winkel-
    // Stufe, Gridline-Drag) - unveraendert wie beim bisherigen L-Hotkey.
    analysisTool_.setMode(mode);
}


void VideoViewer::showPersistenceMenu(
    HWND hwnd)
{
    enum : UINT {
        kCmdFrame = 1,
        kCmdPersistent,
        kCmdBufferWide
    };

    HMENU menu = CreatePopupMenu();

    if (!menu)
        return;

    analysis::PersistenceMode current =
        analysisTool_.persistenceMode();

    auto addItem = [&](UINT id, analysis::PersistenceMode mode)
    {
        AppendMenuW(
            menu,
            MF_STRING | (current == mode ? MF_CHECKED : MF_UNCHECKED),
            id,
            persistenceLabel(mode)
        );
    };

    addItem(kCmdFrame, analysis::PersistenceMode::Frame);
    addItem(kCmdPersistent, analysis::PersistenceMode::Persistent);
    addItem(kCmdBufferWide, analysis::PersistenceMode::BufferWide);

    POINT pt{
        lastPersistenceRect_.left,
        lastPersistenceRect_.bottom
    };

    ClientToScreen(hwnd, &pt);

    UINT cmd = static_cast<UINT>(
        TrackPopupMenu(
            menu,
            TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN | TPM_LEFTBUTTON,
            pt.x,
            pt.y,
            0,
            hwnd,
            nullptr
        )
    );

    DestroyMenu(menu);

    switch (cmd)
    {
        case kCmdFrame:
            analysisTool_.setPersistenceMode(analysis::PersistenceMode::Frame);
            break;

        case kCmdPersistent:
            analysisTool_.setPersistenceMode(analysis::PersistenceMode::Persistent);
            break;

        case kCmdBufferWide:
            analysisTool_.setPersistenceMode(analysis::PersistenceMode::BufferWide);
            break;

        default:
            break; // Menue ohne Auswahl geschlossen
    }
}


void VideoViewer::drawTimeline(
    HDC dc,
    const RECT& timelineRect)
{
    // Hintergrund der Leiste - dunkles Grau, deutlich vom schwarzen
    // Videohintergrund unterscheidbar.
    HBRUSH backgroundBrush =
        CreateSolidBrush(RGB(32, 32, 32));

    FillRect(
        dc,
        &timelineRect,
        backgroundBrush
    );

    DeleteObject(backgroundBrush);


    const int margin = 8;

    int trackLeft = timelineRect.left + margin;
    int trackRight = timelineRect.right - margin;
    int trackY = (timelineRect.top + timelineRect.bottom) / 2;

    if (trackRight <= trackLeft)
        return;


    // Track: durchgehender Strich vom aeltesten bis zum neuesten
    // verfuegbaren Frame. Bewusst KEINE Marker hier - Marker gehoeren
    // ausschliesslich zum spaeteren MPV-Analyseplayer.
    HPEN trackPen =
        CreatePen(PS_SOLID, 2, RGB(90, 90, 90));

    HGDIOBJ oldPen =
        SelectObject(dc, trackPen);

    MoveToEx(dc, trackLeft, trackY, nullptr);
    LineTo(dc, trackRight, trackY);

    SelectObject(dc, oldPen);
    DeleteObject(trackPen);


    // Positionsmarker.
    double fraction = playback_.positionFraction();

    if (fraction < 0.0) fraction = 0.0;
    if (fraction > 1.0) fraction = 1.0;

    int markerX =
        trackLeft +
        static_cast<int>(
            fraction *
            static_cast<double>(trackRight - trackLeft) +
            0.5
        );

    const int markerRadius = 5;

    HBRUSH markerBrush =
        CreateSolidBrush(RGB(230, 230, 230));

    HGDIOBJ oldBrush =
        SelectObject(dc, markerBrush);

    HPEN markerPen =
        CreatePen(PS_SOLID, 1, RGB(230, 230, 230));

    HGDIOBJ oldMarkerPen =
        SelectObject(dc, markerPen);

    Ellipse(
        dc,
        markerX - markerRadius,
        trackY - markerRadius,
        markerX + markerRadius,
        trackY + markerRadius
    );

    SelectObject(dc, oldBrush);
    SelectObject(dc, oldMarkerPen);
    DeleteObject(markerBrush);
    DeleteObject(markerPen);
}


void VideoViewer::scrubTimelineToX(
    int x)
{
    if (lastTimelineRect_.right <= lastTimelineRect_.left)
        return;

    const int margin = 8;

    int trackLeft = lastTimelineRect_.left + margin;
    int trackRight = lastTimelineRect_.right - margin;

    if (trackRight <= trackLeft)
        return;

    double fraction =
        static_cast<double>(x - trackLeft) /
        static_cast<double>(trackRight - trackLeft);

    // seekToFraction() klemmt intern zusaetzlich auf 0.0..1.0 - hier kein
    // eigenes Clamping noetig, ein Klick links/rechts der Leiste soll
    // trotzdem zum jeweiligen Rand scrubben.
    playback_.seekToFraction(fraction);
}


void VideoViewer::drawToolbar(
    HDC dc,
    const RECT& toolbarRect)
{
    // Hintergrund - etwas dunkler als die Timeline darueber, damit die
    // Bedienleiste optisch als eigener Bereich erkennbar bleibt.
    HBRUSH backgroundBrush =
        CreateSolidBrush(RGB(24, 24, 24));

    FillRect(
        dc,
        &toolbarRect,
        backgroundBrush
    );

    DeleteObject(backgroundBrush);


    const size_t buttonCount =
        static_cast<size_t>(ToolbarButton::Count);

    const int margin = 4;
    const int gap = 4;

    const int totalWidth =
        toolbarRect.right - toolbarRect.left;

    const int availableWidth =
        totalWidth -
        2 * margin -
        static_cast<int>(buttonCount - 1) * gap;

    if (availableWidth <= 0)
    {
        for (auto& rect : lastButtonRects_)
        {
            rect = RECT{0, 0, 0, 0};
        }

        return;
    }

    const int buttonWidth =
        availableWidth / static_cast<int>(buttonCount);

    const int top = toolbarRect.top + 3;
    const int bottom = toolbarRect.bottom - 3;

    HFONT font =
        static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));

    HGDIOBJ oldFont =
        SelectObject(dc, font);

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(230, 230, 230));

    int x = toolbarRect.left + margin;

    for (size_t i = 0; i < buttonCount; ++i)
    {
        ToolbarButton button = static_cast<ToolbarButton>(i);

        RECT buttonRect{
            x,
            top,
            x + buttonWidth,
            bottom
        };

        lastButtonRects_[i] = buttonRect;

        HBRUSH buttonBrush =
            CreateSolidBrush(RGB(55, 55, 55));

        FillRect(dc, &buttonRect, buttonBrush);
        DeleteObject(buttonBrush);

        // Label: fuer die meisten Buttons statisch, fuer den
        // Live/Freeze-Toggle abhaengig vom aktuellen Modus (zeigt die
        // Aktion, die ein Klick jetzt ausloesen wuerde - wie bei Space).
        const char* label;

        switch (button)
        {
            case ToolbarButton::JumpToStart:
                label = "|<<";
                break;

            case ToolbarButton::PlayBackward:
                label = "<<";
                break;

            case ToolbarButton::PlayForward:
                label = ">>";
                break;

            case ToolbarButton::FreezeStop:
                label = "Stop";
                break;

            case ToolbarButton::JumpToEnd:
                label = ">>|";
                break;

            case ToolbarButton::LiveFreezeToggle:
                label =
                    playback_.mode() == PlaybackMode::Live
                        ? "Freeze"
                        : "Live";
                break;

            default:
                label = "";
                break;
        }

        std::wstring wlabel(
            label,
            label + std::strlen(label)
        );

        RECT textRect = buttonRect;

        DrawTextW(
            dc,
            wlabel.c_str(),
            -1,
            &textRect,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE
        );

        x += buttonWidth + gap;
    }

    SelectObject(dc, oldFont);
}


bool VideoViewer::handleToolbarClick(
    int x,
    int y)
{
    for (size_t i = 0;
         i < static_cast<size_t>(ToolbarButton::Count);
         ++i)
    {
        const RECT& rect = lastButtonRects_[i];

        if (rect.right <= rect.left)
            continue;

        if (x >= rect.left && x < rect.right &&
            y >= rect.top && y < rect.bottom)
        {
            onToolbarButtonPressed(
                static_cast<ToolbarButton>(i)
            );

            return true;
        }
    }

    return false;
}


void VideoViewer::onToolbarButtonPressed(
    ToolbarButton button)
{
    // Zentrale Dispatch-Stelle - ruft ausschliesslich vorhandene
    // PlaybackController-Funktionen auf (keine neue Playback-Logik).
    // Wird sowohl von der Maus-Bedienleiste als auch von den
    // entsprechenden Hotkeys in handleMessage() aufgerufen, damit beide
    // garantiert identisch reagieren.
    switch (button)
    {
        case ToolbarButton::JumpToStart:

            playback_.seekToSequence(
                playback_.oldestAvailableSequence()
            );

            break;


        case ToolbarButton::PlayBackward:

            playback_.startPlayback(
                PlayDirection::Backward,
                kDefaultPlaybackFps
            );

            break;


        case ToolbarButton::PlayForward:

            playback_.startPlayback(
                PlayDirection::Forward,
                kDefaultPlaybackFps
            );

            break;


        case ToolbarButton::FreezeStop:

            // "Freeze/Stop" bedeutet NICHT zurueck zu Live (siehe
            // Auftrag): war die Wiedergabe live, entspricht das exakt
            // Space aus Live (pause() friert an der aktuellen Live-
            // Position ein). War bereits pausiert bzw. lief gerade eine
            // Echtzeit-Wiedergabe, wird NUR die Wiedergabe gestoppt -
            // pause() wuerde die Position hier faelschlich auf die
            // aktuelle Live-Position springen lassen.
            if (playback_.mode() == PlaybackMode::Live)
            {
                playback_.pause();
            }
            else
            {
                playback_.stopPlayback();
            }

            break;


        case ToolbarButton::JumpToEnd:

            playback_.seekToSequence(
                playback_.latestAvailableSequence()
            );

            break;


        case ToolbarButton::LiveFreezeToggle:

            // Identisch zum bisherigen VK_SPACE-Verhalten.
            if (playback_.mode() == PlaybackMode::Live)
            {
                playback_.pause();
            }
            else
            {
                playback_.returnToLive();
            }

            break;


        default:
            break;
    }
}

} // namespace rbe

#endif // _WIN32