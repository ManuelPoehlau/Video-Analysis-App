; ============================================================
; Capture IPC
; ScrcpyDartTrainer -> rbe_capture_service.exe
;
; Automatische Wireless-ADB-Verbindung über mDNS
; ============================================================

global CAPTURE_PIPE_NAME := "\\.\pipe\ScrcpyDartTrainerCapture"

global CAPTURE_SERVER_EXE      := "C:\Users\Manuel\Projects\ringbuffer_engine\build\rbe_capture_service.exe"
global CAPTURE_SCRCPY_SERVER   := "C:\Users\Manuel\scrcpy\scrcpy-server"
global CAPTURE_SCRCPY_VERSION  := "3.3.3"
global CAPTURE_UCRT64_BIN      := "C:\msys64\ucrt64\bin"
global CAPTURE_ADB_EXE         := "C:\Users\Manuel\scrcpy\adb.exe"

EnvSet("PATH", CAPTURE_UCRT64_BIN . ";" . EnvGet("PATH"))


; ============================================================
; ADB
; ============================================================
CaptureAdbRun(arguments, timeout := 5000)
{
    global CAPTURE_ADB_EXE

    tempFile := A_Temp "\capture_adb_" A_TickCount ".txt"

    ; cmd.exe braucht bei einem komplett gequoteten EXE-Pfad
    ; eine zusätzliche Ebene von Anführungszeichen.
    command :=
        A_ComSpec
        . ' /D /C ""'
        . CAPTURE_ADB_EXE
        . '" '
        . arguments
        . ' > "'
        . tempFile
        . '" 2>&1"'

    try
    {
        RunWait(
            command,
            ,
            "Hide"
        )
    }
    catch as err
    {
        try FileDelete(tempFile)
        return ""
    }

    output := ""

    if FileExist(tempFile)
    {
        try
        {
            output := FileRead(
                tempFile,
                "UTF-8"
            )
        }
        catch
        {
            output := ""
        }

        try FileDelete(tempFile)
    }

    return output
}


; ============================================================
; Bereits verbundenes WLAN-Gerät suchen
;
; Liefert z.B.:
;   192.168.3.112:42045
;
; oder "" wenn kein WLAN-ADB-Gerät verbunden ist.
; ============================================================

CaptureAdbFindWirelessDevice()
{
    devices := CaptureAdbRun("devices")

    for line in StrSplit(devices, "`n")
    {
        line := Trim(line)

        if (
            line != ""
            && !InStr(line, "List of devices")
            && InStr(line, "`tdevice")
        )
        {
            parts := StrSplit(
                RegExReplace(line, "\s+", " "),
                " "
            )

            if (parts.Length >= 2)
            {
                serial := parts[1]

                ; WLAN-ADB-Serials enthalten normalerweise
                ; IP:Port, z.B. 192.168.3.112:42045
                if InStr(serial, ":")
                    return serial
            }
        }
    }

    return ""
}


; ============================================================
; Wireless Debugging automatisch finden
;
; Liefert die verwendete ADB-Geräte-ID oder "" bei Fehler.
; ============================================================

CaptureIpcEnsureWirelessAdb()
{
    ; --------------------------------------------------------
    ; 1. Prüfen, ob bereits ein WLAN-ADB-Gerät verbunden ist
    ; --------------------------------------------------------

    wirelessDevice := CaptureAdbFindWirelessDevice()

    if (wirelessDevice != "")
        return wirelessDevice


    ; --------------------------------------------------------
    ; 2. mDNS-Dienste suchen
    ; --------------------------------------------------------

    output := CaptureAdbRun("mdns services")

    if (output = "")
    {
        TrayTip(
            "Wireless ADB",
            "adb mdns services konnte nicht ausgeführt werden.",
            5
        )

        return ""
    }


    address := ""

    for line in StrSplit(output, "`n")
    {
        line := Trim(line)

        ; Erwartetes Format:
        ;
        ; adb-xxxx     _adb-tls-connect._tcp   192.168.3.112:42045
        ;
        if InStr(line, "_adb-tls-connect._tcp")
        {
            parts := StrSplit(
                RegExReplace(line, "\s+", " "),
                " "
            )

            if (parts.Length >= 3)
            {
                address := parts[3]
                break
            }
        }
    }


    ; --------------------------------------------------------
    ; Kein Gerät gefunden
    ; --------------------------------------------------------

    if (address = "")
    {
        TrayTip(
            "Wireless ADB",
            "Kein Wireless-Debugging-Gerät gefunden.",
            5
        )

        return ""
    }


    ; --------------------------------------------------------
    ; 3. Verbindung herstellen
    ; --------------------------------------------------------

    TrayTip(
        "Wireless ADB",
        "Verbinde mit " address "...",
        3
    )

    connectOutput := CaptureAdbRun(
        "connect " address,
        10000
    )

    Sleep(500)


    ; --------------------------------------------------------
    ; 4. Verbindung überprüfen
    ; --------------------------------------------------------

    wirelessDevice := CaptureAdbFindWirelessDevice()

    if (wirelessDevice != "")
    {
        TrayTip(
            "Wireless ADB",
            "Smartphone verbunden: " wirelessDevice,
            2
        )

        return wirelessDevice
    }


    TrayTip(
        "Wireless ADB",
        "Verbindung zu " address " fehlgeschlagen.`n`n"
        . connectOutput,
        6
    )

    return ""
}


