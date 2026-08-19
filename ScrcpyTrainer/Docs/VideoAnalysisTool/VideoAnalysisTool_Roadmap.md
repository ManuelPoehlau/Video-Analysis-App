# Scrcpy Dart Trainer
## Roadmap Richtung Version 1.0

---

# Vision

Der Scrcpy Dart Trainer soll ein leichtgewichtiges Desktop-Tool für die Videoanalyse von Dartwürfen werden.

Der Fokus liegt nicht auf möglichst vielen Funktionen, sondern auf einem schnellen und effizienten Trainingsablauf.

Ein Training soll möglichst ohne Unterbrechungen stattfinden:

Trainieren → Marker setzen → Training beenden → Clips automatisch erhalten → analysieren.

Alle Funktionen sollen speziell auf den Trainingsalltag eines Dartspielers abgestimmt sein.

---

# Entwicklungsprinzipien

- Kleine, testbare Entwicklungsschritte
- Jede Version muss lauffähig sein
- Keine großen Refactorings während der Kernentwicklung
- Erst Stabilität, danach Komfortfunktionen
- Keine Funktionen nur "weil sie cool wären"
- Fokus auf Geschwindigkeit und Benutzerfreundlichkeit

---

# Version 0.5.x (Grundsystem)

## Aufnahme

- [x] scrcpy Integration
- [x] Kameraauswahl
- [x] Auflösung
- [x] FPS
- [x] Delay
- [x] Fullscreen
- [x] Always on Top

## Recording

- [x] Aufnahme starten
- [x] MKV Recording
- [x] Session-Ordner
- [x] Automatische Dateiverwaltung

## Marker

- [x] Marker setzen (F9)
- [x] Marker anzeigen (F12)
- [x] Mehrere Marker
- [x] Sessionverwaltung

## Clip-Erstellung

- [x] Automatische FFmpeg-Erstellung
- [x] Mehrere Clips
- [x] Framegenauer Export
- [x] 20-Sekunden-Clips

---

# Version 0.6

## Aufnahme

- [ ] Audio aufnehmen (optional)
- [ ] Audio in Clips übernehmen

## Clip-Einstellungen

- [ ] Clip-Länge einstellbar
- [ ] Bedienpuffer einstellbar
- [ ] Marker-Verzögerung einstellbar

## Marker

- [ ] Marker-Datei speichern
- [ ] Marker beim Laden einer Session anzeigen

---

# Version 0.7

## Sessionverwaltung

- [ ] Sessions öffnen
- [ ] Sessions löschen
- [ ] Sessions umbenennen

## Clips

- [ ] Clip-Liste
- [ ] Clip direkt öffnen
- [ ] Clip löschen

## Notizen

- [ ] Notizen pro Clip
- [ ] Bewertung pro Clip

---

# Version 0.8

## Analyse

- [ ] Frame für Frame
- [ ] Einzelbild vor/zurück
- [ ] Zoom
- [ ] Linien einzeichnen
- [ ] Referenzlinien

## Vergleich

- [ ] Zwei Clips vergleichen
- [ ] Synchrones Abspielen
- [ ] Ghost Overlay

---

# Version 0.9

## Benutzeroberfläche

- [ ] Komplettes GUI redesign
- [ ] Scrcpy-Fenster integrieren
- [ ] Ein gemeinsames Hauptfenster
- [ ] Statusleiste
- [ ] Toolbar

## Struktur

- [ ] Projekt in mehrere AHK-Dateien aufteilen
- [ ] Code bereinigen
- [ ] Kommentare überarbeiten

---

# Version 1.0

## Fertiges Analyse-Tool

Der Benutzer kann:

- Training starten
- Livebild mit Delay sehen
- Marker setzen
- Training beenden
- Automatisch Clips erhalten
- Clips direkt verwalten
- Clips vergleichen
- Würfe analysieren
- Sessions archivieren

Alles innerhalb einer einzigen Oberfläche.

---

# Ideen nach Version 1.0

- Trainingsbibliothek
- Schlagwort-System
- Suchfunktion
- Statistiken
- Export einzelner Trainings
- Verschiedene Clip-Vorlagen
- Tastenkürzel frei belegbar
- Mehrere Kameras
- KI-Analyse (Langfristig)

---

# Nicht Ziel von Version 1.0

Bewusst nicht geplant:

- Cloud
- Benutzerkonten
- Onlinefunktionen
- Automatische KI-Wurferkennung
- Pose Estimation
- Trainingspläne

Diese Funktionen würden das Projekt unnötig vergrößern und gehören frühestens in eine spätere Version.

---

# Projektphilosophie

Der Scrcpy Dart Trainer soll kein allgemeiner Videoeditor werden.

Er soll das schnellste und einfachste Werkzeug sein, um Dartwürfe aufzunehmen, automatisch aufzubereiten und effizient zu analysieren.

Jede Funktion muss den Trainingsablauf vereinfachen.

Wenn eine Funktion keinen echten Mehrwert für das Darttraining bietet, gehört sie nicht in das Projekt.