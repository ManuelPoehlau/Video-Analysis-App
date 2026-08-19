; =========================
; Marker setzen
; =========================

F9::
{
    AddMarker()
}

F12::
{
    ShowMarkers()
}

AddMarker()
{
    global markers
    global recordStartTime

    if (recordStartTime = 0)
    {
        SoundBeep(500, 200)
        TrayTip(
            "Kein Training aktiv",
            "Marker nicht gespeichert"
        )
        return
    }

    elapsed := Floor((A_TickCount - recordStartTime) / 1000)

    seq := CaptureIpcGetCurrentSeq()

    marker := {
        time: elapsed,
        seq: seq
    }

    markers.Push(marker)

    SaveMarkersToFile()

    SoundBeep(1000, 60)

    if (seq = -1)
    {
        TrayTip(
            "Marker gespeichert",
            "Marker #" markers.Length
            " bei " elapsed " Sekunden (ohne Sequenz)"
        )
    }
    else
    {
        TrayTip(
            "Marker gespeichert",
            "Marker #" markers.Length
            " bei " elapsed " Sekunden (seq=" seq ")"
        )
    }
}

ShowMarkers()
{
    global markers

    if (markers.Length = 0)
    {
        MsgBox("Keine Marker gespeichert.")
        return
    }

    text := ""

    for index, marker in markers
    {
        if (marker.seq = -1)
            seqText := "-"
        else
            seqText := marker.seq

        text .= "#" index
            . "   " marker.time " s"
            . "   seq=" seqText "`n"
    }

    MsgBox(text, "Gespeicherte Marker")
}

SaveMarkersToFile()
{
    global markers
    global markerFile

    if (markerFile = "")
        return

    text := ""

    for index, marker in markers
    {
        text .= index
            . "`t" marker.time
            . "`t" marker.seq
            . "`n"
    }

    try FileDelete(markerFile)

    FileAppend(text, markerFile, "UTF-8")
}