; ============================================================
; Öffentliche Funktion für TrainingUI
;
; Wird vom Button "WLAN verbinden" aufgerufen.
;
; Rückgabe:
;   true  = WLAN-ADB verbunden
;   false = keine Verbindung
; ============================================================

CaptureIpcConnectWifi()
{
    deviceSerial := CaptureIpcEnsureWirelessAdb()

    return deviceSerial != ""
}


; ============================================================
; WLAN-Status für TrainingUI
; ============================================================

CaptureAdbWifiStatus()
{
    deviceSerial := CaptureAdbFindWirelessDevice()

    if (deviceSerial != "")
        return "Verbunden: " deviceSerial

    return "Nicht verbunden"
}


; ============================================================
; Kamera-Drehung
;
; Jeder Kamerasensor ist anders im Handy verbaut (typisch:
; Rueckkameras 90 Grad, Frontkamera 270 Grad). Android kennt den
; Winkel pro Kamera, deshalb wird er dort abgefragt statt fest
; eingetragen.
; ============================================================

; Liefert die noetige Drehung im Uhrzeigersinn: 0, 90, 180 oder 270.
CaptureCameraRotation(deviceSerial, cameraId, portrait)
{
    sensor := CaptureCameraSensorInfo(deviceSerial, cameraId)

    ; Portrait: Der Sensorwinkel ist genau die noetige Drehung.
    if (portrait)
        return sensor.orientation

    ; Landscape: Das Handy liegt um 90 Grad gegen den Uhrzeigersinn
    ; gedreht (Oberkante links, aufs Display geschaut). Die Frontkamera
    ; blickt in die Gegenrichtung, dort wirkt die Drehung umgekehrt.
    return Mod(sensor.orientation + (sensor.front ? 90 : 270), 360)
}


; Liest Einbauwinkel und Blickrichtung einer Kamera vom Handy.
CaptureCameraSensorInfo(deviceSerial, cameraId)
{
    static cache := Map()

    key := deviceSerial "|" cameraId

    if cache.Has(key)
        return cache[key]

    output := CaptureAdbRun(
        "-s " deviceSerial
        . ' shell "dumpsys media.camera | grep'
        . ' -e Camera.HAL.device -e Facing: -e Orientation:"'
    )

    ; Erwartetes Format:
    ;
    ; == Camera HAL device device@3.7/internal/0 (v3.7) static information: ==
    ;     Facing: Back
    ;     Orientation: 90
    ;
    currentId := ""
    front := false

    for line in StrSplit(output, "`n", "`r")
    {
        if RegExMatch(line, "Camera HAL device \S*/(\S+) \(", &match)
        {
            currentId := match[1]
            front := false
        }
        else if (currentId != String(cameraId))
            continue
        else if RegExMatch(line, "^\s*Facing: (\w+)", &match)
            front := (match[1] = "Front")
        else if RegExMatch(line, "^\s*Orientation: (0|90|180|270)\s*$", &match)
        {
            cache[key] := {orientation: Integer(match[1]), front: front}

            return cache[key]
        }
    }

    ; Nicht lesbar: uebliche Einbauwinkel annehmen (Kamera 1 = Frontkamera).
    ; Nicht im Cache, damit der naechste Start es erneut versucht.
    isFront := (cameraId = 1)

    return {orientation: isFront ? 270 : 90, front: isFront}
}


; ============================================================
; Named Pipe
; ============================================================

CaptureIpcSendCommand(command)
{
    global CAPTURE_PIPE_NAME

    hFile := DllCall(
        "CreateFile",
        "Str", CAPTURE_PIPE_NAME,
        "UInt", 0xC0000000,
        "UInt", 0,
        "Ptr", 0,
        "UInt", 3,
        "UInt", 0x80,
        "Ptr", 0,
        "Ptr"
    )

    if (hFile = -1)
        return ""

    data := command "`n"

    bytesWritten := 0

    ok := DllCall(
        "WriteFile",
        "Ptr", hFile,
        "AStr", data,
        "UInt", StrLen(data),
        "UInt*", &bytesWritten,
        "Ptr", 0
    )

    if (!ok)
    {
        DllCall("CloseHandle", "Ptr", hFile)
        return ""
    }


    buf := Buffer(4096, 0)
    bytesRead := 0

    ok := DllCall(
        "ReadFile",
        "Ptr", hFile,
        "Ptr", buf,
        "UInt", buf.Size,
        "UInt*", &bytesRead,
        "Ptr", 0
    )

    DllCall("CloseHandle", "Ptr", hFile)

    if (!ok || bytesRead = 0)
        return ""

    return Trim(
        StrGet(buf, bytesRead, "UTF-8"),
        "`r`n"
    )
}


