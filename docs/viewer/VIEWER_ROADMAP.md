# Viewer Roadmap

## Status

**Phase:** 2 – Viewer v2 UX  
**Status:** UX concept defined, implementation pending  
**Reference branch:** `master`

> This document describes the intended Viewer UX. The existing Analysis architecture is considered established unless explicitly stated otherwise.

---

# Viewer v2 – UX Specification

## 1. Grundaufbau

Das Video bleibt der **dominante Bereich**.

Alle drei Leisten sitzen **unterhalb des Videos**, immer in derselben Reihenfolge:

```text
┌──────────────────────────────────────────────┐
│                                              │
│                    VIDEO                     │
│                                              │
├──────────────────────────────────────────────┤
│ ANALYSE                              ▲/▼     │
├──────────────────────────────────────────────┤
│ PLAYBACK                             ▲/▼     │
├──────────────────────────────────────────────┤
│ STATUS                               ▲/▼     │
└──────────────────────────────────────────────┘
```

Jede Leiste ist unabhängig ein-/ausklappbar.

### Standardzustand

Initial sollen alle drei Leisten offen sein:

- Analyse: offen
- Playback: offen
- Status: offen

Später kann der Zustand pro Benutzer gemerkt werden.

---

## 2. Analyse-Leiste

```text
┌──────────────────────────────────────────────────────────┐
│ ● │ ━ │ ∠ │ ⌖ │ ─ │ │ │   Persistenz: [ Frame ▼ ]       │
└──────────────────────────────────────────────────────────┘
```

### Werkzeuge

1. Punkt
2. Linie
3. Winkel
4. Auswahl
5. Horizontale Referenzlinie
6. Vertikale Referenzlinie

Das aktuelle Werkzeug ist immer eindeutig markiert.

### `NONE` / Navigationsmodus

Zusätzlich gibt es einen normalen Viewer-/Navigationsmodus:

```text
[ ↖ Navigation ] [ ● ] [ ━ ] [ ∠ ] [ ⌖ ] [ ─ ] [ │ ]
```

`NONE` ist kein Analysewerkzeug. In diesem Modus wird das Videobild selbst zur Navigationsfläche für das Scrubbing.

---

## 3. Persistenz

Die Persistenz-Auswahl befindet sich in derselben Analyse-Leiste:

```text
Persistenz: [ Frame ▼ ]
```

Optionen:

- `Frame`
- `Persistent`
- `BufferWide`

Die Auswahl gilt für **neu erstellte Analyseobjekte**.

Der aktuell gewählte Modus muss sichtbar sein. Der bestehende Shortcut `P` bleibt erhalten.

---

## 4. Playback-Leiste

Die bestehende **Playback Controlbar v1** bleibt die Grundlage für v2 und wird gezielt weiterentwickelt, nicht komplett neu erfunden.

Zielbild:

```text
┌──────────────────────────────────────────────────────────┐
│ ◀◀ │ ◀ │ ▶/❚❚ │ ▶ │ ▶▶ │                                │
│                                                            │
│ ●────────────────────●──────────────────────────────● LIVE│
│ oldest             current                              │
│                                                            │
│                       -4.27 s                              │
└──────────────────────────────────────────────────────────┘
```

Die Timeline stellt **den Ringbuffer** dar, nicht eine Videodatei.

Sie zeigt mindestens:

- ältesten verfügbaren Frame
- aktuelle Position
- Live-Position

Die vorhandene Controlbar v1 wird in v2 hinsichtlich Darstellung und Bedienbarkeit verbessert.

---

## 5. Video-Scrubbing

Video-Scrubbing ist eine **zentrale Interaktion des Viewers** und soll die häufigste Navigation im Ringbuffer möglichst direkt und angenehm machen.

### Navigation-Modus

Wenn:

```text
Tool = NONE
```

ist das Videobild selbst eine Scrub-Fläche.

### Horizontale Bewegung

```text
Maus X
  ↓
Ringbuffer-Position
```

- Maus nach links → ältere Frames
- Maus nach rechts → Richtung Live

Die Position soll der Mausbewegung unmittelbar folgen.

Zunächst ist **Hover-Scrubbing ohne zusätzlichen Klick/Drag** das bevorzugte Interaktionsmodell.

### Visuelles Feedback

Während des Scrubbings wird die aktuelle Position dezent eingeblendet, z. B.:

```text
                 -4.27 s
              Frame 12843
```

Nach kurzer Inaktivität kann das Overlay wieder verschwinden.

### Verhalten bei LIVE

