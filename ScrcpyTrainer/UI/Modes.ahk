ShowTrainingMode(*)
{
    global currentMode
    global myGui
    global trainingPanel
    global sourceDDL
    global cameraDDL
    global resolutionDDL
    global fpsDDL
    global delayEdit
    global bufferEdit
    global clipLengthEdit
    global orientationDDL
    global fullscreenCB
    global ontopCB
    global audioCB
    global startBtn
    global stopBtn
    global sessionMgrBtn
    global analysisPanel
    global analysisPlayerPlaceholder
    global analysisSessionText
    global analysisSessionDDL
    global analysisClipText
    global analysisClipLV
    global analysisMarkerText
    global analysisMarkerLV

    currentMode := "Training"

    myGui.Title := "Scrcpy Dart Trainer - Training"

    trainingPanel.Visible := true
    sourceDDL.Visible := true
    cameraDDL.Visible := true
    resolutionDDL.Visible := true
    fpsDDL.Visible := true
    delayEdit.Visible := true
    bufferEdit.Visible := true
    clipLengthEdit.Visible := true
    orientationDDL.Visible := true
    fullscreenCB.Visible := true
    ontopCB.Visible := true
    audioCB.Visible := true
    startBtn.Visible := true
    stopBtn.Visible := true
    sessionMgrBtn.Visible := true

    analysisPanel.Visible := false
    analysisPlayerPlaceholder.Visible := false
    analysisSessionText.Visible := false
    analysisSessionDDL.Visible := false
    analysisClipText.Visible := false
    analysisClipLV.Visible := false
    analysisMarkerText.Visible := false
    analysisMarkerLV.Visible := false
}



ShowAnalysisMode(*)
{
    global currentMode
    global myGui
    global trainingPanel
    global sourceDDL
    global cameraDDL
    global resolutionDDL
    global fpsDDL
    global delayEdit
    global bufferEdit
    global clipLengthEdit
    global orientationDDL
    global fullscreenCB
    global ontopCB
    global audioCB
    global startBtn
    global stopBtn
    global sessionMgrBtn
    global analysisPanel
    global analysisPlayerPlaceholder
    global analysisSessionText
    global analysisSessionDDL
    global analysisClipText
    global analysisClipLV
    global analysisMarkerText
    global analysisMarkerLV

    currentMode := "Analyse"

    myGui.Title := "Scrcpy Dart Trainer - Analyse"

    trainingPanel.Visible := false
    sourceDDL.Visible := false
    cameraDDL.Visible := false
    resolutionDDL.Visible := false
    fpsDDL.Visible := false
    delayEdit.Visible := false
    bufferEdit.Visible := false
    clipLengthEdit.Visible := false
    orientationDDL.Visible := false
    fullscreenCB.Visible := false
    ontopCB.Visible := false
    audioCB.Visible := false
    startBtn.Visible := false
    stopBtn.Visible := false
    sessionMgrBtn.Visible := false

    analysisPanel.Visible := true
    analysisPlayerPlaceholder.Visible := true
    analysisSessionText.Visible := true
    analysisSessionDDL.Visible := true
    analysisClipText.Visible := true
    analysisClipLV.Visible := true
    analysisMarkerText.Visible := true
    analysisMarkerLV.Visible := true

    LoadAnalysisSessions()

    InitAnalysisPlayer()
}
