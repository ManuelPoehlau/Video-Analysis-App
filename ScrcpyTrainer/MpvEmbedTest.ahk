#Requires AutoHotkey v2.0

; ============================================================
; MPV Embed Test
;
; Testet NUR, ob sich mpv per --wid in ein eigenes
; Fenster/Steuerelement einbetten lässt.
; Noch keine Fernsteuerung (IPC), noch keine Integration
; ins eigentliche Trainer-Tool.
;
; WICHTIG: Vor dem Start unten anpassen:
;   mpvPath  -> Pfad zu deiner mpv.exe
;   clipPath -> Pfad zu einer session_scrub.mp4 oder einem Clip
; ============================================================

mpvPath := "C:\Users\Manuel\ScrcpyTrainer\MPVPlayer\mpv.exe"
clipPath := "C:\Users\Manuel\ScrcpyTrainer\Sessions\2026-07-26_10-53-32\session_scrub.mp4"


myGui := Gui("+Resize", "MPV Embed Test")

; Platzhalter-Fläche, in die mpv sein Bild rendern soll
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
    . ' "' clipPath '"'

Run(cmd)


; Fenstergröße mit anpassen, damit die Videofläche mitwächst
myGui.OnEvent("Size", GuiResize)

GuiResize(thisGui, minMax, w, h)
{
    if(minMax = -1) ; minimiert -> nichts tun
        return

    thisGui["VideoArea"].Move(, , w, h)
}


myGui.OnEvent("Close", (*) => ExitApp())
