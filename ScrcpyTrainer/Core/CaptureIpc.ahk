; =========================
; Capture-IPC (Named Pipe zu rbe_capture_service.exe)
; =========================
;
; rbe_capture_service.exe vereint Live-Ansicht (VideoViewer-Fenster) und
; Fernsteuerung in einem Prozess/einer CaptureSession - ersetzt das alte
; scrcpy.exe im Training (siehe PROJEKTSTATUS.md, Option A).
;
; Uebernimmt:
;   - Server-Prozess automatisch starten, falls er nicht schon laeuft
;   - Warten, bis die Pipe bereit ist (adb push + Serverstart brauchen
;     ein paar Sekunden)
;   - PATH um die FFmpeg-DLLs (MSYS2 UCRT64) erweitern, damit die .exe
;     auch ausserhalb einer MSYS2-Shell laeuft
;
; Kein manuelles Oeffnen von MSYS2/PowerShell mehr noetig.

global CAPTURE_PIPE_NAME := "\\.\pipe\ScrcpyDartTrainerCapture"

; --- Pfade - bei Bedarf einmalig anpassen (gleiche Werte wie im AHK-Build-Launcher) ---
global CAPTURE_SERVER_EXE      := "C:\Users\Manuel\Projects\ringbuffer_engine\build\rbe_capture_service.exe"
global CAPTURE_SCRCPY_SERVER   := "C:\users\manuel\scrcpy\scrcpy-server"
global CAPTURE_SCRCPY_VERSION  := "3.3.4"
global CAPTURE_UCRT64_BIN      := "C:\msys64\ucrt64\bin"   ; enthaelt die FFmpeg-DLLs

; PATH einmalig fuer diesen AHK-Prozess erweitern (wirkt auch auf alles,
; was AHK per Run() startet, inklusive unseres Server-Prozesses).
EnvSet("PATH", CAPTURE_UCRT64_BIN . ";" . EnvGet("PATH"))


; Sendet ein Kommando, liefert die Antwortzeile (ohne Zeilenumbruch) oder
; "" falls der Server nicht erreichbar ist. Oeffnet/schliesst die Pipe pro
; Aufruf - einfach genug fuer seltene Marker-/Start-Stop-Anfragen, kein
; Dauerhalten der Verbindung noetig.
CaptureIpcSendCommand(command)
{
    global CAPTURE_PIPE_NAME

    hFile := DllCall("CreateFile", "Str", CAPTURE_PIPE_NAME,
        "UInt", 0xC0000000,   ; GENERIC_READ | GENERIC_WRITE
        "UInt", 0,
        "Ptr", 0,
        "UInt", 3,             ; OPEN_EXISTING
        "UInt", 0x80,          ; FILE_ATTRIBUTE_NORMAL
        "Ptr", 0,
        "Ptr")

    if (hFile = -1)
        return ""              ; Server laeuft nicht / Pipe nicht da

    data := command "`n"
    bytesWritten := 0
    DllCall("WriteFile", "Ptr", hFile, "AStr", data, "UInt", StrLen(data),
        "UInt*", &bytesWritten, "Ptr", 0)

    buf := Buffer(512, 0)
    bytesRead := 0
    ok := DllCall("ReadFile", "Ptr", hFile, "Ptr", buf, "UInt", buf.Size,
        "UInt*", &bytesRead, "Ptr", 0)

    DllCall("CloseHandle", "Ptr", hFile)

    if (!ok || bytesRead = 0)
        return ""

    return Trim(StrGet(buf, bytesRead, "UTF-8"), "`r`n")
}


; Liefert die aktuelle Sequenznummer, oder -1 falls Server nicht erreichbar
; bzw. Antwort unerwartet.
CaptureIpcGetCurrentSeq()
{
    response := CaptureIpcSendCommand("CURRENT_SEQ")
    if (response = "" || SubStr(response, 1, 3) != "OK ")
        return -1
    return Integer(SubStr(response, 4))
}


; Prueft, ob die Pipe gerade erreichbar ist (Server laeuft UND ist bereit),
; ohne eine echte Verbindung offen zu halten.
CaptureIpcIsServerReady()
{
    global CAPTURE_PIPE_NAME
    ; WaitNamedPipe mit kurzem Timeout: liefert ungleich 0, wenn eine
    ; Serverinstanz zum Verbinden bereitsteht.
    return DllCall("WaitNamedPipe", "Str", CAPTURE_PIPE_NAME, "UInt", 200) != 0
}


