#Requires AutoHotkey v2.0
#SingleInstance Force


; ============================================================
; Scrcpy Dart Trainer
; Version 0.4
;
; Änderungen:
; - Aufnahme integriert
; - F9 Clip speichern
; - 20 Sekunden Clips
; - automatische Ordner
;
; ============================================================


; =========================
; Konstanten
; =========================

scrcpyPath := "C:\Users\Manuel\scrcpy\scrcpy.exe"
ffmpegPath := "C:\ffmpeg\bin\ffmpeg.exe"

iniFile := A_ScriptDir "\ScrcpyTrainer.ini"


recordFolder := A_ScriptDir "\Recordings"
clipFolder := A_ScriptDir "\Clips"

recordFile := recordFolder "\session.mkv"


clipLength := 20
clipOffset := 8



; =========================
; Globale Variablen
; =========================

scrcpyPID := 0

recordStartTime := 0
clipCounter := 1



global sourceDDL
global cameraDDL
global resolutionDDL
global fpsDDL
global delayEdit
global orientationDDL
global fullscreenCB
global ontopCB



; =========================
; GUI
; =========================

myGui := Gui(, "Scrcpy Dart Trainer v0.4")
myGui.SetFont("s10")



myGui.AddText(, "Quelle:")

sourceDDL := myGui.AddDropDownList(
    "w200",
    [
        "Kamera",
        "Bildschirmspiegelung"
    ]
)



myGui.AddText(, "Kamera:")

cameraDDL := myGui.AddDropDownList(
    "w200",
    [
        "0 - Hauptkamera (Technik)",
        "2 - Weitwinkel (Flugbahn)",
        "1 - Frontkamera"
    ]
)



myGui.AddText(, "Auflösung:")

resolutionDDL := myGui.AddDropDownList(
    "w200",
    [
        "1920x1080",
        "1280x720",
        "640x480"
    ]
)



myGui.AddText(, "FPS:")

fpsDDL := myGui.AddDropDownList(
    "w200",
    [
        "30 FPS (Live Feedback)",
        "15 FPS (weniger Last)"
    ]
)



myGui.AddText(, "Delay (Sekunden):")

delayEdit := myGui.AddEdit(
    "w100",
    "5"
)



myGui.AddText(, "Orientierung:")

orientationDDL := myGui.AddDropDownList(
    "w200",
    [
        "Landscape",
        "Portrait"
    ]
)



fullscreenCB := myGui.AddCheckbox(
    "",
    "Fullscreen"
)


ontopCB := myGui.AddCheckbox(
    "",
    "Always on Top"
)



startBtn := myGui.AddButton(
    "w150",
    "START Feedback"
)


stopBtn := myGui.AddButton(
    "w150",
    "STOP Feedback"
)



startBtn.OnEvent(
    "Click",
    StartScrcpy
)


stopBtn.OnEvent(
    "Click",
    StopScrcpy
)


sourceDDL.OnEvent(
    "Change",
    SourceChanged
)



LoadSettings()

myGui.Show()



; =========================
; Quelle geändert
; =========================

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



; =========================
; Start
; =========================

StartScrcpy(*)
{
    global


    SaveSettings()


    DirCreate(recordFolder)
    DirCreate(clipFolder)



    if(FileExist(recordFile))
        FileDelete(recordFile)



    if(scrcpyPID != 0)
    {
        try ProcessClose(scrcpyPID)
    }



    args := BuildArguments()



    ; Aufnahme hinzufügen

    args .= ' --record="' recordFile '"'
    args .= " --record-format=mkv"



    recordStartTime := A_TickCount



    Run(
        '"' scrcpyPath '" ' args,
        ,
        ,
        &scrcpyPID
    )
}



; =========================
; Argumente bauen
; =========================

BuildArguments()
{
    global


    args := ""



    if(sourceDDL.Text = "Kamera")
    {

        cameraMap := [
            0,
            2,
            1
        ]


        cameraID := cameraMap[cameraDDL.Value]



        args .= " --video-source=camera"

        args .= " --camera-id=" cameraID

        args .= " --camera-size=" resolutionDDL.Text



        if(fpsDDL.Value = 1)
            args .= " --camera-fps=30"
        else
            args .= " --camera-fps=15"



        if(orientationDDL.Text="Portrait")
            args .= " --capture-orientation=90"
        else
            args .= " --capture-orientation=0"

    }



    delayMs := Integer(delayEdit.Value) * 1000


    args .= " --video-buffer=" delayMs



    if(fullscreenCB.Value)
        args .= " --fullscreen"



    if(ontopCB.Value)
        args .= " --always-on-top"



    return args
}



; =========================
; F9 Clip speichern
; =========================

F9::
{
    SaveClip()
}



SaveClip()
{
    global


    if(recordStartTime = 0)
    {
        MsgBox("Keine Aufnahme aktiv")
        return
    }



    elapsed := Floor(
        (A_TickCount - recordStartTime) / 1000
    )



    clipStart := elapsed - clipLength - clipOffset



    if(clipStart < 0)
        clipStart := 0



	output :=
	    clipFolder "\Clip_"
	    . Format("{:03}", clipCounter)
	    . ".mkv"



	cmd :=
	    '"' ffmpegPath '"'
	    . " -ss " clipStart
	    . ' -i "' recordFile '"'
	    . " -t " clipLength
	    . ' -c copy "'
	    . output '"'


    Run(cmd)



    clipCounter++



    TrayTip(
        "Dart Clip gespeichert",
        output
    )
}



; =========================
; Stop
; =========================

StopScrcpy(*)
{
    global scrcpyPID
    global recordStartTime


    if(scrcpyPID != 0)
    {
        try ProcessClose(scrcpyPID)

        scrcpyPID := 0
    }


    recordStartTime := 0
}



; =========================
; Speichern
; =========================

SaveSettings()
{
    global


    IniWrite(sourceDDL.Value, iniFile, "Settings", "Source")

    IniWrite(cameraDDL.Value, iniFile, "Settings", "Camera")

    IniWrite(resolutionDDL.Value, iniFile, "Settings", "Resolution")

    IniWrite(fpsDDL.Value, iniFile, "Settings", "FPS")

    IniWrite(delayEdit.Value, iniFile, "Settings", "Delay")

    IniWrite(orientationDDL.Value, iniFile, "Settings", "Orientation")

    IniWrite(fullscreenCB.Value, iniFile, "Settings", "Fullscreen")

    IniWrite(ontopCB.Value, iniFile, "Settings", "AlwaysOnTop")
}



; =========================
; Laden
; =========================

LoadSettings()
{
    global


    sourceDDL.Value :=
        IniRead(iniFile,"Settings","Source",1)


    cameraDDL.Value :=
        IniRead(iniFile,"Settings","Camera",1)


    resolutionDDL.Value :=
        IniRead(iniFile,"Settings","Resolution",1)


    fpsDDL.Value :=
        IniRead(iniFile,"Settings","FPS",1)


    delayEdit.Value :=
        IniRead(iniFile,"Settings","Delay",5)


    orientationDDL.Value :=
        IniRead(iniFile,"Settings","Orientation",1)


    fullscreenCB.Value :=
        IniRead(iniFile,"Settings","Fullscreen",1)


    ontopCB.Value :=
        IniRead(iniFile,"Settings","AlwaysOnTop",0)

}