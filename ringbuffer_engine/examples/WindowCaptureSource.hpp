#pragma once

#ifdef _WIN32

#include <windows.h>

#ifndef PW_RENDERFULLCONTENT
#define PW_RENDERFULLCONTENT 0x00000002
#endif

#include <atomic>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "rbe/IFrameSink.hpp"


class WindowCaptureSource {

public:

    WindowCaptureSource(
        rbe::IFrameSink& sink,
        int fps,
        std::string windowTitleSubstring
    )
        :
        sink_(sink),
        frameIntervalUs_(fps > 0 ? 1'000'000 / fps : 0),
        titleSubstring_(std::move(windowTitleSubstring))
    {
    }


    void start() {

        running_ = true;

        worker_ = std::thread(
            [this] {
                run();
            }
        );
    }


    void stop() {

        running_ = false;

        if (worker_.joinable())
            worker_.join();
    }


    bool isWindowFound() const noexcept {

        return hwnd_.load(
            std::memory_order_acquire
        ) != nullptr;
    }


private:


    struct FindData {

        const std::string* needle;
        HWND result = nullptr;
    };



    static BOOL CALLBACK enumProc(
        HWND hwnd,
        LPARAM lparam
    ) {

        auto* data =
            reinterpret_cast<FindData*>(lparam);


        if (!IsWindowVisible(hwnd))
            return TRUE;


        char buf[256];

        int len =
            GetWindowTextA(
                hwnd,
                buf,
                sizeof(buf)
            );


        if (len <= 0)
            return TRUE;


        std::string title(
            buf,
            static_cast<size_t>(len)
        );


 	if (title == *data->needle)
        {
            data->result = hwnd;
            return FALSE;
        }


        return TRUE;
    }



    HWND findWindow() {


        FindData data{
            &titleSubstring_,
            nullptr
        };


        EnumWindows(
            &WindowCaptureSource::enumProc,
            reinterpret_cast<LPARAM>(&data)
        );


        return data.result;
    }




    void run() {


        const auto interval =
            std::chrono::microseconds(
                frameIntervalUs_
            );


        auto next =
            std::chrono::steady_clock::now();


        constexpr auto spinMargin =
            std::chrono::microseconds(1500);



        while (running_) {


            HWND hwnd =
                hwnd_.load(
                    std::memory_order_acquire
                );


            if (!hwnd || !IsWindow(hwnd)) {


                hwnd = findWindow();


                hwnd_.store(
                    hwnd,
                    std::memory_order_release
                );
            }



            if (hwnd) {

                captureFrame(hwnd);
            }



            next += interval;


            auto now =
                std::chrono::steady_clock::now();



            if (next <= now) {

                next = now;
                continue;
            }



            auto remaining =
                next - now;



            if (remaining > spinMargin) {

                std::this_thread::sleep_for(
                    remaining - spinMargin
                );
            }



            while (
                std::chrono::steady_clock::now()
                < next
            ) {

                std::this_thread::yield();
            }
        }
    }






    void captureFrame(HWND hwnd) {


        static uint64_t debugCounter = 0;



        auto frameStart =
            std::chrono::steady_clock::now();



        RECT clientRect;


        if (!GetClientRect(
                hwnd,
                &clientRect))
            return;



        const int width =
            clientRect.right -
            clientRect.left;


        const int height =
            clientRect.bottom -
            clientRect.top;



        if (width <= 0 || height <= 0)
            return;




        // Wichtig: wir greifen den Bildschirmbereich ab, in dem das Fenster
        // tatsaechlich liegt, statt PrintWindow zu benutzen. Grund: PrintWindow
        // liefert bei diesem Fenster nachweislich durchgehend schwarz - auch
        // mit bildschirmkompatibler Ziel-Bitmap. Alt+PrtScn (im Kern ein
        // Bildschirm-Ausschnitt) funktioniert dagegen zuverlaessig, also
        // nutzen wir denselben Ansatz. Einzige bekannte Einschraenkung:
        // Fenster, die waehrend der Aufnahme ueber dem Zielfenster liegen,
        // werden mit erfasst - dafuer ist das Ergebnis nie schwarz.
        POINT screenTopLeft{clientRect.left, clientRect.top};
        ClientToScreen(hwnd, &screenTopLeft);

        HDC hdcWindow =
            GetDC(nullptr);



        if (!hdcWindow)
            return;




        HDC hdcMem =
            CreateCompatibleDC(
                hdcWindow
            );



        HBITMAP hBitmap =
            CreateCompatibleBitmap(
                hdcWindow,
                width,
                height
            );



        HGDIOBJ old =
            SelectObject(
                hdcMem,
                hBitmap
            );





        //
        // BitBlt messen
        //

        auto printStart =
            std::chrono::steady_clock::now();



        BOOL ok =
            BitBlt(
                hdcMem,
                0, 0,
                width, height,
                hdcWindow,
                screenTopLeft.x, screenTopLeft.y,
                SRCCOPY | CAPTUREBLT
            );



        auto printEnd =
            std::chrono::steady_clock::now();



        double printMs =
            std::chrono::duration<double, std::milli>(
                printEnd - printStart
            ).count();




        if (!ok) {


            SelectObject(
                hdcMem,
                old
            );


            DeleteObject(hBitmap);

            DeleteDC(hdcMem);

            ReleaseDC(
                nullptr,
                hdcWindow
            );


            return;
        }





        BITMAPINFOHEADER bi{};


        bi.biSize =
            sizeof(BITMAPINFOHEADER);


        bi.biWidth =
            width;


        bi.biHeight =
            -height;


        bi.biPlanes = 1;


        bi.biBitCount = 24;


        bi.biCompression =
            BI_RGB;





        auto buffer =
            std::make_shared<std::vector<uint8_t>>(
                static_cast<size_t>(width) *
                static_cast<size_t>(height) *
                3
            );





        //
        // GetDIBits messen
        //

        auto dibStart =
            std::chrono::steady_clock::now();



        GetDIBits(
            hdcMem,
            hBitmap,
            0,
            static_cast<UINT>(height),
            buffer->data(),
            reinterpret_cast<BITMAPINFO*>(&bi),
            DIB_RGB_COLORS
        );



        auto dibEnd =
            std::chrono::steady_clock::now();



        double dibMs =
            std::chrono::duration<double, std::milli>(
                dibEnd - dibStart
            ).count();





        SelectObject(
            hdcMem,
            old
        );


        DeleteObject(hBitmap);


        DeleteDC(hdcMem);


        ReleaseDC(
            nullptr,
            hdcWindow
        );





        rbe::FrameMeta meta;


        meta.captureTime =
            std::chrono::steady_clock::now();


        meta.width =
            width;


        meta.height =
            height;


        meta.format =
            rbe::PixelFormat::BGR24;





        sink_.pushFrame(
            rbe::Frame(
                meta,
                buffer
            )
        );





        auto frameEnd =
            std::chrono::steady_clock::now();



        double totalMs =
            std::chrono::duration<double, std::milli>(
                frameEnd - frameStart
            ).count();




        debugCounter++;



        if (debugCounter % 60 == 0) {


            std::cout
                << "[Capture] "
                << "BitBlt: "
                << printMs
                << " ms | GetDIBits: "
                << dibMs
                << " ms | Gesamt: "
                << totalMs
                << " ms\n";
        }
    }





    rbe::IFrameSink& sink_;

    long frameIntervalUs_;

    std::string titleSubstring_;


    std::atomic<HWND> hwnd_{nullptr};

    std::atomic<bool> running_{false};


    std::thread worker_;

};



#endif