; Startet den Server-Prozess, falls er nicht schon laeuft, und wartet bis
; zu ~15 Sekunden, bis die Pipe tatsaechlich bereit ist (adb push +
; Serverstart auf dem Geraet brauchen etwas Zeit). Liefert true/false.
CaptureIpcEnsureServerRunning()
{
    global CAPTURE_SERVER_EXE, CAPTURE_SCRCPY_SERVER, CAPTURE_SCRCPY_VERSION

    if (CaptureIpcIsServerReady())
        return true

    if !ProcessExist("rbe_capture_service.exe")
    {
        cmd := '"' CAPTURE_SERVER_EXE '" "' CAPTURE_SCRCPY_SERVER '" ' CAPTURE_SCRCPY_VERSION
        try {
            Run(cmd)   ; bewusst NICHT minimiert/versteckt - das ist jetzt das Live-Bild-Fenster
        } catch as err {
            TrayTip("Capture-Server konnte nicht gestartet werden", err.Message)
            return false
        }
    }

    ; Auf Bereitschaft warten (adb push + Serverstart auf dem Geraet)
    loop 30
    {
        if (CaptureIpcIsServerReady())
            return true
        Sleep(500)
    }

    TrayTip("Capture-Server nicht bereit", "Zeitüberschreitung beim Warten auf die Pipe")
    return false
}


; Quelle (Kamera/Display, Aufloesung, FPS, ...) VOR dem naechsten START
; setzen. paramsString: Leerzeichen-getrennte key=value-Paare, siehe
; capture_service.cpp fuer die vollstaendige Liste.
CaptureIpcConfigure(paramsString)
{
    response := CaptureIpcSendCommand("CONFIGURE " . paramsString)
    return (SubStr(response, 1, 2) = "OK")
}


; Server sicherstellen + Capture starten. Liefert true bei Erfolg.
CaptureIpcStart()
{
    if !CaptureIpcEnsureServerRunning()
        return false

    response := CaptureIpcSendCommand("START")
    return (SubStr(response, 1, 2) = "OK")
}


; Capture stoppen. Der Server-PROZESS (inkl. Live-Bild-Fenster) bleibt
; bewusst am Laufen - so ist er fuers naechste Training sofort bereit,
; ohne erneuten adb-push/Serverstart-Aufwand.
CaptureIpcStop()
{
    response := CaptureIpcSendCommand("STOP")
    return (SubStr(response, 1, 2) = "OK")
}


; Setzt die Live-Verzoegerung als Frame-Anzahl im PlaybackController.
CaptureIpcSetDelayFrames(delayFrames)
{
    ; START trennt die vorherige Pipe-Verbindung. Der Service erzeugt die
    ; naechste Instanz erst danach; deshalb kurz und begrenzt erneut versuchen.
    loop 5
    {
        response := CaptureIpcSendCommand("SET_DELAY_FRAMES " . delayFrames)
        if (SubStr(response, 1, 2) = "OK")
            return true
        Sleep(100)
    }
    return false
}


; =========================
; Test-Hotkeys (temporaer, zum isolierten Durchtesten)
; =========================
CaptureIpcSetWindowMode(mode)
{
    loop 5
    {
        response := CaptureIpcSendCommand("SET_WINDOW_MODE " . mode)
        if (SubStr(response, 1, 2) = "OK")
            return true
        Sleep(100)
    }
    return false
}

CaptureIpcSetAlwaysOnTop(enabled)
{
    loop 5
    {
        response := CaptureIpcSendCommand("SET_ALWAYS_ON_TOP " . (enabled ? "1" : "0"))
        if (SubStr(response, 1, 2) = "OK")
            return true
        Sleep(100)
    }
    return false
}


F7::
{
    if (CaptureIpcStart())
    {
        SoundBeep(1000, 60)
        TrayTip("Capture gestartet", "F8 zum Stoppen, F9 fuer Marker")
    }
    else
    {
        SoundBeep(400, 300)
        TrayTip("Capture-Start fehlgeschlagen", "Siehe Server-Fenster fuer Details")
    }
}

F8::
{
    CaptureIpcStop()
    SoundBeep(700, 60)
    TrayTip("Capture gestoppt", "")
}
