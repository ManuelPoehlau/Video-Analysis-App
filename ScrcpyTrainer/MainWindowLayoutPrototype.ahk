#Requires AutoHotkey v2.0

; ============================================================
; Hauptfenster-Layout Prototyp
;
; Testet NUR das Layout-Grundgerüst:
; - Video (mpv, eingebettet) füllt das Hauptfenster
; - Settings-Bar ein-/ausklappbar
; - Bar-Position wählbar (Links/Rechts/Oben/Unten)
; - Fenstergröße/-position + Bar-Einstellungen werden
;   gespeichert und beim nächsten Start wiederhergestellt
;
; Die eigentlichen Trainer-Einstellungen (Delay, Bedienpuffer,
; Checkboxen etc.) sind hier NOCH NICHT eingebaut - das ist
; ein separater nächster Schritt, nachdem das Layout steht.
;
; WICHTIG: Vor dem Start unten anpassen:
;   mpvPath  -> Pfad zu deiner mpv.exe
;   clipPath -> Pfad zu einer session_scrub.mp4 oder einem Clip
; ============================================================

mpvPath := "C:\Users\Manuel\ScrcpyTrainer\MPVPlayer\mpv.exe"
clipPath := "C:\Users\Manuel\ScrcpyTrainer\Sessions\2026-07-26_10-53-32\session_scrub.mp4"
pipeName := "\\.\pipe\mpvmain"

iniFile := A_ScriptDir "\LayoutPrototype.ini"

barSize := 260        ; Breite (links/rechts) bzw. Höhe (oben/unten) der Bar
barVisible := true
barPosition := "Right" ; Left / Right / Top / Bottom


; =========================
; Gespeicherte Fenster-/Bar-Einstellungen laden
; =========================

winX := IniRead(iniFile, "Window", "X", "")
winY := IniRead(iniFile, "Window", "Y", "")
winW := IniRead(iniFile, "Window", "W", 1200)
winH := IniRead(iniFile, "Window", "H", 800)
winMaximized := IniRead(iniFile, "Window", "Maximized", 1)

barVisible := IniRead(iniFile, "Bar", "Visible", 1)
barPosition := IniRead(iniFile, "Bar", "Position", "Right")


; =========================
; GUI aufbauen
; =========================

myGui := Gui("+Resize", "Scrcpy Dart Trainer")

videoArea := myGui.AddText("Background000000 vVideoArea")

settingsBar := myGui.AddGroupBox("vSettingsBar", "Einstellungen")

toggleBtn := myGui.AddButton("vToggleBtn w30 h30", barVisible ? "▶" : "◀")

positionText := myGui.AddText("vPositionText", "Bar-Position:")

chooseNum :=
    barPosition = "Left" ? 1
    : barPosition = "Right" ? 2
    : barPosition = "Top" ? 3
    : 4

positionDDL := myGui.AddDropDownList(
    "vPositionDDL Choose" chooseNum,
    ["Links", "Rechts", "Oben", "Unten"]
)

placeholderText := myGui.AddText(
    "vPlaceholderText",
    "Hier kommen später die`nTrainer-Einstellungen rein`n(Delay, Bedienpuffer,`nAudio, Checkboxen, ...)"
)


; =========================
; Fenster anzeigen (Position/Größe/Maximiert wiederherstellen)
; =========================

if(winX != "" && winY != "")
    myGui.Show("x" winX " y" winY " w" winW " h" winH)
else
    myGui.Show("w" winW " h" winH)

if(winMaximized = 1)
    WinMaximize(myGui.Hwnd)


ApplyLayout()


; =========================
; mpv einbetten
; =========================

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


; =========================
; Events
; =========================

myGui.OnEvent("Size", (thisGui, minMax, w, h) => ApplyLayout())

toggleBtn.OnEvent("Click", ToggleBar)

positionDDL.OnEvent("Change", ChangeBarPosition)

myGui.OnEvent("Close", SaveAndExit)


; =========================
; Layout berechnen und anwenden
; =========================

ApplyLayout(*)
{
    global myGui, videoArea, settingsBar, toggleBtn, barSize, barVisible, barPosition
    global positionText, positionDDL, placeholderText

    myGui.GetClientPos(, , &winW, &winH)

    effectiveBarSize := barVisible ? barSize : 0

    if(barPosition = "Left")
    {
        videoArea.Move(effectiveBarSize, 0, winW - effectiveBarSize, winH)
        settingsBar.Move(0, 0, barSize, winH)
        toggleBtn.Move(effectiveBarSize, 0)
    }
    else if(barPosition = "Right")
    {
        videoArea.Move(0, 0, winW - effectiveBarSize, winH)
        settingsBar.Move(winW - barSize, 0, barSize, winH)
        toggleBtn.Move(winW - effectiveBarSize - 30, 0)
    }
    else if(barPosition = "Top")
    {
        videoArea.Move(0, effectiveBarSize, winW, winH - effectiveBarSize)
        settingsBar.Move(0, 0, winW, barSize)
        toggleBtn.Move(0, effectiveBarSize)
    }
    else ; Bottom
    {
        videoArea.Move(0, 0, winW, winH - effectiveBarSize)
        settingsBar.Move(0, winH - barSize, winW, barSize)
        toggleBtn.Move(0, winH - effectiveBarSize - 30)
    }

    settingsBar.Visible := barVisible
    positionText.Visible := barVisible
    positionDDL.Visible := barVisible
    placeholderText.Visible := barVisible

    if(barVisible)
    {
        if(barPosition = "Top" || barPosition = "Bottom")
        {
            positionText.Move(10, 30)
            positionDDL.Move(120, 27)
            placeholderText.Move(10, 60)
        }
        else
        {
            positionText.Move(10, 30)
            positionDDL.Move(10, 50)
            placeholderText.Move(10, 90)
        }
    }
}


ToggleBar(p1 := "", p2 := "")
{
    global barVisible, toggleBtn

    barVisible := !barVisible

    toggleBtn.Text := barVisible ? "▶" : "◀"

    ApplyLayout()
}


ChangeBarPosition(p1 := "", p2 := "")
{
    global barPosition, positionDDL

    map := Map(1, "Left", 2, "Right", 3, "Top", 4, "Bottom")

    barPosition := map[positionDDL.Value]

    ApplyLayout()
}


; =========================
; Fenster-/Bar-Einstellungen speichern
; =========================

SaveAndExit(*)
{
    global myGui, iniFile, barVisible, barPosition

    minMax := WinGetMinMax(myGui.Hwnd)

    if(minMax = 1)
    {
        IniWrite(1, iniFile, "Window", "Maximized")
    }
    else
    {
        myGui.GetPos(&x, &y, &w, &h)

        IniWrite(0, iniFile, "Window", "Maximized")
        IniWrite(x, iniFile, "Window", "X")
        IniWrite(y, iniFile, "Window", "Y")
        IniWrite(w, iniFile, "Window", "W")
        IniWrite(h, iniFile, "Window", "H")
    }

    IniWrite(barVisible ? 1 : 0, iniFile, "Bar", "Visible")
    IniWrite(barPosition, iniFile, "Bar", "Position")

    ExitApp()
}
