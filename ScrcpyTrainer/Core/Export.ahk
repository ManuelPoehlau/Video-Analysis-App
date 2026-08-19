; =========================
; Clips für ausgewählte Marker exportieren
; (aufgerufen aus dem Analyse-Modus, auf Wunsch)
; =========================

ExportClipsForMarkers(sessionFolder, recordFile, markerTimes, delay, buffer, clipLen, audioEnabled)
{
    global ffmpegPath


    if(markerTimes.Length = 0)
        return 0


    if(!FileExist(recordFile))
        return 0


    clipsFolder :=
        sessionFolder "\Clips"

    DirCreate(clipsFolder)


    ; nächste freie Clip-Nummer ermitteln, damit bestehende
    ; Exporte nicht überschrieben werden
    nextNumber := 1

    Loop Files, clipsFolder "\Clip_*.mkv"
    {
        if(RegExMatch(A_LoopFileName, "Clip_(\d+)\.mkv", &m))
        {
            num := Integer(m[1])

            if(num >= nextNumber)
                nextNumber := num + 1
        }
    }


    audioArg := audioEnabled ? " -c:a aac" : " -an"

    exportedCount := 0


    for index, markerTime in markerTimes
    {
        eventTime :=
            markerTime - delay - buffer

        if(eventTime < 0)
            eventTime := 0


        clipStart :=
            eventTime - clipLen

        if(clipStart < 0)
            clipStart := 0


        duration :=
            eventTime - clipStart


        outputFile :=
            clipsFolder "\Clip_"
            . Format("{:03}", nextNumber)
            . ".mkv"


        cmd :=
            '"' ffmpegPath '"'
            . " -y"
            . " -ss " clipStart
            . ' -i "' recordFile '"'
            . " -t " duration
            . " -c:v libx264"
            . " -preset veryfast"
            . " -crf 18"
            . audioArg
            . ' "' outputFile '"'


        RunWait(
            cmd,
            ,
            "Hide"
        )


        nextNumber++
        exportedCount++
    }


    return exportedCount
}

; =========================
; Scrubbare Session-Kopie
; (läuft im Hintergrund, blockiert nicht)
; =========================

CreateScrubFriendlySession()
{
    global sessionFolder
    global recordFile
    global audioEnabled
    global ffmpegPath
    global markers
    global currentDelay
    global bufferSeconds


    if(!FileExist(recordFile))
        return


    outputFile := sessionFolder "\session_scrub.mp4"

    audioArg := audioEnabled ? " -c:a aac" : " -an"


    ; --------------------------------------------------------
    ; Kapitelmarken aus den Markern berechnen (ffmpeg-Metadaten-
    ; Datei), damit der Player kleine Striche an den Wurf-
    ; positionen auf der Zeitleiste anzeigt
    ; --------------------------------------------------------

    hasChapters := false

    if(markers.Length > 0)
    {
        chaptersFile := sessionFolder "\chapters.txt"

        content := ";FFMETADATA1`n"

        for index, markerObj in markers
        {
            markerTime := markerObj.time

            eventTime := markerTime - currentDelay - bufferSeconds

            if(eventTime < 0)
                eventTime := 0

            startMs := eventTime * 1000
            endMs := startMs + 1000

            content .= "[CHAPTER]`n"
            content .= "TIMEBASE=1/1000`n"
            content .= "START=" startMs "`n"
            content .= "END=" endMs "`n"
            content .= "title=Marker " index "`n"
        }

        try FileDelete(chaptersFile)
        FileAppend(content, chaptersFile)

        hasChapters := true
    }


    ; -g 1 -keyint_min 1 -sc_threshold 0 -> jeder Frame ist ein Keyframe
    ; (All-Intra), damit ist die Datei framegenau scrubbar,
    ; unabhängig davon was der Handy-Encoder bei der Aufnahme gemacht hat

    if(hasChapters)
    {
        cmd :=
            '"' ffmpegPath '"'
            . " -y"
            . ' -i "' recordFile '"'
            . ' -i "' chaptersFile '"'
            . " -map 0"
            . " -map_metadata 1"
            . " -c:v libx264"
            . " -preset veryfast"
            . " -crf 20"
            . " -g 1"
            . " -keyint_min 1"
            . " -sc_threshold 0"
            . audioArg
            . ' "' outputFile '"'
    }
    else
    {
        cmd :=
            '"' ffmpegPath '"'
            . " -y"
            . ' -i "' recordFile '"'
            . " -c:v libx264"
            . " -preset veryfast"
            . " -crf 20"
            . " -g 1"
            . " -keyint_min 1"
            . " -sc_threshold 0"
            . audioArg
            . ' "' outputFile '"'
    }


    Run(cmd, , "Hide")
}
