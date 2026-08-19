; ============================================================
; Training Container
; ============================================================


trainingPanel := myGui.AddGroupBox(
    "xm y50 w300 h500",
    "Training"
)



; bestehende Controls bleiben erstmal hier

sourceDDL := myGui.AddDropDownList(
    "x20 y80 w200",
    [
        "Kamera",
        "Bildschirmspiegelung"
    ]
)


cameraDDL := myGui.AddDropDownList(
    "x20 y130 w200",
    [
        "0 - Hauptkamera (Technik)",
        "2 - Weitwinkel (Flugbahn)",
        "1 - Frontkamera"
    ]
)


resolutionDDL := myGui.AddDropDownList(
    "x20 y180 w200",
    [
        "1920x1080",
        "1280x720",
        "640x480"
    ]
)


fpsDDL := myGui.AddDropDownList(
    "x20 y230 w200",
    [
        "120 FPS (test)",
        "60 FPS (test)",
        "30 FPS (Live Feedback)",
        "15 FPS (weniger Last)"
    ]
)


delayEdit := myGui.AddEdit(
    "x20 y280 w100",
    "5"
)


bufferEdit := myGui.AddEdit(
    "x20 y330 w100",
    "3"
)


clipLengthEdit := myGui.AddEdit(
    "x20 y380 w100",
    "20"
)


orientationDDL := myGui.AddDropDownList(
    "x20 y430 w200",
    [
        "Landscape",
        "Portrait"
    ]
)


fullscreenCB := myGui.AddCheckbox(
    "x20 y470",
    "Fullscreen"
)


ontopCB := myGui.AddCheckbox(
    "x20 y500",
    "Always on Top"
)


audioCB := myGui.AddCheckbox(
    "x20 y530",
    "Audio aufnehmen"
)



startBtn := myGui.AddButton(
    "x20 y570 w150",
    "START Feedback"
)


stopBtn := myGui.AddButton(
    "x20 y610 w150",
    "STOP Feedback"
)



sessionMgrBtn := myGui.AddButton(
    "x20 y650 w150",
    "Sessions verwalten"
)



; =========================
; Events
; =========================


startBtn.OnEvent(
    "Click",
    StartScrcpy
)


stopBtn.OnEvent(
    "Click",
    StopScrcpy
)


sessionMgrBtn.OnEvent(
    "Click",
    OpenSessionManager
)



sourceDDL.OnEvent(
    "Change",
    SourceChanged
)

fullscreenCB.OnEvent(
    "Click",
    ToggleFullscreenFromUi
)

ontopCB.OnEvent(
    "Click",
    ToggleAlwaysOnTopFromUi
)



; ============================================================
; Quelle geändert
; ============================================================


SourceChanged(*)
{
    global sourceDDL
    global cameraDDL
    global resolutionDDL


    if(sourceDDL.Text = "Bildschirmspiegelung")
    {
        cameraDDL.Enabled := false
        resolutionDDL.Enabled := false
    }
    else
    {
        cameraDDL.Enabled := true
        resolutionDDL.Enabled := true
    }
}