Wenn der Viewer live ist und der Benutzer im `NONE`-Modus nach links scrubbelt, verlässt der Viewer automatisch den LIVE-Zustand und zeigt die gewählte Position im Ringbuffer.

Die Aufnahme läuft dabei selbstverständlich weiter.

### Verhalten bei PAUSE

Wenn der Viewer bereits pausiert ist, verschiebt Scrubbing einfach die aktuelle Playback-/Analyseposition.

### Klickverhalten

Im `NONE`-Modus hat ein Linksklick zunächst keine Analysefunktion. Rechtsklick hat ebenfalls keine spezielle Aktion.

---

## 6. Status-Leiste

Die Status-Leiste ist primär eine **Kontextanzeige**, keine Debug-Anzeige.

Sie beantwortet:

> Was mache ich gerade und wo befinde ich mich?

Beispiele:

### LIVE

```text
● LIVE          Frame 14382
```

### PAUSE

```text
❚❚ PAUSE        -4.27 s       Frame 12843
```

### Linie

```text
❚❚ PAUSE        -4.27 s       LINIE · Endpunkt auswählen
```

### Winkel

```text
❚❚ PAUSE        -4.27 s       WINKEL · 2 / 3 Punkte
```

### Winkel Before/After

```text
❚❚ PAUSE        -4.27 s       WINKEL · AFTER
```

### Auswahl

```text
❚❚ PAUSE        -4.27 s       AUSWAHL · 3 Objekte
```

Damit werden interne Zustände des Analysewerkzeugs für den Benutzer sichtbar.

---

## 7. Winkel Before / After

Die Funktionalität für Before/After ist bereits implementiert. Die UX soll verbessert werden, nicht die zugrunde liegende Funktion neu erfunden werden.

Beim Bearbeiten eines Winkels muss der Benutzer sofort erkennen können, welche Geometrie zu **Before** und welche zu **After** gehört.

Grundidee:

```text
             ANGLE

        BEFORE │ AFTER
          ●────┼────●
```

Darstellungsprinzip:

- After = dominant
- Before = zurückhaltend/gedimmt
- Winkelwert After prominent
- Winkelwert Before optional daneben

Beispiel:

```text
Before: 42.3°
After:  51.7°
Δ:       9.4°
```

Die konkrete visuelle Ausgestaltung wird später anhand des realen Viewers festgelegt.

---

## 8. Verhalten beim Werkzeugwechsel

### `NONE` → Analysewerkzeug

Scrubbing endet sofort und die normale Mausinteraktion des gewählten Werkzeugs wird aktiv.

### Analysewerkzeug → `NONE`

Die Analyseinteraktion endet und der Viewer wird wieder zur Navigationsfläche.

### Werkzeugwechsel während einer unfertigen Aktion

Das bestehende Verhalten bleibt erhalten: Eine laufende temporäre Aktion wird verworfen.

Die Status-Leiste soll den aktuellen Zustand trotzdem verständlich machen.

---

## 9. Leisten ein-/ausklappen

Jede Leiste besitzt einen klaren Header, z. B.:

```text
[ ANALYSE                                  ▲ ]
```

bzw.:

```text
[ ANALYSE                                  ▼ ]
```

Beim Zuklappen bleibt nur der Header sichtbar.

Dadurch kann der Benutzer beispielsweise alle drei Bereiche minimieren:

```text
Analyse       ▼
Playback      ▼
Status        ▼
```

und die maximale Videofläche nutzen.

Alle drei Leisten sind **unabhängig voneinander** ein-/ausklappbar.

---

## 10. Portrait- und Landscape-Verhalten

Das Layout bleibt zunächst vollständig vertikal:

```text
VIDEO
─────
ANALYSE
─────
PLAYBACK
─────
STATUS
```

Dadurch entstehen auch im Portrait-Modus keine unnötigen Mauswege zwischen einer oberen Toolbar und einer unteren Timeline.

Eine später konfigurierbare Positionierung einzelner Leisten ist ausdrücklich möglich, gehört aber **nicht** zu Phase 2.

---

## 11. UX-Grundprinzip

> **Häufige Aktionen direkt am Video, präzise Aktionen in den Leisten, seltene Einstellungen in Panels.**

| Aktion | Ort |
|---|---|
| Frame schnell suchen | **Video-Scrub** |
| Frame exakt ±1 | Playback |
| Play/Pause | Playback |
| Live | Playback |
| Werkzeug wählen | Analyse |
| Persistenz wählen | Analyse |
| Analysezustand verstehen | Status |
| Darstellung konfigurieren | späteres Panel |
| Objektverwaltung | späteres Panel |

---

## 12. Was Phase 2 bewusst noch nicht umfasst

Zunächst keine:

