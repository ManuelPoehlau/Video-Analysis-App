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

    ; --------------------------------------------------------
    ; Capture-Service sicherstellen
    ; --------------------------------------------------------

    if !CaptureIpcEnsureServerRunning()
    {
        SoundBeep(400, 300)
        TrayTip(
            "Capture-Service konnte nicht gestartet werden",
            "Siehe Capture-Service-Fenster fuer Details"
        )
        return
    }

    ; --------------------------------------------------------
    ; ADB-Gerät ermitteln
    ;
    ; 1. Bereits verbundenes USB- oder WLAN-Gerät verwenden
    ; 2. Nur wenn kein Gerät vorhanden ist:
    ;    Wireless-ADB über mDNS versuchen
    ; --------------------------------------------------------

    deviceSerial := ""

    devices := CaptureAdbRun("devices")

    for line in StrSplit(devices, "`n")
    {
        line := Trim(line)

        if (
            line != ""
            && !InStr(line, "List of devices")
        )
        {
            parts := StrSplit(
                RegExReplace(line, "\s+", " "),
                " "
            )

            if (
                parts.Length >= 2
                && parts[2] = "device"
            )
            {
                deviceSerial := parts[1]
                break
            }
        }
    }

    ; Kein bereits verbundenes Gerät:
    ; Wireless-ADB automatisch versuchen.
    if (deviceSerial = "")
        deviceSerial := CaptureIpcEnsureWirelessAdb()

    if (deviceSerial = "")
    {
        SoundBeep(400, 300)
        TrayTip(
            "ADB",
            "Kein Smartphone ueber USB oder Wireless ADB gefunden."
        )
        return
    }

    ; --------------------------------------------------------
    ; Quelle + ADB-Gerät konfigurieren
    ; --------------------------------------------------------

    config := BuildCaptureConfig(deviceSerial)

    ; Aufnahme aktivieren.
    ; recordPath muss der LETZTE Parameter sein.
    if (recorderCB.Value)
        config .= " record=1 recordPath=" recordFile
    else
        config .= " record=0"

    if !CaptureIpcConfigure(config)
    {
        TrayTip(
            "Capture-Konfiguration fehlgeschlagen",
            "Der Capture-Service hat die Konfiguration nicht uebernommen."
        )
        return
    }

    ; --------------------------------------------------------
    ; Capture starten
    ; --------------------------------------------------------

    if !CaptureIpcStart()
    {
        SoundBeep(400, 300)
        TrayTip(
            "Capture-Start fehlgeschlagen",
            "Siehe Capture-Service-Fenster fuer Details"
        )
        return
    }

    ; --------------------------------------------------------
    ; Delay
    ; --------------------------------------------------------

    if !CaptureIpcSetDelayFrames(Max(0, currentDelay) * 30)
    {
        TrayTip(
            "Delay konnte nicht gesetzt werden",
            "Der Capture-Service hat den Delay nicht uebernommen."
        )
    }

    ; --------------------------------------------------------
    ; Fenster
    ; --------------------------------------------------------

    CaptureIpcSetWindowMode(
        fullscreenCB.Value ? "fullscreen" : "normal"
    )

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

BuildCaptureConfig(deviceSerial)
{
    global

    args := ""

    if (sourceDDL.Text = "Kamera")
    {
        cameraMap := [
            0,
            2,
            1
        ]

        cameraID := cameraMap[cameraDDL.Value]

        args .= "source=camera "
        args .= "deviceSerial=" deviceSerial " "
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
        args .= "source=display "
        args .= "deviceSerial=" deviceSerial " "
    }

    ; Drehung immer mitschicken: Der Capture-Service merkt sich den letzten
    ; Wert, sonst bliebe nach "Portrait" auch "Landscape" gedreht.
    ; Bei der Bildschirmspiegelung liefert das Handy das Bild bereits aufrecht.
    captureOrientation := 0

    if (sourceDDL.Text = "Kamera")
        captureOrientation := CaptureCameraRotation(
            deviceSerial,
            cameraID,
            orientationDDL.Text = "Portrait"
        )

    args .= " captureOrientation=" captureOrientation

    return args
}


; =========================
; Stop
; ========================= =========================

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
