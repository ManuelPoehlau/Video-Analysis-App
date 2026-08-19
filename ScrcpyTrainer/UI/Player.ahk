; ============================================================
; Analyse-Player (mpv, eingebettet)
;
; Bettet mpv per --wid in analysisPlayerPlaceholder ein und
; steuert ihn per IPC (Named Pipe) fern.
;
; WICHTIG: mpvPath muss oben im Hauptscript (Konstanten) gesetzt
; sein, z.B.:
;   mpvPath := "C:\mpv\mpv.exe"
; ============================================================


analysisPlayerLoaded := false
analysisPlayerPipe := "\\.\pipe\scrcpytrainer_mpv"


; =========================
; Player einmalig starten
; (idle, ohne Datei, wartet auf loadfile per IPC)
; =========================

InitAnalysisPlayer()
{
    global analysisPlayerLoaded
    global analysisPlayerPlaceholder
    global analysisPlayerPipe
    global mpvPath

    if(analysisPlayerLoaded)
        return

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
        . " --osc=yes"
        . ' --input-ipc-server=' analysisPlayerPipe

    Run(cmd)

    analysisPlayerLoaded := true
}


; =========================
; Clip in den laufenden Player laden
; (kein Neustart von mpv nötig)
; =========================

LoadClipInPlayer(filePath, startSeconds := "")
{
    global analysisPlayerLoaded

    if(!analysisPlayerLoaded)
        InitAnalysisPlayer()

    ; Backslashes für JSON escapen
    jsonPath := StrReplace(filePath, "\", "\\")

    if(startSeconds = "")
        SendPlayerCommand('{"command": ["loadfile", "' jsonPath '", "replace"]}')
    else
        SendPlayerCommand('{"command": ["loadfile", "' jsonPath '", "replace", {"start": "' startSeconds '"}]}')
}


; =========================
; Beliebigen IPC-Befehl an mpv senden
; =========================

SendPlayerCommand(jsonCommand)
{
    global analysisPlayerPipe

    try
    {
        pipe := FileOpen(analysisPlayerPipe, "w")

        if(!pipe)
            return

        pipe.Write(jsonCommand "`n")
        pipe.Close()
    }
}


; =========================
; Hotkeys (nur im Analyse-Modus, nur wenn Hauptfenster aktiv)
; =========================

PlayerHotkeysActive(*)
{
    global currentMode

    return currentMode = "Analyse" && WinActive("Scrcpy Dart Trainer")
}


#HotIf PlayerHotkeysActive()

Space::SendPlayerCommand('{"command": ["cycle", "pause"]}')

.::SendPlayerCommand('{"command": ["frame-step"]}')

,::SendPlayerCommand('{"command": ["frame-back-step"]}')

Left::SendPlayerCommand('{"command": ["seek", -5, "exact"]}')

Right::SendPlayerCommand('{"command": ["seek", 5, "exact"]}')

#HotIf
