; ============================================================
; Analyse-Player (mpv, eingebettet)
;
; Bettet mpv per --wid in analysisPlayerPlaceholder ein und
; steuert ihn per IPC (Named Pipe) fern.
;
; Die IPC-Verbindung ist bidirektional: eine persistente Pipe
; (CreateFile) sendet Kommandos und empfaengt mpv-Events.
; Per observe_property werden time-pos, duration, pause und
; eof-reached beobachtet; ein 100-ms-Timer liest die Events
; nicht-blockierend (PeekNamedPipe) und aktualisiert Timeline,
; Zeitanzeige und Play/Pause-Button.
;
; WICHTIG: mpvPath muss oben im Hauptscript (Konstanten) gesetzt
; sein, z.B.:
;   mpvPath := "C:\mpv\mpv.exe"
; ============================================================


analysisPlayerPipe := "\\.\pipe\scrcpytrainer_mpv"

analysisPlayerPid := 0
analysisPlayerIpcHandle := 0
analysisPlayerIpcBuffer := ""
analysisPlayerConnectTries := 0

analysisPlayerLoadedPath := ""
analysisPlayerDuration := 0.0
analysisPlayerPosition := 0.0
analysisPlayerPaused := true

analysisPlayerLastUserSeekTick := 0
analysisPlayerFullscreen := false

analysisPlayerSavedPlaceholderPos := ""

analysisTimelineMarkerCtrls := []

; Marker-Eventzeiten (Sekunden im Video) - werden von
; Core\Analysis.ahk beim Laden der Marker gefuellt.
analysisMarkerEventTimes := []


OnExit(AnalysisPlayerOnExit)


; =========================
; Player einmalig starten
; (idle, ohne Datei, wartet auf loadfile per IPC)
;
; Wird bei jedem Wechsel in den Analyse-Modus aufgerufen:
; laeuft der mpv-Prozess noch, wird er wiederverwendet -
; es wird nie ein zweiter Prozess gestartet.
; =========================

InitAnalysisPlayer()
{
    global analysisPlayerPid
    global analysisPlayerPlaceholder
    global analysisPlayerPipe
    global analysisPlayerIpcHandle
    global analysisPlayerConnectTries
    global mpvPath

    ; Laufender mpv-Prozess wird wiederverwendet
    if(analysisPlayerPid && ProcessExist(analysisPlayerPid))
    {
        if(!analysisPlayerIpcHandle)
        {
            analysisPlayerConnectTries := 0
            SetTimer(AnalysisPlayerTryConnect, 250)
        }
        return
    }

    ; Prozess ist weg -> Zustand zuruecksetzen und neu starten
    AnalysisPlayerDisconnect()
    analysisPlayerPid := 0

    if(!FileExist(mpvPath))
    {
        MsgBox("mpv.exe wurde nicht gefunden unter:`n" mpvPath "`n`nBitte mpvPath im Hauptscript anpassen.")
        return
    }

    playerHwnd := analysisPlayerPlaceholder.Hwnd

    cmd :=
        '"' mpvPath '"'
        . " --wid=" playerHwnd
        . " --idle=yes"
        . " --hr-seek=yes"
        . " --keep-open=yes"
        . " --no-border"
        . " --osc=no"
        . " --pause"
        . " --force-window=yes"
        . ' --input-ipc-server=' analysisPlayerPipe

    Run(cmd, , , &mpvPid)

    analysisPlayerPid := mpvPid

    ; Pipe steht erst kurz nach dem mpv-Start bereit -> Verbindungs-
    ; versuche per Timer, bis CreateFile gelingt.
    analysisPlayerConnectTries := 0
    SetTimer(AnalysisPlayerTryConnect, 250)
}


; =========================
; IPC-Verbindung aufbauen (persistente Pipe, lesen+schreiben)
; =========================

