; ============================================================
; Analyse Datenanbindung
; Version 0.7.4
;
; Aufgaben:
; - Sessions laden
; - Clips einer Session laden
; - Marker laden
;
; Keine Player-Funktion
; ============================================================


analysisSelectedSessionFolder := ""
analysisMarkerTimes := []



; ============================================================
; Sessions laden
; ============================================================
LoadAnalysisSessions()
{
    global analysisSessionDDL
    global analysisClipLV
    global analysisMarkerLV


    ; Dropdown leeren
    analysisSessionDDL.Delete()


    ; Listen leeren
    analysisClipLV.Delete()
    analysisMarkerLV.Delete()


    sessionsRoot :=
        A_ScriptDir "\Sessions"


    if(!DirExist(sessionsRoot))
        return


    Loop Files, sessionsRoot "\*", "D"
    {
        analysisSessionDDL.Add(
            [A_LoopFileName]
        )
    }
}



; ============================================================
; Session geändert
; ============================================================

AnalysisSessionChanged(*)
{
    global analysisSessionDDL
    global analysisClipLV
    global analysisMarkerLV
    global analysisSelectedSessionFolder


    analysisClipLV.Delete()
    analysisMarkerLV.Delete()


    if(analysisSessionDDL.Text = "")
        return



    analysisSelectedSessionFolder :=
        A_ScriptDir "\Sessions\" analysisSessionDDL.Text



    LoadAnalysisClips()

    LoadAnalysisMarkers()


    ; Session-Video automatisch laden - startet pausiert am Anfang
    videoPath := GetAnalysisSessionVideoPath()

    if(videoPath != "")
        PlayerLoadVideo(videoPath, , true)
}



; ============================================================
; Clips laden
; ============================================================

LoadAnalysisClips()
{
    global analysisClipLV
    global analysisSelectedSessionFolder


    ; --------------------------------------------------------
    ; Hauptdateien der Session laden
    ; --------------------------------------------------------

    Loop Files, analysisSelectedSessionFolder "\*.mkv"
    {
        analysisClipLV.Add(
            ,
            A_LoopFileName
        )
    }


    Loop Files, analysisSelectedSessionFolder "\*.mp4"
    {
        analysisClipLV.Add(
            ,
            A_LoopFileName
        )
    }



    ; --------------------------------------------------------
    ; Einzelclips laden
    ; --------------------------------------------------------

    clipsFolder :=
        analysisSelectedSessionFolder "\Clips"



    if(!DirExist(clipsFolder))
        return



    Loop Files, clipsFolder "\*.mkv"
    {
        analysisClipLV.Add(
            ,
            A_LoopFileName
        )
    }
}



; ============================================================
; Marker laden
; ============================================================

LoadAnalysisMarkers()
{
    global analysisMarkerLV
    global analysisSelectedSessionFolder
    global analysisMarkerTimes
    global analysisMarkerEventTimes


    analysisMarkerTimes := []
    analysisMarkerEventTimes := []


    markerFile :=
        analysisSelectedSessionFolder "\markers.txt"



    if(!FileExist(markerFile))
    {
        UpdateAnalysisTimelineMarkers()
        return
    }


    ; Delay/Buffer der Aufnahme: Eventzeit im Video = Markerzeit - Delay - Buffer
    metaFile := analysisSelectedSessionFolder "\session_meta.ini"

    delay := Integer(IniRead(metaFile, "Meta", "Delay", 5))
    buffer := Integer(IniRead(metaFile, "Meta", "Buffer", 3))



    Loop Read, markerFile
    {
        line := A_LoopReadLine


        if(line = "")
            continue



        parts :=
            StrSplit(
                line,
                "`t"
            )



        if(parts.Length >= 2)
        {
            analysisMarkerLV.Add(
                ,
                "Marker " parts[1] " (" parts[2] "s)"
            )

            markerTime := Integer(parts[2])

            analysisMarkerTimes.Push(markerTime)

            eventTime := markerTime - delay - buffer

            if(eventTime < 0)
                eventTime := 0

            analysisMarkerEventTimes.Push(eventTime)
        }
        else
        {
            analysisMarkerLV.Add(
                ,
                line
            )

            analysisMarkerTimes.Push(0)
            analysisMarkerEventTimes.Push(0)
        }
    }


    UpdateAnalysisTimelineMarkers()
}



; ============================================================
; Clip-Pfad auflösen
; (liegt entweder direkt im Sessionordner oder in \Clips)
; ============================================================

