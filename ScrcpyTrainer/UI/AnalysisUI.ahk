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


analysisSessionText := myGui.AddText(
    "x360 y365",
    "Session:"
)


analysisSessionDDL := myGui.AddDropDownList(
    "x430 y360 w360",
    [
        "Session-Auswahl Platzhalter"
    ]
)


analysisSessionDDL.OnEvent(
    "Change",
    AnalysisSessionChanged
)


analysisClipText := myGui.AddText(
    "x360 y410",
    "Clip:"
)


analysisClipLV := myGui.AddListView(
    "x430 y405 w360 h100",
    [
        "Clip"
    ]
)


analysisClipLV.OnEvent(
    "DoubleClick",
    AnalysisClipDoubleClicked
)


analysisMarkerText := myGui.AddText(
    "x360 y530",
    "Marker:"
)


analysisMarkerLV := myGui.AddListView(
    "x430 y525 w360 h100",
    [
        "Zeit"
    ]
)


analysisMarkerLV.OnEvent(
    "DoubleClick",
    AnalysisMarkerDoubleClicked
)


analysisExportBtn := myGui.AddButton(
    "x430 y630 w360",
    "Ausgewählte Marker als Clip(s) exportieren"
)


analysisExportBtn.OnEvent(
    "Click",
    ExportSelectedMarkers
)
