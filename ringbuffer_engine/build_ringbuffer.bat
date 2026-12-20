@echo off
setlocal

title RingBufferEngine Build

rem Projektordner = Ordner, in dem diese .bat liegt (ohne abschliessenden Backslash).
rem Baut von dort aus nach build\ - egal, wo das Repo liegt.
set "PROJECT_DIR=%~dp0"
set "PROJECT_DIR=%PROJECT_DIR:~0,-1%"
set "BUILD_DIR=%PROJECT_DIR%\build"
set "MSYS2_BASH=C:\msys64\usr\bin\bash.exe"

echo.
echo ==========================================
echo   RingBufferEngine - Build
echo ==========================================
echo.

if not exist "%MSYS2_BASH%" (
    echo FEHLER: MSYS2 Bash nicht gefunden:
    echo %MSYS2_BASH%
    echo.
    pause
    exit /b 1
)

if not exist "%PROJECT_DIR%\CMakeLists.txt" (
    echo FEHLER: CMakeLists.txt nicht gefunden:
    echo %PROJECT_DIR%\CMakeLists.txt
    echo.
    pause
    exit /b 1
)

echo [1/2] CMake konfigurieren...
echo.

"%MSYS2_BASH%" -lc "export PATH=/ucrt64/bin:/usr/bin:$PATH && cd '%PROJECT_DIR%' && cmake -S . -B build -G Ninja"

if errorlevel 1 (
    echo.
    echo ==========================================
    echo   CMAKE-KONFIGURATION FEHLGESCHLAGEN
    echo ==========================================
    echo.
    pause
    exit /b 1
)

echo.
echo [2/2] rbe_capture_service bauen...
echo.

"%MSYS2_BASH%" -lc "export PATH=/ucrt64/bin:/usr/bin:$PATH && cd '%PROJECT_DIR%' && cmake --build build --target rbe_capture_service -j4"

if errorlevel 1 (
    echo.
    echo ==========================================
    echo   BUILD FEHLGESCHLAGEN
    echo ==========================================
    echo.
    pause
    exit /b 1
)

echo.
echo ==========================================
echo   BUILD ERFOLGREICH
echo ==========================================
echo.

if exist "%BUILD_DIR%\rbe_capture_service.exe" (
    echo EXE gefunden:
    echo %BUILD_DIR%\rbe_capture_service.exe
) else (
    echo FEHLER: EXE wurde nicht erzeugt!
    echo.
    pause
    exit /b 1
)

echo.
pause