AnalysisPlayerTryConnect()
{
    global analysisPlayerPipe
    global analysisPlayerIpcHandle
    global analysisPlayerConnectTries
    global analysisPlayerPid

    if(analysisPlayerIpcHandle)
    {
        SetTimer(AnalysisPlayerTryConnect, 0)
        return
    }

    analysisPlayerConnectTries += 1

    ; Nach ~10 s aufgeben (mpv startet nicht / Pipe kommt nie)
    if(analysisPlayerConnectTries > 40 || (analysisPlayerPid && !ProcessExist(analysisPlayerPid)))
    {
        SetTimer(AnalysisPlayerTryConnect, 0)
        return
    }

    ; GENERIC_READ | GENERIC_WRITE, OPEN_EXISTING
    h := DllCall(
        "CreateFile",
        "str", analysisPlayerPipe,
        "uint", 0xC0000000,
        "uint", 0,
        "ptr", 0,
        "uint", 3,
        "uint", 0,
        "ptr", 0,
        "ptr"
    )

    if(h = -1 || h = 0)
        return

    analysisPlayerIpcHandle := h

    SetTimer(AnalysisPlayerTryConnect, 0)

    ; Eigenschaften beobachten: mpv schickt ab jetzt bei jeder
    ; Aenderung ein property-change-Event durch die Pipe.
    AnalysisPlayerIpcSend('{"command": ["observe_property", 1, "time-pos"]}')
    AnalysisPlayerIpcSend('{"command": ["observe_property", 2, "duration"]}')
    AnalysisPlayerIpcSend('{"command": ["observe_property", 3, "pause"]}')
    AnalysisPlayerIpcSend('{"command": ["observe_property", 4, "eof-reached"]}')

    SetTimer(AnalysisPlayerPoll, 100)
}


AnalysisPlayerDisconnect()
{
    global analysisPlayerIpcHandle
    global analysisPlayerIpcBuffer

    SetTimer(AnalysisPlayerPoll, 0)
    SetTimer(AnalysisPlayerTryConnect, 0)

    if(analysisPlayerIpcHandle)
    {
        DllCall("CloseHandle", "ptr", analysisPlayerIpcHandle)
        analysisPlayerIpcHandle := 0
    }

    analysisPlayerIpcBuffer := ""
}


; =========================
; Kommando an mpv senden (persistente Pipe)
; =========================

AnalysisPlayerIpcSend(jsonCommand)
{
    global analysisPlayerIpcHandle

    if(!analysisPlayerIpcHandle)
        return false

    line := jsonCommand "`n"

    size := StrPut(line, "UTF-8") - 1
    buf := Buffer(size + 1)
    StrPut(line, buf, "UTF-8")

    written := 0

    ok := DllCall(
        "WriteFile",
        "ptr", analysisPlayerIpcHandle,
        "ptr", buf,
        "uint", size,
        "uint*", &written,
        "ptr", 0
    )

    if(!ok)
    {
        AnalysisPlayerHandleBrokenPipe()
        return false
    }

    return true
}


; Kompatibilitaets-Wrapper (Hotkeys, alte Aufrufer)
SendPlayerCommand(jsonCommand)
{
    AnalysisPlayerIpcSend(jsonCommand)
}


; Pipe kaputt: Verbindung schliessen und - falls mpv noch
; laeuft - neu verbinden, sonst beim naechsten Init neu starten.
AnalysisPlayerHandleBrokenPipe()
{
    global analysisPlayerPid
    global analysisPlayerConnectTries

    AnalysisPlayerDisconnect()

    if(analysisPlayerPid && ProcessExist(analysisPlayerPid))
    {
        analysisPlayerConnectTries := 0
        SetTimer(AnalysisPlayerTryConnect, 250)
    }
    else
    {
        analysisPlayerPid := 0
    }
}


; =========================
; mpv-Events lesen (nicht-blockierend) und verarbeiten
; =========================

