; ============================================================
; Analyse Container
; ============================================================


analysisPanel := myGui.AddGroupBox(
    "x340 y50 w500 h650",
    "Analyse"
)


analysisPlayerPlaceholder := myGui.AddText(
    "x360 y80 w460 h260 +Border Center",
    "`n`n`n`n`nVideo Player`nPlatzhalter"
)


; --------------------------------------------------------
; Timeline
; (Markerspur y348 h12 liegt direkt ueber dem Slider -
;  die Ticks werden in Player.ahk dynamisch erzeugt)
; --------------------------------------------------------

analysisTimelineSlider := myGui.AddSlider(
    "x356 y362 w468 h26 AltSubmit Range0-1000 ToolTip",
    0
)


analysisTimelineSlider.OnEvent(
    "Change",
    AnalysisTimelineChanged
)


; --------------------------------------------------------
; Player-Steuerung
; --------------------------------------------------------

analysisPlayBtn := myGui.AddButton(
    "x360 y392 w80",
    "Play"
)


analysisPlayBtn.OnEvent(
    "Click",
    PlayerTogglePause
)


analysisStopBtn := myGui.AddButton(
    "x445 y392 w80",
    "Stop"
)


analysisStopBtn.OnEvent(
    "Click",
    PlayerStop
)


analysisFullscreenBtn := myGui.AddButton(
    "x530 y392 w100",
    "Fullscreen"
)


analysisFullscreenBtn.OnEvent(
    "Click",
    PlayerToggleFullscreen
)


analysisTimeText := myGui.AddText(
    "x640 y398 w180 Right",
    "00:00 / 00:00"
)


; --------------------------------------------------------
; Session / Clips / Marker
; --------------------------------------------------------

analysisSessionText := myGui.AddText(
    "x360 y432",
    "Session:"
)


analysisSessionDDL := myGui.AddDropDownList(
    "x430 y428 w360",
    [
        "Session-Auswahl Platzhalter"
    ]
)


analysisSessionDDL.OnEvent(
    "Change",
    AnalysisSessionChanged
)


analysisClipText := myGui.AddText(
    "x360 y470",
    "Clip:"
)


analysisClipLV := myGui.AddListView(
    "x430 y465 w360 h85",
    [
        "Clip"
    ]
)


analysisClipLV.OnEvent(
    "DoubleClick",
    AnalysisClipDoubleClicked
)


analysisMarkerText := myGui.AddText(
    "x360 y562",
    "Marker:"
)


analysisMarkerLV := myGui.AddListView(
    "x430 y560 w360 h85",
    [
        "Zeit"
    ]
)


analysisMarkerLV.OnEvent(
    "DoubleClick",
    AnalysisMarkerDoubleClicked
)


analysisExportBtn := myGui.AddButton(
    "x430 y655 w360",
    "Ausgewählte Marker als Clip(s) exportieren"
)


analysisExportBtn.OnEvent(
    "Click",
    ExportSelectedMarkers
)
