This document describes the current UX target for the Viewer.
It is based on the current master branch.

IMPORTANT:
Do not redesign the Analysis architecture unless explicitly requested.
The existing AnalysisStore, AnalysisTool, AnalysisSelection,
AnalysisRenderer and FrameViewport are considered established
components.

The current task is primarily a Viewer UX/UI evolution.

Viewer v2 – UX-Spezifikation
1. Grundaufbau

Das Video bleibt der dominante Bereich.

Alle drei Leisten sitzen unterhalb des Videos, immer in derselben Reihenfolge:

┌──────────────────────────────────────────────┐
│                                              │
│                                              │
│                    VIDEO                     │
│                                              │
│                                              │
│                                              │
├──────────────────────────────────────────────┤
│ ANALYSE                              ▲/▼     │
├──────────────────────────────────────────────┤
│ PLAYBACK                             ▲/▼     │
├──────────────────────────────────────────────┤
│ STATUS                               ▲/▼     │
└──────────────────────────────────────────────┘

Jede Leiste ist unabhängig ein-/ausklappbar.

Standardzustand

Ich würde initial:

Analyse: offen
Playback: offen
Status: offen

verwenden.

Später merken wir uns den Zustand pro Benutzer.

2. Analyse-Leiste

Wenn offen:

┌──────────────────────────────────────────────────────────┐
│ ● │ ━ │ ∠ │ ⌖ │ ─ │ │ │   Persistenz: [ Frame ▼ ]       │
└──────────────────────────────────────────────────────────┘
Werkzeuge
Punkt
Linie
Winkel
Auswahl
Horizontal
Vertikal

Das aktuelle Werkzeug ist immer eindeutig markiert.

Wichtig: NONE

Zusätzlich gibt es:

Kein Werkzeug / Navigation

Das ist kein Analysewerkzeug, sondern der normale Viewer-Modus.

Beispielsweise:

[ ↖ Navigation ] [ ● ] [ ━ ] [ ∠ ] [ ⌖ ] [ ─ ] [ │ ]

Das ist für unser Scrubbing entscheidend.

3. Persistenz

Rechts in derselben Leiste:

Persistenz: [ Frame ▼ ]

Optionen:

Frame
Persistent
Buffer-wide

Die Auswahl gilt für neu erstellte Analyseobjekte.

Status

Der aktuell gewählte Modus muss dauerhaft sichtbar sein.

Keine versteckte P-Logik mehr.

P bleibt aber als Shortcut.

4. Playback-Leiste

Die Controlbar v1 bleibt Grundlage.

Ziel:

┌──────────────────────────────────────────────────────────┐
│ ◀◀ │ ◀ │ ▶/❚❚ │ ▶ │ ▶▶ │                                │
│                                                            │
│ ●────────────────────●──────────────────────────────● LIVE│
│ oldest             current                              │
│                                                            │
│                       -4.27 s                              │
└──────────────────────────────────────────────────────────┘

Die Timeline stellt nicht eine Videodatei, sondern den Ringbuffer dar.

Drei wichtige Positionen
ältester verfügbarer Frame
aktueller Frame
Live

Der aktuelle Frame bewegt sich beim Playback entsprechend.

5. Video-Scrubbing

Das wird eine zentrale Funktion.

Navigation-Modus

Wenn:

Tool = NONE

dann ist das Video selbst eine Scrub-Fläche.

Horizontale Bewegung
Maus X
  ↓
Ringbuffer-Position

Links:

älter

Rechts:

näher an Live

Keine zusätzliche Mausaktion nötig

Ich würde zunächst Hover-Scrubbing testen:

Maus bewegt sich
      ↓
Position verändert sich
      ↓
Frame wird angezeigt

Kein Drag notwendig.

Das macht die Navigation extrem schnell.

6. Aber: Klick soll nicht versehentlich etwas machen

Im NONE-Modus:

Linksklick → keine Analyseaktion
Rechtsklick → zunächst ebenfalls keine Aktion
Mausbewegung → Scrubbing

Damit ist der Modus völlig ungefährlich.

7. Scrubbing visuell anzeigen

Während des Scrubbings erscheint ein dezentes Overlay:

                 -4.27 s
              Frame 12843

Optional später:

                 -4.27 s
       ◀────────────────────▶

Nach kurzer Inaktivität verschwindet das Overlay wieder.

8. Scrubbing + Pause

Hier müssen wir einen wichtigen Unterschied machen.

Fall A: Viewer ist bereits pausiert

Scrubbing verschiebt einfach den Analyse-/Playback-Frame.