AnalysisPlayerPoll()
{
    global analysisPlayerIpcHandle
    global analysisPlayerIpcBuffer
    global analysisPlayerPid

    if(!analysisPlayerIpcHandle)
    {
        SetTimer(AnalysisPlayerPoll, 0)
        return
    }

    avail := 0

    ok := DllCall(
        "PeekNamedPipe",
        "ptr", analysisPlayerIpcHandle,
        "ptr", 0,
        "uint", 0,
        "ptr", 0,
        "uint*", &avail,
        "ptr", 0
    )

    if(!ok)
    {
        AnalysisPlayerHandleBrokenPipe()
        return
    }

    if(avail = 0)
        return

    buf := Buffer(avail)
    bytesRead := 0

    ok := DllCall(
        "ReadFile",
        "ptr", analysisPlayerIpcHandle,
        "ptr", buf,
        "uint", avail,
        "uint*", &bytesRead,
        "ptr", 0
    )

    if(!ok || bytesRead = 0)
    {
        AnalysisPlayerHandleBrokenPipe()
        return
    }

    analysisPlayerIpcBuffer .= StrGet(buf, bytesRead, "UTF-8")

    ; Vollstaendige Zeilen abarbeiten, Rest im Buffer lassen
    while(pos := InStr(analysisPlayerIpcBuffer, "`n"))
    {
        line := SubStr(analysisPlayerIpcBuffer, 1, pos - 1)
        analysisPlayerIpcBuffer := SubStr(analysisPlayerIpcBuffer, pos + 1)

        line := Trim(line, "`r`n ")

        if(line != "")
            AnalysisPlayerHandleEvent(line)
    }
}


AnalysisPlayerHandleEvent(line)
{
    global analysisPlayerDuration
    global analysisPlayerPosition
    global analysisPlayerPaused

    if(!InStr(line, '"property-change"'))
        return

    if(!RegExMatch(line, '"name"\s*:\s*"([^"]+)"', &nameMatch))
        return

    propName := nameMatch[1]

    hasData := RegExMatch(line, '"data"\s*:\s*(-?[\d.]+|true|false)', &dataMatch)

    switch propName
    {
        case "time-pos":
            if(hasData)
                analysisPlayerPosition := Number(dataMatch[1])

        case "duration":
            if(hasData)
            {
                newDuration := Number(dataMatch[1])

                if(newDuration != analysisPlayerDuration)
                {
                    analysisPlayerDuration := newDuration
                    UpdateAnalysisTimelineMarkers()
                }
            }

        case "pause":
            if(hasData)
                analysisPlayerPaused := (dataMatch[1] = "true")

        case "eof-reached":
            if(hasData && dataMatch[1] = "true")
                analysisPlayerPosition := analysisPlayerDuration
    }

    UpdateAnalysisPlayerUi()
}


; =========================
; UI aktualisieren (Zeitanzeige, Slider, Play/Pause-Button)
; =========================

UpdateAnalysisPlayerUi()
{
    global analysisPlayerPosition
    global analysisPlayerDuration
    global analysisPlayerPaused
    global analysisPlayerLastUserSeekTick
    global analysisTimeText
    global analysisTimelineSlider
    global analysisPlayBtn

    analysisTimeText.Value :=
        FormatPlayerTime(analysisPlayerPosition)
        . " / "
        . FormatPlayerTime(analysisPlayerDuration)

    analysisPlayBtn.Text := analysisPlayerPaused ? "Play" : "Pause"

    ; Waehrend/kurz nach einem Nutzer-Seek den Slider nicht
    ; zuruecksetzen (verhindert Springen beim Scrubben)
    if(analysisPlayerDuration > 0
        && (A_TickCount - analysisPlayerLastUserSeekTick) > 500)
    {
        analysisTimelineSlider.Value :=
            Round(analysisPlayerPosition / analysisPlayerDuration * 1000)
    }
}


FormatPlayerTime(seconds)
{
    if(!IsNumber(seconds) || seconds < 0)
        seconds := 0

    total := Floor(seconds)

    mins := total // 60
    secs := Mod(total, 60)

    return Format("{:02}:{:02}", mins, secs)
}


; =========================
; Video laden / steuern
; =========================

