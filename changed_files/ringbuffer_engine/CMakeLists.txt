cmake_minimum_required(VERSION 3.16)
project(ring_buffer_engine CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Analyse-Overlay-Modul: eigenstaendig, liegt als Geschwister-Ordner neben
# diesem Projekt (../analysis), analog zu VIDEO_CAPTURE_SOURCE_DIR weiter
# unten. Bewusst nicht Teil dieses Repos - siehe analyse-overlay.md fuer
# die Architekturentscheidung (getrennt vom Capture-/Playback-Stack, nur
# ueber PlaybackTimestampProvider.hpp als duenner Adapter verbunden).
set(ANALYSIS_DIR ${CMAKE_SOURCE_DIR}/../analysis)

add_library(rbe STATIC
    src/RingBufferEngine.cpp
    src/PlaybackController.cpp
    src/VideoViewer.cpp
    ${ANALYSIS_DIR}/AnalysisStore.cpp
    ${ANALYSIS_DIR}/AnalysisTool.cpp
    ${ANALYSIS_DIR}/AnalysisRenderer.cpp
    ${ANALYSIS_DIR}/AnalysisTimeMeasurement.cpp
)
target_include_directories(rbe PUBLIC include)

# Erlaubt #include "analysis/AnalysisStore.h" (u.a. aus VideoViewer.hpp und
# PlaybackTimestampProvider.hpp) - der Include-Pfad zeigt auf den
# Elternordner von analysis/, nicht auf analysis/ selbst.
target_include_directories(rbe PUBLIC ${CMAKE_SOURCE_DIR}/..)

find_package(Threads REQUIRED)
target_link_libraries(rbe PUBLIC Threads::Threads)
if(WIN32)
    target_link_libraries(rbe PUBLIC gdi32 user32)
endif()

add_executable(rbe_example examples/main.cpp)
target_link_libraries(rbe_example PRIVATE rbe)

add_executable(rbe_stress_test examples/stress_test.cpp)
target_link_libraries(rbe_stress_test PRIVATE rbe)
if(WIN32)
    target_link_libraries(rbe_stress_test PRIVATE psapi)
endif()

if(WIN32)
    add_executable(rbe_window_capture_demo examples/window_capture_demo.cpp)
    target_link_libraries(rbe_window_capture_demo PRIVATE rbe gdi32 user32)

    add_executable(rbe_live_viewer_demo examples/live_viewer_demo.cpp)
    target_link_libraries(rbe_live_viewer_demo PRIVATE rbe gdi32 user32)

    # VideoCaptureSource: eigenstaendiges Modul, liegt als Geschwister-Ordner
    # neben diesem Projekt (../VideoCaptureSource/Capture). Bewusst NICHT
    # Teil dieses Repos - siehe video-capture-source.md fuer die
    # Architekturentscheidung (unabhaengig kompilierbar, nur ueber
    # ScrcpyCaptureSink.hpp als duenner Adapter verbunden).
    set(VIDEO_CAPTURE_SOURCE_DIR ${CMAKE_SOURCE_DIR}/../VideoCaptureSource/Capture)

    if(EXISTS ${VIDEO_CAPTURE_SOURCE_DIR}/ScrcpyStreamSource.cpp)
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET
            libavformat
            libavcodec
            libswscale
            libavutil
        )

        add_executable(rbe_scrcpy_ringbuffer_demo
            examples/scrcpy_ringbuffer_demo.cpp
            ${VIDEO_CAPTURE_SOURCE_DIR}/AdbTransport.cpp
            ${VIDEO_CAPTURE_SOURCE_DIR}/H264Decoder.cpp
            ${VIDEO_CAPTURE_SOURCE_DIR}/CaptureSession.cpp
            ${VIDEO_CAPTURE_SOURCE_DIR}/ScrcpyStreamSource.cpp
        )
        target_include_directories(rbe_scrcpy_ringbuffer_demo PRIVATE ${VIDEO_CAPTURE_SOURCE_DIR})
        target_link_libraries(rbe_scrcpy_ringbuffer_demo PRIVATE rbe PkgConfig::FFMPEG ws2_32)

        add_executable(rbe_scrcpy_camera_viewer
            examples/scrcpy_camera_viewer.cpp
            ${VIDEO_CAPTURE_SOURCE_DIR}/AdbTransport.cpp
            ${VIDEO_CAPTURE_SOURCE_DIR}/H264Decoder.cpp
            ${VIDEO_CAPTURE_SOURCE_DIR}/CaptureSession.cpp
            ${VIDEO_CAPTURE_SOURCE_DIR}/ScrcpyStreamSource.cpp
        )
        target_include_directories(rbe_scrcpy_camera_viewer PRIVATE ${VIDEO_CAPTURE_SOURCE_DIR})
        target_link_libraries(rbe_scrcpy_camera_viewer PRIVATE rbe PkgConfig::FFMPEG ws2_32)

        # IPC-Bruecke zu ScrcpyDartTrainer (AHK): Named Pipe, Schritt 1 -
        # nur lesende Kommandos (START/STOP/STATUS/CURRENT_SEQ), noch ohne
        # DUMP_CLIP/Encoder (folgt in Schritt 2+3).
        add_executable(rbe_capture_ipc_server
            examples/capture_ipc_server.cpp
            ${VIDEO_CAPTURE_SOURCE_DIR}/AdbTransport.cpp
            ${VIDEO_CAPTURE_SOURCE_DIR}/H264Decoder.cpp
            ${VIDEO_CAPTURE_SOURCE_DIR}/CaptureSession.cpp
            ${VIDEO_CAPTURE_SOURCE_DIR}/ScrcpyStreamSource.cpp
        )
        target_include_directories(rbe_capture_ipc_server PRIVATE ${VIDEO_CAPTURE_SOURCE_DIR})
        target_link_libraries(rbe_capture_ipc_server PRIVATE rbe PkgConfig::FFMPEG ws2_32)
        # Kombinierter Dienst fuer den echten Trainingsbetrieb: VideoViewer
        # + Named-Pipe-IPC in EINEM Prozess/EINER CaptureSession (ersetzt
        # das alte scrcpy.exe im Training). rbe_scrcpy_camera_viewer und
        # rbe_capture_ipc_server bleiben als getrennte Debug-/Demo-Tools
        # bestehen, werden vom Training aber nicht mehr verwendet.
        add_executable(rbe_capture_service
            examples/capture_service.cpp
            ${VIDEO_CAPTURE_SOURCE_DIR}/AdbTransport.cpp
            ${VIDEO_CAPTURE_SOURCE_DIR}/H264Decoder.cpp
            ${VIDEO_CAPTURE_SOURCE_DIR}/CaptureSession.cpp
            ${VIDEO_CAPTURE_SOURCE_DIR}/ScrcpyStreamSource.cpp
            ${VIDEO_CAPTURE_SOURCE_DIR}/SessionRecorder.cpp
        )
        target_include_directories(rbe_capture_service PRIVATE ${VIDEO_CAPTURE_SOURCE_DIR})
        target_link_libraries(rbe_capture_service PRIVATE rbe PkgConfig::FFMPEG ws2_32)
    else()
        message(STATUS "VideoCaptureSource nicht gefunden unter ${VIDEO_CAPTURE_SOURCE_DIR} "
                        "- scrcpy-Demos werden uebersprungen.")
    endif()
endif()