Fall B: Viewer ist LIVE

Ich würde beim ersten Scrub automatisch aus LIVE herausgehen:

LIVE
 ↓
Maus bewegt sich nach links
 ↓
PAUSE / -0.8 s

Die Aufnahme läuft natürlich im Hintergrund weiter.

Das ist genau der Zweck des Ringbuffers.

Das ist meiner Meinung nach wesentlich intuitiver als zuerst manuell Pause drücken zu müssen.

9. Zurück zu Live

Die Controlbar besitzt weiterhin einen sichtbaren:

[ ● LIVE ]

Button.

Zusätzlich können wir später einen Shortcut behalten.

Wenn der Benutzer Live erreicht, bleibt der Viewer im normalen Live-Zustand.

10. Status-Leiste

Die Statusleiste ist nicht primär eine Debug-Leiste.

Sie beantwortet:

„Was mache ich gerade und wo befinde ich mich?“

Beispielsweise:

Live
● LIVE          Frame 14382
Pause
❚❚ PAUSE        -4.27 s       Frame 12843
Linie
❚❚ PAUSE        -4.27 s       LINIE · Endpunkt auswählen
Winkel
❚❚ PAUSE        -4.27 s       WINKEL · 2 / 3 Punkte
Winkel Before/After
❚❚ PAUSE        -4.27 s       WINKEL · AFTER
Auswahl
❚❚ PAUSE        -4.27 s       AUSWAHL · 3 Objekte

Damit wird die Statusleiste zum Kontextgeber.

11. Winkel Before / After

Hier definieren wir gleich einen UX-Grundsatz.

Beim Winkel-Editieren:

             ANGLE

        BEFORE │ AFTER
          ●────┼────●

Der Benutzer muss sofort erkennen können, welche Geometrie gerade aktiv ist.

Ich würde Before nicht als gleichwertiges zweites Objekt behandeln.

Stattdessen:

After = dominant
Before = zurückhaltend/gedimmt
Winkelwert After prominent
Winkelwert Before optional daneben

Beispielsweise:

Before: 42.3°
After:  51.7°
Δ:       9.4°

Das ist für deine Analyse wahrscheinlich wesentlich interessanter als zwei völlig gleichartige Winkelzeichnungen.

12. Verhalten beim Werkzeugwechsel

Wichtig für die Bedienbarkeit:

NONE → Analysewerkzeug

Scrubbing endet sofort.

Analysewerkzeug → NONE

Analyseaktion wird beendet und der Viewer wird wieder zur Navigationsfläche.

Werkzeugwechsel während einer unfertigen Aktion

Hier behalten wir das vorhandene Verhalten:

laufende temporäre Aktion wird verworfen.

Aber die Statusleiste muss das verständlich machen.

13. Leisten ein-/ausklappen

Jede Leiste bekommt einen klaren Header:

[ ANALYSE                                  ▲ ]

bzw.

[ ANALYSE                                  ▼ ]

Beim Zuklappen bleibt nur der Header.

Damit kann man beispielsweise:

Analyse       ▼
Playback      ▼
Status        ▼

haben und praktisch maximale Videofläche erhalten.

14. Wichtig für Portrait

Das Layout bleibt vollständig vertikal:

VIDEO
─────
ANALYSE
─────
PLAYBACK
─────
STATUS

Keine Mauswege zwischen oben und unten.

Und das Video-Scrubbing funktioniert unabhängig davon:

┌───────────────┐
│               │
│     VIDEO     │
│       ↔       │
│               │
└───────────────┘

Das ist ein großer Vorteil.

15. Was wir bewusst noch NICHT machen

Für v2 zunächst keine:

frei verschiebbaren Panels
Docking-Systeme
konfigurierbaren Leistenpositionen
komplexen Kontextmenüs
Style-Editoren
Objektlisten
Animationen
Touch-Gesten

Das können spätere Ausbaustufen werden.

16. Die wichtigste Designregel

Ich würde für das gesamte Projekt diese Regel festhalten:

Häufige Aktionen direkt am Video, präzise Aktionen in den Leisten, seltene Einstellungen in Panels.

Damit ergibt sich:

Aktion	Ort
Frame schnell suchen	Video-Scrub
Frame exakt +/−1	Playback
Play/Pause	Playback
Live	Playback
Werkzeug wählen	Analyse
Persistenz wählen	Analyse
Analysezustand verstehen	Status
Darstellung konfigurieren	späteres Panel
Objektverwaltung	späteres Panel

Das ergibt einen ziemlich klaren Workflow