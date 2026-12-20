//
// analysis_testbed.cpp
//
// Phase 0 + Phase 1 Testharness: eigenstaendiges GDI-Fenster, komplett
// unabhaengig von RingBufferEngine/PlaybackController/VideoCaptureSource.
// Laedt ein Test-BMP und erlaubt, per Klick Punkte zu setzen und
// bestehende Punkte zu verschieben (Drag).
//
// Bedienung:
//   Modus "Punkt setzen" (Start):
//     Klick auf freie Flaeche  -> neuer Punkt
//     Klick auf/nah an Punkt   -> Punkt verschieben (Drag), MouseUp beendet
//   Modus "Linie zeichnen":
//     1. Klick -> Startpunkt waehlen (bestehenden Punkt treffen oder neuen anlegen)
//     2. Klick -> Endpunkt waehlen -> Linie wird gezeichnet
//   Modus "Winkel messen":
//     1. Klick -> Punkt A (z.B. Schulter)
//     2. Klick -> Scheitelpunkt (z.B. Ellbogen)
//     3. Klick -> Punkt B (z.B. Hand) -> Winkel mit Bogen wird gezeichnet
//   Modus "Auswahl":
//     Hover -> Objekt (Punkt/Linie/Winkel/Gridline) wird weiss hervorgehoben
//     Klick -> Objekt auswaehlen (gruen), vorherige Auswahl wird ersetzt
//     Shift+Klick -> Auswahl per Toggle hinzufuegen/entfernen (Mehrfachauswahl)
//     Klick auf leere Flaeche -> Auswahl aufheben (ausser mit Shift gehalten)
//     Entf -> alle ausgewaehlten Objekte loeschen (Linie/Winkel: verwaiste
//             Endpunkte werden automatisch mitentfernt, sofern sie nicht
//             noch von einer anderen Linie/einem anderen Winkel gebraucht werden)
//   Modus "Horizontale Gridline":
//     Klick(+Drag) -> horizontale Referenzlinie ueber die gesamte Breite,
//                     Y-Position = Klick-/Loslasspunkt, Vorschau waehrend Drag
//   Modus "Vertikale Gridline":
//     Klick(+Drag) -> vertikale Referenzlinie ueber die gesamte Hoehe,
//                     X-Position = Klick-/Loslasspunkt, Vorschau waehrend Drag
//   Strg+Klick (in JEDEM Modus) -> temporaere Einzelauswahl, ohne den
//                                  aktuellen Werkzeug-Modus zu verlassen
//                                  (Hover-Hervorhebung schon beim reinen
//                                  Halten von Strg, auch ohne Klick)
//   Strg+Shift+Klick -> temporaere Mehrfachauswahl (Toggle), ebenso ohne
//                        Moduswechsel
//   L    -> zwischen den sechs Modi wechseln (Punkt -> Linie -> Winkel ->
//           Auswahl -> Horizontale Gridline -> Vertikale Gridline -> ...)
//   P    -> Persistenz-Modus fuer NEU erstellte Objekte umschalten, dreistufig:
//           FRAME (nur auf Erstellungs-Frame sichtbar) -> PERSISTENT (ab
//           Erstellung auf allen folgenden Frames sichtbar) -> BUFFER-WIDE
//           (auf JEDER aktuell abspielbaren Sequenz sichtbar, auch VOR dem
//           Erstellungsframe) -> zurueck zu FRAME. Aendert NICHT bereits
//           vorhandene Objekte. Gilt NICHT fuer Gridlines - die sind immer
//           zeitunabhaengig sichtbar, unabhaengig von diesem Schalter.
//   E    -> Winkel editieren: bei genau einem ausgewaehlten Winkel (Modus
//           "Auswahl") wird die aktuelle Geometrie als gedimmtes "Before"
//           eingefroren, danach in den Punkt-Modus gewechselt, um die
//           Punkte des Winkels (jetzt "After") frei zu verschieben
//   Pfeil links/rechts -> simuliertes Frame vor/zurueck (simulierte Sequenz,
//                         simulierte Test-FPS von 30 fuer die Zeitmessung)
//   I    -> Zeitmessung: aktuelle Sequenz als Start markieren
//   O    -> Zeitmessung: aktuelle Sequenz als Ende markieren -> Dauer wird angezeigt
//   Esc  -> Programm beenden
//
// Erwartet eine Datei "test.bmp" im selben Ordner wie die exe (24bpp-BMP,
// z.B. mit mspaint erstellt/exportiert).
//
// Baubar mit MinGW z.B.:
//   x86_64-w64-mingw32-g++ -std=c++17 -O2 -municode ^
//     analysis_testbed.cpp AnalysisStore.cpp AnalysisTool.cpp AnalysisRenderer.cpp ^
//     AnalysisTimeMeasurement.cpp ^
//     -lgdi32 -o analysis_testbed.exe
//

