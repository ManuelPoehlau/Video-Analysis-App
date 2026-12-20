#Requires AutoHotkey v2.0
#SingleInstance Force


; ============================================================
; Scrcpy Dart Trainer
; Version 0.7.8
;
; Änderungen:
; - Analyse-Player: bidirektionale MPV-IPC (observe_property:
;   time-pos, duration, pause, eof-reached)
; - Timeline-Slider mit frei scrubbbarem exact-Seek,
;   Zeitanzeige Position/Gesamtdauer
; - Play/Pause-, Stop- und Fullscreen-Buttons (app-seitiger
;   Fullscreen, Esc kehrt zurück), --osc=no
; - Marker als klickbare Striche auf der Timeline
; - Marker-Doppelklick springt per echtem Seek (kein loadfile)
; - Session-Wechsel lädt session.mkv automatisch (pausiert)
; - session_meta.ini wird beim STOP geschrieben (Delay, Buffer,
;   ClipLength, Audio der Aufnahme)
; - JumpToAdjacentMarker(+/-1) als Vorbereitung für
;   nächster/vorheriger Marker
; ============================================================



; =========================
; Includes
; =========================

#Include Core\Session.ahk
#Include Core\CaptureIpc.ahk
#Include Core\Marker.ahk
#Include Core\Export.ahk
#Include Core\Settings.ahk
#Include Core\Analysis.ahk

#Include UI\SessionManager.ahk
#Include UI\Modes.ahk



; =========================
; Konstanten
; =========================

scrcpyPath := "C:\Users\Manuel\scrcpy\scrcpy.exe"
ffmpegPath := "C:\ffmpeg\bin\ffmpeg.exe"
mpvPath := "C:\Users\Manuel\ScrcpyTrainer\MPVPlayer\mpv.exe"

iniFile := A_ScriptDir "\ScrcpyTrainer.ini"



sessionFolder := ""
recordFile := ""
markerFile := ""



; =========================
; Globale Variablen
; =========================

scrcpyPID := 0

recordStartTime := 0

currentDelay := 0

bufferSeconds := 3

clipLength := 20

audioEnabled := false

selectedSessionFolder := ""

markers := []


currentMode := "Training"



; UI Globals

global myGui

global trainingPanel
global analysisPanel
global analysisPlayerPlaceholder
global analysisSessionText
global analysisSessionDDL
global analysisClipText
global analysisClipLV
global analysisMarkerText
global analysisMarkerLV
global analysisExportBtn
global analysisTimelineSlider
global analysisPlayBtn
global analysisStopBtn
global analysisFullscreenBtn
global analysisTimeText
global trainingBtn
global analysisBtn


global sourceDDL
global cameraDDL
global resolutionDDL
global fpsDDL
global delayEdit
global bufferEdit
global clipLengthEdit
global delayLabel
global bufferLabel
global clipLengthLabel
global orientationDDL
global fullscreenCB
global ontopCB
global audioCB
global recorderCB
global startBtn
global stopBtn
global sessionMgrBtn



; ============================================================
; Hauptfenster
; ============================================================


myGui := Gui(
    "+Resize",
    "Scrcpy Dart Trainer"
)

myGui.SetFont("s10")



; =========================
; Modus Buttons
; =========================


trainingBtn := myGui.AddButton(
    "w120",
    "🎯 Training"
)


analysisBtn := myGui.AddButton(
    "w120 x+10",
    "🔍 Analyse"
)



trainingBtn.OnEvent(
    "Click",
    ShowTrainingMode
)


analysisBtn.OnEvent(
    "Click",
    ShowAnalysisMode
)



; ============================================================
; Training UI
; ============================================================


#Include UI\TrainingUI.ahk



; ============================================================
; Analyse Container
; ============================================================


#Include UI\AnalysisUI.ahk
#Include UI\Player.ahk



; ============================================================
; Start
; ============================================================


LoadSettings()


myGui.Show(
    "w900 h750"
)


ShowTrainingMode()
