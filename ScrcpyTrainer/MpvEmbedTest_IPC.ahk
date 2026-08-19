#Requires AutoHotkey v2.0

; ============================================================
; MPV Embed Test v2 - mit IPC-Fernsteuerung
;
; Testet Einbetten (--wid) UND Fernsteuerung per IPC
; (Named Pipe), unabhängig von echten Tastatur-Events an mpv.
;
; Steuerung (nur wenn dieses Fenster aktiv ist):
;   Leertaste   -> Play/Pause
;   . (Punkt)   -> ein Frame vorwärts
;   , (Komma)   -> ein Frame rückwärts
;   Pfeil links -> 5 Sekunden zurück (exakt)
;   Pfeil rechts-> 5 Sekunden vor (exakt)
;
; WICHTIG: Vor dem Start unten anpassen:
;   mpvPath  -> Pfad zu deiner mpv.exe
;   clipPath -> Pfad zu einer session_scrub.mp4 oder einem Clip
; ============================================================

mpvPath := "C:\Users\Manuel\ScrcpyTrainer\MPVPlayer\mpv.exe"
clipPath := "C:\Users\Manuel\ScrcpyTrainer\Sessions\2026-07-26_10-53-32\session_scrub.mp4"
pipeName := "\\.\pipe\mpvtest"


myGui := Gui("+Resize", "MPV Embed Test")

videoArea := myGui.AddText("w800 h450 x0 y0 Background000000 vVideoArea")

myGui.Show("w800 h480")


videoHwnd := videoArea.Hwnd

cmd :=
    '"' mpvPath '"'
    . " --wid=" videoHwnd
    . " --hr-seek=yes"
    . " --keep-open=yes"
    . " --no-border"
    . " --osc=yes"
    . ' --input-ipc-server=' pipeName
    . ' "' clipPath '"'

Run(cmd)


myGui.OnEvent("Size", GuiResize)

GuiResize(thisGui, minMax, w, h)
{
    if(minMax = -1)
        return

    thisGui["VideoArea"].Move(, , w, h)
}


myGui.OnEvent("Close", (*) => ExitApp())


; =========================
; IPC-Befehl an mpv senden
; =========================

SendMpvCommand(jsonCommand)
{
    global pipeName

    try
    {
        pipe := FileOpen(pipeName, "w")

        if(!pipe)
            return

        pipe.Write(jsonCommand "`n")
        pipe.Close()
    }
}


; =========================
; Hotkeys (nur wenn Testfenster aktiv ist)
; =========================

#HotIf WinActive("MPV Embed Test")

Space::SendMpvCommand('{"command": ["cycle", "pause"]}')

.::SendMpvCommand('{"command": ["frame-step"]}')

,::SendMpvCommand('{"command": ["frame-back-step"]}')

Left::SendMpvCommand('{"command": ["seek", -5, "exact"]}')

Right::SendMpvCommand('{"command": ["seek", 5, "exact"]}')

#HotIf