#include "AnalysisRenderer.h"
#include "AnalysisStore.h"
#include "AnalysisTimeMeasurement.h"
#include "AnalysisTool.h"
#include "AnalysisViewport.h"
#include "ITimestampProvider.h"

#include <cstdio>
#include <windows.h>
#include <windowsx.h> // fuer GET_X_LPARAM / GET_Y_LPARAM

namespace {

const wchar_t* kWindowClassName = L"AnalysisTestbedWindowClass";
const wchar_t* kBitmapFileName = L"test.bmp";

// Feste Dummy-Sequenznummer, mit der das Testbed startet.
constexpr analysis::SequenceNumber kInitialSequence = 1;

// NUR FUERS TESTBED: simuliert Zeitstempel anhand einer angenommenen
// Test-FPS. Im echten System wird ITimestampProvider von einem Adapter
// implementiert, der die tatsaechlichen Timestamps aus dem
// PlaybackController/RingBufferEngine liefert - siehe ITimestampProvider.h.
class FakeTimestampProvider : public analysis::ITimestampProvider {
public:
    explicit FakeTimestampProvider(double fps) : fps_(fps) {}

    double timestampSeconds(analysis::SequenceNumber sequence) const override {
        return static_cast<double>(sequence) / fps_;
    }

private:
    double fps_;
};

struct AppState {
    HBITMAP bitmap = nullptr;
    int bitmapWidth = 0;
    int bitmapHeight = 0;

    analysis::AnalysisStore store;
    analysis::AnalysisTool tool{store};

    // Simuliert das framegenaue Vor-/Zurueckspringen aus dem echten
    // PlaybackController (dort per Sequenznummer, hier per Pfeiltasten).
    analysis::SequenceNumber simulatedSequence = kInitialSequence;

    FakeTimestampProvider timestampProvider{30.0}; // Test-FPS, s. Kommentar oben

    // Letzte abgeschlossene Zeitmessung, fuer die Statusanzeige.
    analysis::ObjectId lastTimeMarkId = analysis::kInvalidObjectId;

