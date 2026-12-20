; ============================================================
; Training Container
; ============================================================

trainingPanel := myGui.AddGroupBox(
    "xm y50 w300 h500",
    "Training"
)


; ============================================================
; Quelle
; ============================================================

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

delayLabel := myGui.AddText(
    "x125 y283 w170",
    "Verzögerung (s)"
)


bufferEdit := myGui.AddEdit(
    "x20 y330 w100",
    "3"
)

bufferLabel := myGui.AddText(
    "x125 y333 w170",
    "Vorlauf vor Marker (s)"
)


clipLengthEdit := myGui.AddEdit(
    "x20 y380 w100",
    "20"
)

clipLengthLabel := myGui.AddText(
    "x125 y383 w170",
    "Cliplänge (s)"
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


recorderCB := myGui.AddCheckbox(
    "x20 y560",
    "Session Recorder"
)


; ============================================================
; Verbindung
; ============================================================

wifiBtn := myGui.AddButton(
    "x20 y600 w150",
    "WLAN verbinden"
)

wifiStatus := myGui.AddText(
    "x180 y604 w110",
    "Nicht verbunden"
)


; ============================================================
; Start / Stop
; ============================================================

startBtn := myGui.AddButton(
    "x20 y640 w150",
    "START Feedback"
)


stopBtn := myGui.AddButton(
    "x20 y680 w150",
    "STOP Feedback"
)


sessionMgrBtn := myGui.AddButton(
    "x20 y720 w150",
    "Sessions verwalten"
)


; ============================================================
; Events
; ============================================================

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


wifiBtn.OnEvent(
    "Click",
    ConnectTrainingWifi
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
; WLAN
; ============================================================

ConnectTrainingWifi(*)
{
    global wifiStatus

    wifiStatus.Text := "Suche ..."

    if CaptureIpcConnectWifi()
    {
        wifiStatus.Text := CaptureAdbWifiStatus()
    }
    else
    {
        wifiStatus.Text := "Nicht gefunden"
    }
}


; ============================================================
; Quelle geändert
; ============================================================

SourceChanged(*)
{
    global sourceDDL
    global cameraDDL
    global resolutionDDL

    if (sourceDDL.Text = "Bildschirmspiegelung")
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