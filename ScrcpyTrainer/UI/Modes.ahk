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
    global delayLabel
    global bufferLabel
    global clipLengthLabel
    global orientationDDL
    global fullscreenCB
    global ontopCB
    global audioCB
    global startBtn
    global stopBtn
    global sessionMgrBtn
    global analysisPlayerPlaceholder

    ; Ein aktiver Player-Fullscreen wird beim Moduswechsel beendet
    ExitPlayerFullscreen()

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
    delayLabel.Visible := true
    bufferLabel.Visible := true
    clipLengthLabel.Visible := true
    orientationDDL.Visible := true
    fullscreenCB.Visible := true
    ontopCB.Visible := true
    audioCB.Visible := true
    startBtn.Visible := true
    stopBtn.Visible := true
    sessionMgrBtn.Visible := true

    analysisPlayerPlaceholder.Visible := false

    SetAnalysisControlsVisible(false)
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
    global delayLabel
    global bufferLabel
    global clipLengthLabel
    global orientationDDL
    global fullscreenCB
    global ontopCB
    global audioCB
    global startBtn
    global stopBtn
    global sessionMgrBtn
    global analysisPlayerPlaceholder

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
    delayLabel.Visible := false
    bufferLabel.Visible := false
    clipLengthLabel.Visible := false
    orientationDDL.Visible := false
    fullscreenCB.Visible := false
    ontopCB.Visible := false
    audioCB.Visible := false
    startBtn.Visible := false
    stopBtn.Visible := false
    sessionMgrBtn.Visible := false

    analysisPlayerPlaceholder.Visible := true

    SetAnalysisControlsVisible(true)

    LoadAnalysisSessions()

    InitAnalysisPlayer()
}
