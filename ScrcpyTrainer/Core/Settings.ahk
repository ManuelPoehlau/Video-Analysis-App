; =========================

SaveSettings()
{
    global


    IniWrite(sourceDDL.Value, iniFile, "Settings", "Source")

    IniWrite(cameraDDL.Value, iniFile, "Settings", "Camera")

    IniWrite(resolutionDDL.Value, iniFile, "Settings", "Resolution")

    IniWrite(fpsDDL.Value, iniFile, "Settings", "FPS")

    IniWrite(delayEdit.Value, iniFile, "Settings", "Delay")

    IniWrite(bufferEdit.Value, iniFile, "Settings", "Buffer")

    IniWrite(clipLengthEdit.Value, iniFile, "Settings", "ClipLength")

    IniWrite(orientationDDL.Value, iniFile, "Settings", "Orientation")

    IniWrite(fullscreenCB.Value, iniFile, "Settings", "Fullscreen")

    IniWrite(ontopCB.Value, iniFile, "Settings", "AlwaysOnTop")
}



; =========================
; Einstellungen laden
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


    bufferEdit.Value :=
        IniRead(iniFile,"Settings","Buffer",3)


    clipLengthEdit.Value :=
        IniRead(iniFile,"Settings","ClipLength",20)


    orientationDDL.Value :=
        IniRead(iniFile,"Settings","Orientation",1)


    fullscreenCB.Value :=
        IniRead(iniFile,"Settings","Fullscreen",1)


    ontopCB.Value :=
        IniRead(iniFile,"Settings","AlwaysOnTop",0)

}


