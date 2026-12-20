#pragma once
//
// AnalysisViewport.h
//
// Beschreibt, wo und wie gross das Video gerade im Fenster dargestellt wird,
// und rechnet zwischen Fenster-Client-Koordinaten und Frame-Pixelkoordinaten
// um. Das ist die EINZIGE Stelle, an der "Viewer-Wissen" (Fenstergroesse,
// Skalierung) in die sonst Viewer-unabhaengige Analyse-Logik einfliesst.
//
// Bewusst ohne <windows.h>, damit AnalysisTool/AnalysisStore weiterhin
// plattformneutral bleiben; nur der eigentliche Renderer und der
// Testbed-Fenstercode (die GDI kennen) fuellen dieses Struct.
//
// Vereinfachung fuer Phase 0/1: Das Video wird angenommen, das gesamte
// windowRect ohne Letterboxing/Seitenverhaeltnis-Balken auszufuellen.
// Falls der echte VideoViewer Letterboxing macht, muss dort beim Befuellen
// von FrameViewport lediglich windowLeft/windowTop/windowWidth/windowHeight
// auf das tatsaechliche Bild-Rechteck (ohne Balken) gesetzt werden - der
// Rest dieser Datei bleibt unveraendert gueltig.
//

namespace analysis {

struct FrameViewport {
    // Rechteck, in dem das Video aktuell im Fenster dargestellt wird
    // (Client-Koordinaten, Pixel).
    int windowLeft = 0;
    int windowTop = 0;
    int windowWidth = 1;
    int windowHeight = 1;

    // Tatsaechliche Aufloesung des Frames (Frame-Pixelkoordinaten).
    int frameWidth = 1;
    int frameHeight = 1;
};

inline void windowToFrame(const FrameViewport& vp, double windowX, double windowY,
                           double& outFrameX, double& outFrameY) {
    double scaleX = static_cast<double>(vp.frameWidth) / static_cast<double>(vp.windowWidth);
    double scaleY = static_cast<double>(vp.frameHeight) / static_cast<double>(vp.windowHeight);

    outFrameX = (windowX - vp.windowLeft) * scaleX;
    outFrameY = (windowY - vp.windowTop) * scaleY;
}

inline void frameToWindow(const FrameViewport& vp, double frameX, double frameY,
                           double& outWindowX, double& outWindowY) {
    double scaleX = static_cast<double>(vp.windowWidth) / static_cast<double>(vp.frameWidth);
    double scaleY = static_cast<double>(vp.windowHeight) / static_cast<double>(vp.frameHeight);

    outWindowX = vp.windowLeft + frameX * scaleX;
    outWindowY = vp.windowTop + frameY * scaleY;
}

// Naeherung fuer Hit-Test-Toleranz: wandelt einen in Fenster-Pixeln gemeinten
// Toleranzradius in einen Radius in Frame-Pixeln um (Mittelwert aus X/Y-Skalierung
// genuegt hier, es geht nur um einen Klick-Toleranzbereich, keine exakte Geometrie).
inline double windowToleranceToFrame(const FrameViewport& vp, double windowTolerance) {
    double scaleX = static_cast<double>(vp.frameWidth) / static_cast<double>(vp.windowWidth);
    double scaleY = static_cast<double>(vp.frameHeight) / static_cast<double>(vp.windowHeight);
    return windowTolerance * 0.5 * (scaleX + scaleY);
}

} // namespace analysis