GetAnalysisClipPath(clipName)
{
    global analysisSelectedSessionFolder

    rootPath := analysisSelectedSessionFolder "\" clipName

    if(FileExist(rootPath))
        return rootPath

    return analysisSelectedSessionFolder "\Clips\" clipName
}



; ============================================================
; Clip per Doppelklick in den Player laden
; ============================================================

AnalysisClipDoubleClicked(ctrl := "", rowNum := "")
{
    global analysisClipLV
    global analysisSelectedSessionFolder

    row := analysisClipLV.GetNext(0)

    if(row = 0)
        return

    if(analysisSelectedSessionFolder = "")
        return

    clipName := analysisClipLV.GetText(row, 1)

    clipPath := GetAnalysisClipPath(clipName)

    LoadClipInPlayer(clipPath)
}



; ============================================================
; Ausgewählte Marker als Clips exportieren (Mehrfachauswahl)
; ============================================================

ExportSelectedMarkers(ctrl := "", info := "")
{
    global analysisMarkerLV
    global analysisMarkerTimes
    global analysisSelectedSessionFolder
    global analysisClipLV


    if(analysisSelectedSessionFolder = "")
    {
        MsgBox("Bitte zuerst eine Session auswählen.")
        return
    }


    rows := []
    rowNum := 0

    Loop
    {
        rowNum := analysisMarkerLV.GetNext(rowNum)

        if(!rowNum)
            break

        rows.Push(rowNum)
    }


    if(rows.Length = 0)
    {
        MsgBox("Bitte zuerst einen oder mehrere Marker auswählen.")
        return
    }


    markerTimesToExport := []

    for index, row in rows
        markerTimesToExport.Push(analysisMarkerTimes[row])


    recordFile :=
        analysisSelectedSessionFolder "\session.mkv"

    metaFile :=
        analysisSelectedSessionFolder "\session_meta.ini"

    ; Werte, die bei DIESER Aufnahme galten - nicht die aktuellen
    ; Schieberegler-Werte (könnten sich seitdem geändert haben)
    delay := Integer(IniRead(metaFile, "Meta", "Delay", 5))
    buffer := Integer(IniRead(metaFile, "Meta", "Buffer", 3))
    clipLen := Integer(IniRead(metaFile, "Meta", "ClipLength", 20))
    audio := Integer(IniRead(metaFile, "Meta", "Audio", 0))


    count := ExportClipsForMarkers(
        analysisSelectedSessionFolder,
        recordFile,
        markerTimesToExport,
        delay,
        buffer,
        clipLen,
        audio
    )


    if(count = 0)
    {
        MsgBox("Export fehlgeschlagen - liegt die rohe session.mkv noch vor?")
        return
    }


    MsgBox(count " Clip(s) exportiert.")

    analysisClipLV.Delete()
    LoadAnalysisClips()
}



; ============================================================
; Volle Session-Videodatei ermitteln
; (die rohe session.mkv wird direkt analysiert; die scrubbare
;  mp4 ist nur noch Fallback, falls die mkv fehlt)
; ============================================================

GetAnalysisSessionVideoPath()
{
    global analysisSelectedSessionFolder

    rawPath := analysisSelectedSessionFolder "\session.mkv"

    if(FileExist(rawPath))
        return rawPath

    scrubPath := analysisSelectedSessionFolder "\session_scrub.mp4"

    if(FileExist(scrubPath))
        return scrubPath

    return ""
}



; ============================================================
; Marker per Doppelklick: Player springt zur Wurfposition
; (echtes Seek im bereits geladenen Video statt loadfile)
; ============================================================

AnalysisMarkerDoubleClicked(ctrl := "", rowNum := "")
{
    global analysisMarkerLV
    global analysisMarkerEventTimes
    global analysisSelectedSessionFolder
    global analysisPlayerLoadedPath


    row := analysisMarkerLV.GetNext(0)

    if(row = 0)
        return

    if(analysisSelectedSessionFolder = "")
        return


    videoPath := GetAnalysisSessionVideoPath()

    if(videoPath = "")
    {
        MsgBox("Keine Session-Videodatei gefunden (session.mkv / session_scrub.mp4).")
        return
    }


    eventTime := analysisMarkerEventTimes[row]


    if(videoPath = analysisPlayerLoadedPath)
        PlayerSeek(eventTime)
    else
        PlayerLoadVideo(videoPath, eventTime, true)
}