CaptureIpcIsServerReady()
{
    global CAPTURE_PIPE_NAME

    return DllCall(
        "WaitNamedPipe",
        "Str", CAPTURE_PIPE_NAME,
        "UInt", 200
    ) != 0
}


; ============================================================
; Capture-Service starten
; ============================================================

CaptureIpcEnsureServerRunning()
{
    global CAPTURE_SERVER_EXE
    global CAPTURE_SCRCPY_SERVER
    global CAPTURE_SCRCPY_VERSION

    if (CaptureIpcIsServerReady())
        return true


    if !ProcessExist("rbe_capture_service.exe")
    {
        cmd :=
            '"' CAPTURE_SERVER_EXE '" "'
            . CAPTURE_SCRCPY_SERVER '" '
            . CAPTURE_SCRCPY_VERSION

        try
        {
            Run(cmd)
        }
        catch as err
        {
            TrayTip(
                "Capture-Service",
                "Server konnte nicht gestartet werden.`n"
                . err.Message,
                6
            )

            return false
        }
    }


    ; Bis zu 15 Sekunden warten

    Loop 30
    {
        if (CaptureIpcIsServerReady())
            return true

        Sleep(500)
    }


    TrayTip(
        "Capture-Service",
        "Named Pipe wurde nicht bereit.",
        6
    )

    return false
}


; ============================================================
; Konfiguration
; ============================================================

CaptureIpcConfigure(paramsString)
{
    response :=
        CaptureIpcSendCommand(
            "CONFIGURE " . paramsString
        )

    return SubStr(response, 1, 2) = "OK"
}


; ============================================================
; START
; ============================================================

CaptureIpcStart()
{
    ; --------------------------------------------------------
    ; Capture-Service sicherstellen
    ;
    ; WICHTIG:
    ; Wireless-ADB und CONFIGURE (inkl. deviceSerial) sind
    ; bewusst NICHT mehr Teil dieser Funktion. Das passiert
    ; genau einmal vorher am Aufrufort (StartScrcpy), damit
    ; es exakt eine CONFIGURE- und eine START-Phase gibt.
    ; --------------------------------------------------------

    if !CaptureIpcEnsureServerRunning()
        return false


    ; --------------------------------------------------------
    ; Capture starten
    ; --------------------------------------------------------

    response :=
        CaptureIpcSendCommand("START")

    if (SubStr(response, 1, 2) = "OK")
        return true


    TrayTip(
        "Capture",
        "Capture-Start fehlgeschlagen.`n`n"
        . response,
        6
    )

    return false
}




; ============================================================
; STOP
; ============================================================

CaptureIpcStop()
{
    response :=
        CaptureIpcSendCommand("STOP")

    return SubStr(response, 1, 2) = "OK"
}


; ============================================================
; Aktuelle Sequenznummer
; ============================================================

CaptureIpcGetCurrentSeq()
{
    response :=
        CaptureIpcSendCommand("CURRENT_SEQ")

    if (
        response = ""
        || SubStr(response, 1, 3) != "OK "
    )
    {
        return -1
    }

    try
        return Integer(SubStr(response, 4))

    catch
        return -1
}


; ============================================================
; Delay
; ============================================================

CaptureIpcSetDelayFrames(delayFrames)
{
    Loop 5
    {
        response :=
            CaptureIpcSendCommand(
                "SET_DELAY_FRAMES " . delayFrames
            )

        if (SubStr(response, 1, 2) = "OK")
            return true

        Sleep(100)
    }

    return false
}


; ============================================================
; Fenster
; ============================================================

CaptureIpcSetWindowMode(mode)
{
    Loop 5
    {
        response :=
            CaptureIpcSendCommand(
                "SET_WINDOW_MODE " . mode
            )

        if (SubStr(response, 1, 2) = "OK")
            return true

        Sleep(100)
    }

    return false
}


CaptureIpcSetAlwaysOnTop(enabled)
{
    Loop 5
    {
        response :=
            CaptureIpcSendCommand(
                "SET_ALWAYS_ON_TOP "
                . (enabled ? "1" : "0")
            )

        if (SubStr(response, 1, 2) = "OK")
            return true

        Sleep(100)
    }

    return false
}