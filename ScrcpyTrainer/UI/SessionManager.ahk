; ============================================================
; Sessionverwaltung
; ============================================================

sessionMgrGui := ""
sessionMgrBuilt := false


OpenSessionManager(p1 := "", p2 := "")
{
    global sessionMgrGui
    global sessionLV
    global clipLV
    global sessionMgrBuilt


    if(!sessionMgrBuilt)
    {
        sessionMgrGui := Gui(, "Sessionverwaltung")

        sessionMgrGui.AddText(, "Sessions:")

        sessionLV := sessionMgrGui.AddListView(
            "r10 w350",
            ["Session", "Clips"]
        )

        sessionOpenBtn := sessionMgrGui.AddButton("w110", "Öffnen")
        sessionRenameBtn := sessionMgrGui.AddButton("w110 x+10 yp", "Umbenennen")
        sessionDeleteBtn := sessionMgrGui.AddButton("w110 x+10 yp", "Löschen")

        sessionMgrGui.AddText("xm", "Clips:")

        clipLV := sessionMgrGui.AddListView(
            "r10 w350 xm",
            ["Dateiname"]
        )

        clipOpenBtn := sessionMgrGui.AddButton("w110", "Clip öffnen")
        clipDeleteBtn := sessionMgrGui.AddButton("w110 x+10 yp", "Clip löschen")


        sessionOpenBtn.OnEvent("Click", LoadClipsForSelectedSession)
        sessionLV.OnEvent("DoubleClick", LoadClipsForSelectedSession)
        sessionRenameBtn.OnEvent("Click", RenameSelectedSession)
        sessionDeleteBtn.OnEvent("Click", DeleteSelectedSession)

        clipOpenBtn.OnEvent("Click", OpenSelectedClip)
        clipLV.OnEvent("DoubleClick", OpenSelectedClip)
        clipDeleteBtn.OnEvent("Click", DeleteSelectedClip)


        sessionMgrBuilt := true
    }


    RefreshSessionList()

    clipLV.Delete()

    sessionMgrGui.Show()
}


RefreshSessionList()
{
    global sessionLV

    sessionLV.Delete()

    sessionsRoot := A_ScriptDir "\Sessions"

    if(!DirExist(sessionsRoot))
        return

    Loop Files, sessionsRoot "\*", "D"
    {
        sessionName := A_LoopFileName

        clipsFolder := sessionsRoot "\" sessionName "\Clips"

        clipCount := 0

        if(DirExist(clipsFolder))
        {
            Loop Files, clipsFolder "\*.mkv"
                clipCount++
        }

        sessionLV.Add(, sessionName, clipCount)
    }
}


LoadClipsForSelectedSession(p1 := "", p2 := "")
{
    global sessionLV
    global clipLV
    global selectedSessionFolder

    row := sessionLV.GetNext(0)

    if(row = 0)
    {
        MsgBox("Bitte zuerst eine Session auswählen.")
        return
    }

    sessionName := sessionLV.GetText(row, 1)

    selectedSessionFolder := A_ScriptDir "\Sessions\" sessionName

    clipLV.Delete()

    ; Rohaufnahme + scrubbare Kopie liegen direkt im Sessionordner
    Loop Files, selectedSessionFolder "\*.mkv"
        clipLV.Add(, A_LoopFileName)

    Loop Files, selectedSessionFolder "\*.mp4"
        clipLV.Add(, A_LoopFileName)

    clipsFolder := selectedSessionFolder "\Clips"

    if(!DirExist(clipsFolder))
        return

    Loop Files, clipsFolder "\*.mkv"
        clipLV.Add(, A_LoopFileName)
}


RenameSelectedSession(p1 := "", p2 := "")
{
    global sessionLV
    global clipLV

    row := sessionLV.GetNext(0)

    if(row = 0)
    {
        MsgBox("Bitte zuerst eine Session auswählen.")
        return
    }

    oldName := sessionLV.GetText(row, 1)

    oldPath := A_ScriptDir "\Sessions\" oldName

    ib := InputBox("Neuer Name für die Session:", "Session umbenennen", , oldName)

    if(ib.Result = "Cancel")
        return

    newName := ib.Value

    if(newName = "" || newName = oldName)
        return

    newPath := A_ScriptDir "\Sessions\" newName

    if(DirExist(newPath))
    {
        MsgBox("Dieser Name ist bereits vergeben.")
        return
    }

    DirMove(oldPath, newPath)

    RefreshSessionList()

    clipLV.Delete()
}


DeleteSelectedSession(p1 := "", p2 := "")
{
    global sessionLV
    global clipLV

    rows := []

    rowNum := 0

    Loop
    {
        rowNum := sessionLV.GetNext(rowNum)

        if(!rowNum)
            break

        rows.Push(rowNum)
    }

    if(rows.Length = 0)
    {
        MsgBox("Bitte zuerst eine oder mehrere Sessions auswählen.")
        return
    }

    names := []

    for index, row in rows
        names.Push(sessionLV.GetText(row, 1))

    list := ""

    for index, name in names
        list .= name "`n"

    result := MsgBox(
        names.Length " Session(s) inkl. aller Clips wirklich löschen?`n`n" list,
        "Löschen bestätigen",
        "YesNo Icon!"
    )

    if(result = "Yes")
    {
        for index, name in names
        {
            path := A_ScriptDir "\Sessions\" name

            try DirDelete(path, 1)
        }

        RefreshSessionList()
        clipLV.Delete()
    }
}


GetClipPath(clipName)
{
    global selectedSessionFolder

    rootPath := selectedSessionFolder "\" clipName

    if(FileExist(rootPath))
        return rootPath

    return selectedSessionFolder "\Clips\" clipName
}


OpenSelectedClip(p1 := "", p2 := "")
{
    global clipLV
    global selectedSessionFolder

    row := clipLV.GetNext(0)

    if(row = 0)
    {
        MsgBox("Bitte zuerst einen Clip auswählen.")
        return
    }

    clipName := clipLV.GetText(row, 1)

    clipPath := GetClipPath(clipName)

    Run(clipPath)
}


DeleteSelectedClip(p1 := "", p2 := "")
{
    global clipLV
    global selectedSessionFolder

    rows := []

    rowNum := 0

    Loop
    {
        rowNum := clipLV.GetNext(rowNum)

        if(!rowNum)
            break

        rows.Push(rowNum)
    }

    if(rows.Length = 0)
    {
        MsgBox("Bitte zuerst einen oder mehrere Clips auswählen.")
        return
    }

    names := []

    for index, row in rows
        names.Push(clipLV.GetText(row, 1))

    list := ""

    for index, name in names
        list .= name "`n"

    result := MsgBox(
        names.Length " Datei(en) wirklich löschen?`n`n" list,
        "Löschen bestätigen",
        "YesNo Icon!"
    )

    if(result = "Yes")
    {
        for index, name in names
        {
            path := GetClipPath(name)

            try FileDelete(path)
        }

        LoadClipsForSelectedSession()
    }
}