    analysis::FrameViewport currentViewport() const {
        analysis::FrameViewport vp;
        vp.windowLeft = 0;
        vp.windowTop = 0;
        vp.windowWidth = bitmapWidth;
        vp.windowHeight = bitmapHeight;
        vp.frameWidth = bitmapWidth;
        vp.frameHeight = bitmapHeight;
        return vp;
    }
};

AppState* stateFromWindow(HWND hwnd) {
    return reinterpret_cast<AppState*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
}

void onPaint(HWND hwnd, AppState& state) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);

    RECT clientRect;
    GetClientRect(hwnd, &clientRect);
    int width = clientRect.right - clientRect.left;
    int height = clientRect.bottom - clientRect.top;

    // Double-Buffering, wie im echten VideoViewer: erst komplett in ein
    // Off-Screen-DC zeichnen, dann in einem Rutsch aufs Fenster blitten.
    // Das vermeidet das Flackern-Problem, das im RingBufferEngine-Viewer
    // schon einmal aufgetreten ist.
    HDC memDC = CreateCompatibleDC(dc);
    HBITMAP memBitmap = CreateCompatibleBitmap(dc, width, height);
    HBITMAP oldMemBitmap = static_cast<HBITMAP>(SelectObject(memDC, memBitmap));

    if (state.bitmap) {
        HDC srcDC = CreateCompatibleDC(dc);
        HBITMAP oldSrcBitmap = static_cast<HBITMAP>(SelectObject(srcDC, state.bitmap));

        StretchBlt(memDC, 0, 0, width, height, srcDC, 0, 0, state.bitmapWidth,
                   state.bitmapHeight, SRCCOPY);

        SelectObject(srcDC, oldSrcBitmap);
        DeleteDC(srcDC);
    } else {
        FillRect(memDC, &clientRect,
                 static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    }

    // Overlay ueber das bereits gezeichnete Bild legen. Der Viewport
    // beschreibt, dass das Bild aktuell das gesamte Client-Rect fuellt
    // (Stretch ohne Letterboxing) - siehe currentViewport().
    analysis::FrameViewport vp = state.currentViewport();
    vp.windowWidth = width;
    vp.windowHeight = height;
    analysis::AnalysisRenderer::draw(memDC, state.store, state.simulatedSequence, vp,
                                      state.tool.selection(), state.tool.gridlinePreview());

    // Statuszeilen: aktueller Modus + aktuelle simulierte Sequenz, dann
    // Zeitmessungs-Status. Rein fuer den Testharness, kein Teil des
    // eigentlichen /analysis-Moduls.
    const wchar_t* modeText;
    switch (state.tool.mode()) {
        case analysis::ToolMode::DrawingLine:
            modeText = L"Modus: Linie zeichnen (L zum Wechseln, Esc zum Beenden)";
            break;
        case analysis::ToolMode::MeasuringAngle:
            modeText = L"Modus: Winkel messen - 3 Klicks: Punkt A, Scheitel, Punkt B (L zum "
                       L"Wechseln, Esc zum Beenden)";
            break;
        case analysis::ToolMode::Selecting:
            modeText = L"Modus: Auswahl - Klick waehlt, Shift+Klick Mehrfachauswahl, Entf "
                       L"loescht (L zum Wechseln, Esc zum Beenden)";
            break;
        case analysis::ToolMode::DrawingHorizontalGridline:
            modeText = L"Modus: Horizontale Gridline - Klick(+Drag) setzt Y-Position (L zum "
                       L"Wechseln, Esc zum Beenden)";
            break;
        case analysis::ToolMode::DrawingVerticalGridline:
            modeText = L"Modus: Vertikale Gridline - Klick(+Drag) setzt X-Position (L zum "
                       L"Wechseln, Esc zum Beenden)";
            break;
        default:
            modeText = L"Modus: Punkt setzen/verschieben (L zum Wechseln, Esc zum Beenden)";
            break;
    }

    wchar_t sequenceLine[192];
    swprintf(sequenceLine, 192,
             L"%s | Sequenz: %llu | Ausgewaehlt: %zu",
             modeText, static_cast<unsigned long long>(state.simulatedSequence),
             state.tool.selection().selectionCount());

    // Persistenz-Modus fuer NEU erstellte Objekte - bewusst als eigene,
    // klar lesbare Zeile (nicht nur ein Buchstabe), da sie festlegt, was
    // beim naechsten gesetzten Werkzeug passiert. Aendert NICHT die
    // Persistenz bereits vorhandener Objekte.
    const wchar_t* persistenceText;
    switch (state.tool.persistenceMode()) {
        case analysis::PersistenceMode::Persistent:
            persistenceText =
                L"Persistence: PERSISTENT (bleibt ab Erstellung auf allen folgenden Frames sichtbar)";
            break;
        case analysis::PersistenceMode::BufferWide:
            persistenceText =
                L"Persistence: BUFFER-WIDE (auf jeder aktuell abspielbaren Sequenz sichtbar, auch davor)";
            break;
        default:
            persistenceText = L"Persistence: FRAME (nur auf dem Erstellungs-Frame sichtbar)";
            break;
    }

    wchar_t persistenceLine[128];
    swprintf(persistenceLine, 128, L"%s (P zum Umschalten)", persistenceText);

    wchar_t timeLine[192];
    if (state.tool.hasPendingTimeStart()) {
        swprintf(timeLine, 192,
                 L"Zeitmessung: Start markiert, O druecken zum Setzen des Endpunkts "
                 L"(I = neu markieren)");
    } else if (state.lastTimeMarkId != analysis::kInvalidObjectId) {
        const analysis::AnalysisTimeMark* mark = state.store.findTimeMark(state.lastTimeMarkId);
        if (mark) {
            double durationSeconds =
                analysis::computeTimeMarkDurationSeconds(*mark, state.timestampProvider);
            std::int64_t frameSpan = analysis::timeMarkFrameSpan(*mark);
            swprintf(timeLine, 192, L"Letzte Zeitmessung: %lld Frames = %.3f s (I = Start, O = Ende)",
                     static_cast<long long>(frameSpan), durationSeconds);
        } else {
            swprintf(timeLine, 192, L"Zeitmessung: I = Start markieren, O = Ende markieren");
        }
    } else {
        swprintf(timeLine, 192, L"Zeitmessung: I = Start markieren, O = Ende markieren");
    }

    // Bearbeiten-Hinweis nur einblenden, wenn er auch tatsaechlich etwas
    // bewirken wuerde (siehe AnalysisTool::beginEditSelectedAngle()) - sonst
    // bleibt die Zeile leer, um die Ansicht nicht unnoetig zu ueberladen.
    wchar_t editLine[96] = L"";
    if (state.tool.selection().selectedAngleIds.size() == 1) {
        swprintf(editLine, 96, L"E = Winkel editieren (Before/After-Vergleich)");
    }

    SetBkMode(memDC, TRANSPARENT);
    SetTextColor(memDC, RGB(255, 255, 0));

    // Dunkler Balken hinter dem Statustext, damit er unabhaengig vom
    // Bildinhalt (auch auf komplett weissen/hellen Testbildern) lesbar
    // bleibt.
    RECT statusBand = {0, 0, width, 80};
    HBRUSH statusBrush = CreateSolidBrush(RGB(20, 20, 20));
    FillRect(memDC, &statusBand, statusBrush);
    DeleteObject(statusBrush);

    TextOutW(memDC, 8, 8, sequenceLine, static_cast<int>(wcslen(sequenceLine)));
    TextOutW(memDC, 8, 26, persistenceLine, static_cast<int>(wcslen(persistenceLine)));
    TextOutW(memDC, 8, 44, timeLine, static_cast<int>(wcslen(timeLine)));
    if (editLine[0] != L'\0') {
        TextOutW(memDC, 8, 62, editLine, static_cast<int>(wcslen(editLine)));
    }

    BitBlt(dc, 0, 0, width, height, memDC, 0, 0, SRCCOPY);

    SelectObject(memDC, oldMemBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);

    EndPaint(hwnd, &ps);
}

