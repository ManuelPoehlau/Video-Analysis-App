; =========================
; Start
; =========================

StartScrcpy(*)
{
    global


    SaveSettings()


    CreateSessionFolder()



    currentDelay := Integer(delayEdit.Value)

    bufferSeconds := Integer(bufferEdit.Value)

    clipLength := Integer(clipLengthEdit.Value)

    audioEnabled := audioCB.Value



    markers := []



    if !CaptureIpcEnsureServerRunning()
    {
        SoundBeep(400, 300)
        TrayTip(
            "Capture-Service konnte nicht gestartet werden",
            "Siehe Capture-Service-Fenster fuer Details"
        )
        return
    }

    ; Quelle (Kamera/Display, Aufloesung, FPS) erst konfigurieren,
    ; nachdem die Named Pipe bereitsteht.
    config := BuildCaptureConfig()

    ; Aufnahme aktivieren: der Capture-Service schreibt den rohen H.264-
    ; Stream ohne Re-Encoding in die session.mkv des Session-Ordners.
    ; WICHTIG: recordPath darf Leerzeichen enthalten und muss deshalb der
    ; LETZTE Parameter der CONFIGURE-Zeile sein (siehe capture_service.cpp).
    config .= " record=1 recordPath=" recordFile

    if !CaptureIpcConfigure(config)
    {
        TrayTip(
            "Capture-Konfiguration fehlgeschlagen",
            "Der Capture-Service hat die Konfiguration nicht uebernommen."
        )
        return
    }

    if !CaptureIpcStart()
    {
        SoundBeep(400, 300)
        TrayTip(
            "Capture-Start fehlgeschlagen",
            "Siehe Capture-Service-Fenster für Details"
        )
        return
    }

    ; Der aktuelle Trainingsmodus verwendet die zuverlaessige 30-FPS-
    ; Kamerquelle: Sekunden in Frames fuer den PlaybackController umrechnen.
    if !CaptureIpcSetDelayFrames(Max(0, currentDelay) * 30)
    {
        TrayTip(
            "Delay konnte nicht gesetzt werden",
            "Der Capture-Service hat den Delay nicht uebernommen."
        )
    }



    CaptureIpcSetWindowMode(fullscreenCB.Value ? "fullscreen" : "normal")
    CaptureIpcSetAlwaysOnTop(ontopCB.Value)

    recordStartTime := A_TickCount
}
; =========================
; Session erstellen
; =========================

CreateSessionFolder()
{
    global

    timestamp := FormatTime(, "yyyy-MM-dd_HH-mm-ss")

    sessionFolder :=
        A_ScriptDir "\Sessions\" timestamp

    DirCreate(sessionFolder)

    recordFile :=
        sessionFolder "\session.mkv"

    markerFile :=
        sessionFolder "\markers.txt"
}

; =========================
; Capture-Konfiguration bauen
; =========================
; Ersetzt das bisherige BuildArguments() (scrcpy.exe-Kommandozeile) durch
; das CONFIGURE-Kommando fuer rbe_capture_service.exe.
;
; Bekannte Luecken gegenueber der alten scrcpy.exe-Anbindung (siehe
; PROJEKTSTATUS.md, Option A) - bewusst vorerst NICHT uebernommen:

;   - fullscreenCB, ontopCB (Fenstereigenschaften)
;   - audioCB (--audio-source=mic - Audio ist im AdbTransport hart deaktiviert)
;
; Die Session-Aufnahme (session.mkv) laeuft inzwischen wieder: StartScrcpy()
; haengt record=1 + recordPath an - der SessionRecorder im Capture-Service
; muxt den H.264-Stream ohne Re-Encoding (praktisch keine CPU-Last).

BuildCaptureConfig()
{
    global


    args := ""



    if(sourceDDL.Text = "Kamera")
    {

        cameraMap := [
            0,
            2,
            1
        ]


        cameraID := cameraMap[cameraDDL.Value]


        args .= "source=camera "
        args .= "cameraId=" cameraID " "
        args .= "cameraSize=" resolutionDDL.Text " "

if (fpsDDL.Value = 1)
    args .= "cameraFps=120"
else if (fpsDDL.Value = 2)
    args .= "cameraFps=60"
else if (fpsDDL.Value = 3)
    args .= "cameraFps=30"
else
    args .= "cameraFps=15"

    }
    else
    {
        args .= "source=display"
    }

    if (orientationDDL.Text = "Portrait")
        args .= " captureOrientation=90"


    return args
}

; =========================
; Stop
; =========================

ToggleFullscreenFromUi(*)
{
    global fullscreenCB
    if (CaptureIpcIsServerReady())
        CaptureIpcSetWindowMode(fullscreenCB.Value ? "fullscreen" : "normal")
}

ToggleAlwaysOnTopFromUi(*)
{
    global ontopCB
    if (CaptureIpcIsServerReady())
        CaptureIpcSetAlwaysOnTop(ontopCB.Value)
}

StopScrcpy(*)
{
    global recordStartTime
    global sessionFolder
    global currentDelay
    global bufferSeconds
    global clipLength
    global audioEnabled


    ; STOP antwortet erst, wenn der Capture-Service die session.mkv
    ; finalisiert hat - danach darf sofort exportiert werden.
    CaptureIpcStop()


    ; Aufnahme-Einstellungen in die Session schreiben, damit die
    ; Analyse/der Export spaeter mit den damals gueltigen Werten
    ; rechnet (nicht mit den aktuellen Regler-Werten).
    if(sessionFolder != "" && recordStartTime != 0)
    {
        metaFile := sessionFolder "\session_meta.ini"

        IniWrite(currentDelay, metaFile, "Meta", "Delay")
        IniWrite(bufferSeconds, metaFile, "Meta", "Buffer")
        IniWrite(clipLength, metaFile, "Meta", "ClipLength")
        IniWrite(audioEnabled ? 1 : 0, metaFile, "Meta", "Audio")
    }


	recordStartTime := 0


	; Offline-Exporte (session.mkv -> session_scrub.mp4, Clip-Export) bleiben
	; vorerst manuell/deaktiviert - die session.mkv liegt aber ab jetzt wieder
	; fertig im Session-Ordner.
	; CreateScrubFriendlySession()
}