; Laedt eine Videodatei in den laufenden Player (mpv-Prozess wird
; wiederverwendet, loadfile ersetzt nur die Datei). Ist die Datei
; bereits geladen, wird nur gesprungen statt neu geladen.
PlayerLoadVideo(filePath, startSeconds := "", startPaused := true)
{
    global analysisPlayerLoadedPath
    global analysisPlayerDuration
    global analysisPlayerPosition

    InitAnalysisPlayer()

    ; Datei ist schon geladen -> nur springen statt neu laden
    if(filePath = analysisPlayerLoadedPath && analysisPlayerDuration > 0)
    {
        if(startSeconds != "")
            PlayerSeek(startSeconds)

        if(!startPaused)
            AnalysisPlayerIpcSend('{"command": ["set_property", "pause", false]}')

        return
    }

    analysisPlayerLoadedPath := filePath
    analysisPlayerDuration := 0.0
    analysisPlayerPosition := 0.0

    ; Backslashes fuer JSON escapen
    jsonPath := StrReplace(filePath, "\", "\\")

    AnalysisPlayerIpcSend('{"command": ["set_property", "pause", ' (startPaused ? "true" : "false") ']}')

    if(startSeconds = "")
        AnalysisPlayerIpcSend('{"command": ["loadfile", "' jsonPath '", "replace"]}')
    else
        AnalysisPlayerIpcSend('{"command": ["loadfile", "' jsonPath '", "replace", {"start": "' startSeconds '"}]}')

    UpdateAnalysisTimelineMarkers()
}


; Kompatibilitaets-Wrapper (alte Aufrufer laden + spielen ab)
LoadClipInPlayer(filePath, startSeconds := "")
{
    PlayerLoadVideo(filePath, startSeconds, false)
}


PlayerSeek(seconds)
{
    global analysisPlayerPosition
    global analysisPlayerLastUserSeekTick

    if(seconds < 0)
        seconds := 0

    AnalysisPlayerIpcSend('{"command": ["seek", ' Format("{:.3f}", seconds) ', "absolute+exact"]}')

    analysisPlayerPosition := seconds
    analysisPlayerLastUserSeekTick := A_TickCount

    UpdateAnalysisPlayerUi()
}


PlayerTogglePause(*)
{
    AnalysisPlayerIpcSend('{"command": ["cycle", "pause"]}')
}


; Stop = an den Anfang zurueck und pausieren (Datei bleibt geladen)
PlayerStop(*)
{
    AnalysisPlayerIpcSend('{"command": ["set_property", "pause", true]}')
    PlayerSeek(0)
}


; =========================
; Timeline (frei scrubbbar)
; =========================

AnalysisTimelineChanged(ctrl, info)
{
    global analysisPlayerDuration

    if(analysisPlayerDuration <= 0)
        return

    targetTime := analysisPlayerDuration * ctrl.Value / 1000

    PlayerSeek(targetTime)
}


; =========================
; Marker auf der Timeline
;
; Fuer jede Marker-Eventzeit wird ein kleiner klickbarer Strich
; oberhalb des Sliders positioniert. Die Controls werden in einem
; Pool wiederverwendet (AHK v2 kann Controls nicht zerstoeren).
; =========================

UpdateAnalysisTimelineMarkers()
{
    global myGui
    global analysisMarkerEventTimes
    global analysisTimelineMarkerCtrls
    global analysisPlayerDuration
    global analysisPlayerFullscreen
    global currentMode

    ; Geometrie der Markerspur (muss zum Slider in AnalysisUI.ahk passen)
    stripX := 368
    stripY := 348
    stripW := 444
    tickW := 5
    tickH := 12

    visibleCount := 0

    if(analysisPlayerDuration > 0
        && currentMode = "Analyse"
        && !analysisPlayerFullscreen)
    {
        for index, eventTime in analysisMarkerEventTimes
        {
            if(eventTime > analysisPlayerDuration)
                continue

            visibleCount += 1

            tickX := stripX + Round(eventTime / analysisPlayerDuration * (stripW - tickW))

            if(analysisTimelineMarkerCtrls.Length < visibleCount)
            {
                tick := myGui.AddText(
                    "x" tickX " y" stripY " w" tickW " h" tickH " BackgroundE05548",
                    ""
                )

                tick.OnEvent("Click", AnalysisTimelineMarkerClicked)

                analysisTimelineMarkerCtrls.Push(tick)
            }
            else
            {
                tick := analysisTimelineMarkerCtrls[visibleCount]
                tick.Move(tickX, stripY, tickW, tickH)
                tick.Visible := true
            }

            ; Eventzeit am Control merken (fuer den Klick-Handler)
            tick.MarkerEventTime := eventTime
        }
    }

    ; Ueberzaehlige Ticks aus dem Pool verstecken
    idx := visibleCount + 1

    while(idx <= analysisTimelineMarkerCtrls.Length)
    {
        analysisTimelineMarkerCtrls[idx].Visible := false
        idx += 1
    }
}


AnalysisTimelineMarkerClicked(ctrl, info)
{
    PlayerSeek(ctrl.MarkerEventTime)
}


SetAnalysisTimelineMarkersVisible(visible)
{
    global analysisTimelineMarkerCtrls

    if(visible)
    {
        UpdateAnalysisTimelineMarkers()
        return
    }

    for index, tick in analysisTimelineMarkerCtrls
        tick.Visible := false
}


; =========================
; Naechster/vorheriger Marker (Vorbereitung)
;
; direction = +1 -> naechster Marker nach der aktuellen Position
; direction = -1 -> vorheriger Marker vor der aktuellen Position
; =========================

JumpToAdjacentMarker(direction)
{
    global analysisMarkerEventTimes
    global analysisPlayerPosition

    if(analysisMarkerEventTimes.Length = 0)
        return

    ; Sortierte Kopie der Eventzeiten
    sorted := []

    for index, t in analysisMarkerEventTimes
        sorted.Push(t)

    n := sorted.Length

    Loop n - 1
    {
        i := A_Index

        Loop n - i
        {
            j := A_Index

            if(sorted[j] > sorted[j + 1])
            {
                tmp := sorted[j]
                sorted[j] := sorted[j + 1]
                sorted[j + 1] := tmp
            }
        }
    }

    ; 0.5 s Toleranz, damit wiederholtes "vorheriger" nicht auf
    ; dem gerade angesprungenen Marker haengen bleibt
    if(direction > 0)
    {
        for index, t in sorted
        {
            if(t > analysisPlayerPosition + 0.5)
            {
                PlayerSeek(t)
                return
            }
        }
    }
    else
    {
        idx := sorted.Length

        while(idx >= 1)
        {
            if(sorted[idx] < analysisPlayerPosition - 0.5)
            {
                PlayerSeek(sorted[idx])
                return
            }

            idx -= 1
        }
    }
}


; =========================
; Fullscreen (app-seitig)
;
; mpv-eigenes Fullscreen funktioniert mit --wid nicht zuverlaessig.
; Stattdessen: Hauptfenster maximieren, alle anderen Controls
; verstecken und die Videoflaeche auf die gesamte Clientflaeche
; ziehen. Esc (oder der Button) stellt das Layout wieder her.
; =========================

PlayerToggleFullscreen(*)
{
    global analysisPlayerFullscreen

    if(analysisPlayerFullscreen)
        ExitPlayerFullscreen()
    else
        EnterPlayerFullscreen()
}


EnterPlayerFullscreen()
{
    global myGui
    global analysisPlayerFullscreen
    global analysisPlayerPlaceholder
    global analysisPlayerSavedPlaceholderPos
    global trainingBtn
    global analysisBtn

    if(analysisPlayerFullscreen)
        return

    analysisPlayerFullscreen := true

    ; Aktuelle Position der Videoflaeche merken
    analysisPlayerPlaceholder.GetPos(&px, &py, &pw, &ph)

    analysisPlayerSavedPlaceholderPos := {x: px, y: py, w: pw, h: ph}

    trainingBtn.Visible := false
    analysisBtn.Visible := false

    SetAnalysisControlsVisible(false)

    WinMaximize("ahk_id " myGui.Hwnd)

    ; Videoflaeche auf die gesamte Clientflaeche ziehen
    DllCall("GetClientRect", "ptr", myGui.Hwnd, "ptr", rect := Buffer(16))

    clientW := NumGet(rect, 8, "int")
    clientH := NumGet(rect, 12, "int")

    analysisPlayerPlaceholder.Move(0, 0, clientW, clientH)
}


ExitPlayerFullscreen()
{
    global myGui
    global analysisPlayerFullscreen
    global analysisPlayerPlaceholder
    global analysisPlayerSavedPlaceholderPos
    global trainingBtn
    global analysisBtn

    if(!analysisPlayerFullscreen)
        return

    analysisPlayerFullscreen := false

    WinRestore("ahk_id " myGui.Hwnd)

    if(IsObject(analysisPlayerSavedPlaceholderPos))
    {
        analysisPlayerPlaceholder.Move(
            analysisPlayerSavedPlaceholderPos.x,
            analysisPlayerSavedPlaceholderPos.y,
            analysisPlayerSavedPlaceholderPos.w,
            analysisPlayerSavedPlaceholderPos.h
        )
    }

    trainingBtn.Visible := true
    analysisBtn.Visible := true

    SetAnalysisControlsVisible(true)
}


; Sichtbarkeit aller Analyse-Controls ausser der Videoflaeche
; (fuer Fullscreen und den Moduswechsel in Modes.ahk)
SetAnalysisControlsVisible(visible)
{
    global analysisPanel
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

    analysisPanel.Visible := visible
    analysisSessionText.Visible := visible
    analysisSessionDDL.Visible := visible
    analysisClipText.Visible := visible
    analysisClipLV.Visible := visible
    analysisMarkerText.Visible := visible
    analysisMarkerLV.Visible := visible
    analysisExportBtn.Visible := visible
    analysisTimelineSlider.Visible := visible
    analysisPlayBtn.Visible := visible
    analysisStopBtn.Visible := visible
    analysisFullscreenBtn.Visible := visible
    analysisTimeText.Visible := visible

    SetAnalysisTimelineMarkersVisible(visible)
}


; =========================
; Aufraeumen beim Beenden
; (verhindert verwaiste mpv-Prozesse)
; =========================

AnalysisPlayerOnExit(reason, code)
{
    global analysisPlayerPid

    if(analysisPlayerPid && ProcessExist(analysisPlayerPid))
    {
        AnalysisPlayerIpcSend('{"command": ["quit"]}')

        ProcessWaitClose(analysisPlayerPid, 2)

        if(ProcessExist(analysisPlayerPid))
            ProcessClose(analysisPlayerPid)
    }

    AnalysisPlayerDisconnect()

    return 0
}


; =========================
; Hotkeys (nur im Analyse-Modus, nur wenn Hauptfenster aktiv)
; =========================

PlayerHotkeysActive(*)
{
    global currentMode

    return currentMode = "Analyse" && WinActive("Scrcpy Dart Trainer")
}


PlayerFullscreenActive(*)
{
    global analysisPlayerFullscreen

    return PlayerHotkeysActive() && analysisPlayerFullscreen
}


#HotIf PlayerHotkeysActive()

Space::PlayerTogglePause()

.::SendPlayerCommand('{"command": ["frame-step"]}')

,::SendPlayerCommand('{"command": ["frame-back-step"]}')

Left::SendPlayerCommand('{"command": ["seek", -5, "exact"]}')

Right::SendPlayerCommand('{"command": ["seek", 5, "exact"]}')

#HotIf

#HotIf PlayerFullscreenActive()

Esc::ExitPlayerFullscreen()

#HotIf