analysis::FrameViewport viewportForClientRect(HWND hwnd, const AppState& state) {
    RECT clientRect;
    GetClientRect(hwnd, &clientRect);

    analysis::FrameViewport vp = state.currentViewport();
    vp.windowWidth = clientRect.right - clientRect.left;
    vp.windowHeight = clientRect.bottom - clientRect.top;
    return vp;
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            auto* createStruct = reinterpret_cast<CREATESTRUCT*>(lParam);
            SetWindowLongPtr(hwnd, GWLP_USERDATA,
                              reinterpret_cast<LONG_PTR>(createStruct->lpCreateParams));
            return 0;
        }

        case WM_LBUTTONDOWN: {
            AppState* state = stateFromWindow(hwnd);
            if (state) {
                double x = static_cast<double>(GET_X_LPARAM(lParam));
                double y = static_cast<double>(GET_Y_LPARAM(lParam));
                bool shiftHeld = (wParam & MK_SHIFT) != 0;
                bool ctrlHeld = (wParam & MK_CONTROL) != 0;
                state->tool.onMouseDown(x, y, viewportForClientRect(hwnd, *state), shiftHeld,
                                         ctrlHeld);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }

        case WM_MOUSEMOVE: {
            AppState* state = stateFromWindow(hwnd);
            if (state) {
                double x = static_cast<double>(GET_X_LPARAM(lParam));
                double y = static_cast<double>(GET_Y_LPARAM(lParam));
                bool ctrlHeld = (wParam & MK_CONTROL) != 0;
                bool changed = state->tool.onMouseMove(x, y, viewportForClientRect(hwnd, *state),
                                                         ctrlHeld);
                if (changed) {
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            return 0;
        }

        case WM_LBUTTONUP: {
            AppState* state = stateFromWindow(hwnd);
            if (state) {
                state->tool.onMouseUp();
            }
            return 0;
        }

        case WM_KEYDOWN: {
            AppState* state = stateFromWindow(hwnd);

            if (wParam == VK_ESCAPE) {
                DestroyWindow(hwnd);
                return 0;
            }

            if (!state) {
                return 0;
            }

            if (wParam == 'L') {
                analysis::ToolMode next;
                switch (state->tool.mode()) {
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
                state->tool.setMode(next);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }

            // P schaltet den Persistenz-Modus fuer NEU erstellte Objekte um
            // (dreistufig: Frame -> Persistent -> BufferWide -> Frame).
            // Bereits vorhandene Objekte behalten ihren Modus unveraendert -
            // AnalysisTool::setPersistenceMode() aendert nur, was beim
            // naechsten addPoint/addLine/addAngle/addTimeMark verwendet wird.
            if (wParam == 'P') {
                analysis::PersistenceMode next;
                switch (state->tool.persistenceMode()) {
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
                state->tool.setPersistenceMode(next);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }

            // E beginnt das Editieren des aktuell (einzeln) ausgewaehlten
            // Winkels - siehe AnalysisTool::beginEditSelectedAngle().
            if (wParam == 'E') {
                if (state->tool.beginEditSelectedAngle()) {
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }

            // Pfeiltasten simulieren das framegenaue Vor-/Zurueckspringen,
            // das im echten System der PlaybackController liefert. Dabei
            // zeigt sich auch die Frame-Bindung: Punkte/Linien/Winkel, die
            // an einer anderen Sequenz gesetzt wurden, verschwinden hier
            // und tauchen beim Zurueckspringen wieder auf.
            if (wParam == VK_LEFT || wParam == VK_RIGHT) {
                if (wParam == VK_RIGHT) {
                    state->simulatedSequence += 1;
                } else if (state->simulatedSequence > 0) {
                    state->simulatedSequence -= 1;
                }
                state->tool.setCurrentSequence(state->simulatedSequence);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }

            if (wParam == 'I') {
                state->tool.markTimeStart();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }

            if (wParam == 'O') {
                analysis::ObjectId newMark = state->tool.markTimeEnd();
                if (newMark != analysis::kInvalidObjectId) {
                    state->lastTimeMarkId = newMark;
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }

            if (wParam == VK_DELETE) {
                state->tool.deleteSelection();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }

            return 0;
        }

        case WM_PAINT: {
            AppState* state = stateFromWindow(hwnd);
            if (state) {
                onPaint(hwnd, *state);
            }
            return 0;
        }

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }

    return DefWindowProc(hwnd, msg, wParam, lParam);
}

HBITMAP loadTestBitmap(int& outWidth, int& outHeight) {
    HBITMAP bitmap = static_cast<HBITMAP>(
        LoadImageW(nullptr, kBitmapFileName, IMAGE_BITMAP, 0, 0,
                   LR_LOADFROMFILE | LR_CREATEDIBSECTION));

    if (!bitmap) {
        outWidth = 0;
        outHeight = 0;
        return nullptr;
    }

    BITMAP bmp;
    GetObject(bitmap, sizeof(bmp), &bmp);
    outWidth = bmp.bmWidth;
    outHeight = bmp.bmHeight;
    return bitmap;
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    AppState state;
    state.bitmap = loadTestBitmap(state.bitmapWidth, state.bitmapHeight);
    if (!state.bitmap) {
        MessageBoxW(nullptr,
                    L"test.bmp konnte nicht geladen werden.\n"
                    L"Bitte eine test.bmp in den Programmordner legen.",
                    L"Analysis Testbed", MB_ICONWARNING | MB_OK);
        state.bitmapWidth = 800;
        state.bitmapHeight = 450;
    }

    // Standardmaessig direkt in den Punkte-Setzen-Modus starten, damit man
    // ohne weitere Bedienung sofort testen kann.
    state.tool.setMode(analysis::ToolMode::PlacingPoint);
    state.tool.setCurrentSequence(state.simulatedSequence);

    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = kWindowClassName;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    RegisterClassW(&wc);

    int windowWidth = state.bitmapWidth > 0 ? state.bitmapWidth : 800;
    int windowHeight = state.bitmapHeight > 0 ? state.bitmapHeight : 450;

    RECT rect = {0, 0, windowWidth, windowHeight};
    AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);

    HWND hwnd = CreateWindowExW(
        0, kWindowClassName, L"Analysis Testbed - Phase 0/1 (Punkte setzen & verschieben)",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, rect.right - rect.left,
        rect.bottom - rect.top, nullptr, nullptr, hInstance, &state);

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessage(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    if (state.bitmap) {
        DeleteObject(state.bitmap);
    }

    return 0;
}
