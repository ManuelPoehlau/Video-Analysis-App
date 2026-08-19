#Requires AutoHotkey v2.0
#SingleInstance Force


; ============================================================
; Scrcpy Dart Trainer
; Version 0.7.7
;
; Änderungen:
; - Marker-Doppelklick im Analyse-Modus springt zur berechneten
;   Wurfposition im eingebetteten Player (session_scrub.mp4)
; - session_scrub.mp4 bekommt Kapitelmarken an jeder Wurf-
;   position eingebettet -> Player zeigt kleine Striche auf
;   der Zeitleiste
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


global sourceDDL
global cameraDDL
global resolutionDDL
global fpsDDL
global delayEdit
global bufferEdit
global clipLengthEdit
global orientationDDL
global fullscreenCB
global ontopCB
global audioCB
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