- frei verschiebbaren Panels
- Docking-Systeme
- konfigurierbaren Leistenpositionen
- komplexen Kontextmenüs
- Style-Editoren
- Objektlisten
- Animationen
- Touch-Gesten

Diese Funktionen können in späteren Phasen ergänzt werden.

---

# Roadmap

## Phase 1 – Bestandsaufnahme

- [x] Ist-Zustand des aktuellen `master`-Stands aufgenommen
- [x] bestehende Analyse-Architektur als Grundlage festgelegt

## Phase 2 – Viewer v2 UX

- [x] UX-Konzept definiert
- [x] Analyse-Leiste implementieren/überarbeiten
- [ ] Playback Controlbar v1 → v2
- [ ] Status-Leiste implementieren
- [x] `NONE` als Navigationsmodus sichtbar machen (Button + Hotkey L; Scrubbing folgt separat)
- [ ] Video-Scrubbing implementieren
- [ ] drei Leisten unabhängig ein-/ausklappbar machen

## Phase 3 – Analyse UX

- [ ] Winkel Before/After UX verbessern
- [ ] Winkel-Erstellung visuell begleiten (`1/3` → `2/3` → `3/3`)
- [ ] Linien-Erstellung visuell begleiten
- [ ] Gridline-Erstellung visuell begleiten
- [ ] Auswahlfeedback verbessern

## Phase 4 – Darstellung

- [ ] Sichtbarkeit einzelner Analysearten
- [ ] Farben
- [ ] Transparenz
- [ ] Linienstärke
- [ ] Punktgröße
- [ ] Before/After-Darstellung verfeinern

## Phase 5 – Feinschliff

- [ ] Tooltips / Hotkey-Hinweise
- [ ] Cursor-Zustände
- [ ] Fullscreen-Verhalten
- [ ] weitere UX-Optimierungen nach Praxistest

---

# UX Decisions

Diese Entscheidungen gelten als Grundlage für die weitere Viewer-Entwicklung und sollen nicht ohne bewusste Änderung dieses Dokuments verworfen werden.

- `master` ist der aktuelle Referenzstand für die Viewer-Entwicklung.
- Die bestehende Analysis-Architektur bleibt unangetastet, sofern nicht ausdrücklich anders entschieden.
- Alle drei Viewer-Leisten befinden sich zunächst unterhalb des Videos.
- Analyse-, Playback- und Status-Leiste sind unabhängig ein-/ausklappbar.
- `NONE` ist der normale Navigationsmodus des Viewers.
- Video-Scrubbing ist eine zentrale, häufig verwendete Navigation und soll direkt über dem Videobild möglich sein.
- Horizontale Mausbewegung steuert im `NONE`-Modus die Position im Ringbuffer.
- Das bevorzugte Scrubbing-Modell ist zunächst direktes Hover-Scrubbing ohne zusätzlichen Klick/Drag.
- Analysewerkzeuge deaktivieren das Video-Scrubbing.
- Die bestehende Playback Controlbar v1 bleibt die Grundlage für v2.
- `Frame`, `Persistent` und `BufferWide` bleiben drei getrennte Persistenzmodi.
- Winkel Before/After ist bereits funktional vorhanden und wird primär UX-seitig verbessert.
- Die konkrete Platzierung der Leisten wird in Phase 2 nicht frei konfigurierbar gemacht.
- Werkzeug-Buttons tragen Textlabels statt Symbolen (● ━ ∠ ⌖), weil die Standard-GUI-Schrift unter Windows nicht alle Symbole sicher darstellt.
- Die Persistenz-Auswahl ist ein Button mit Popup-Menü (Frame/Persistent/BufferWide), kein echtes Windows-Dropdown-Control, damit die Leiste komplett selbst gezeichnet bleibt.
- Startwerkzeug bleibt vorerst `Punkt`. Sobald das Video-Scrubbing fertig ist, soll der Viewer in `NONE` starten.

---

# Implementation Notes

Diese Datei beschreibt **UX und Zielverhalten**, nicht die konkrete Implementierung.

Bei der Implementierung soll möglichst auf die bereits vorhandenen Komponenten und Zustände aufgebaut werden. Insbesondere sollen bestehende Funktionen des `VideoViewer`, `AnalysisTool`, `AnalysisStore`, `AnalysisSelection`, `AnalysisRenderer`, `FrameViewport` und der Playback-Komponenten nicht unnötig dupliziert oder ersetzt werden.

Wenn die praktische Umsetzung eine UX-Entscheidung aus diesem Dokument infrage stellt, soll die Abweichung bewusst entschieden und hier dokumentiert werden.
