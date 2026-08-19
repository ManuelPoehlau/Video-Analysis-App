#include <iostream>
#include <fstream>
#include <vector>
#include "H264Decoder.h"

int main(int argc, char** argv) {
    std::string path = argc > 1 ? argv[1] : "test_input.h264";

    std::ifstream in(path, std::ios::binary);
    if (!in) {
        std::cerr << "Konnte " << path << " nicht oeffnen\n";
        return 1;
    }
    std::vector<uint8_t> fileData((std::istreambuf_iterator<char>(in)),
                                    std::istreambuf_iterator<char>());
    std::cout << "Eingabedatei: " << fileData.size() << " Bytes\n";

    H264Decoder decoder;
    std::string error;
    if (!decoder.init(error)) {
        std::cerr << "init() fehlgeschlagen: " << error << "\n";
        return 1;
    }

    int sessionStartCalls = 0;
    int lastWidth = 0, lastHeight = 0;
    decoder.setSessionCallback([&](int w, int h) {
        sessionStartCalls++;
        lastWidth = w;
        lastHeight = h;
        std::cout << "onSessionStart " << w << "x" << h << "\n";
    });

    int frameCount = 0;
    std::vector<uint8_t> firstFrameCopy;
    int firstFrameWidth = 0, firstFrameHeight = 0, firstFrameStride = 0;

    decoder.setFrameCallback([&](const FrameView& frame) {
        frameCount++;
        if (frameCount == 1) {
            firstFrameWidth = frame.width;
            firstFrameHeight = frame.height;
            firstFrameStride = frame.strideBytes;
            firstFrameCopy.assign(frame.data, frame.data + (size_t)frame.strideBytes * frame.height);
        }
    });

    // Absichtlich krumme Chunk-Groesse (nicht an NAL-Grenzen ausgerichtet),
    // um genau das Szenario von AdbTransport::read() nachzustellen.
    const size_t chunkSize = 4096;
    size_t offset = 0;
    while (offset < fileData.size()) {
        size_t n = std::min(chunkSize, fileData.size() - offset);
        if (!decoder.feed(fileData.data() + offset, (int)n, error)) {
            std::cerr << "feed() fehlgeschlagen: " << error << "\n";
            return 1;
        }
        offset += n;
    }

    std::cout << "Dekodierte Frames: " << frameCount << "\n";
    std::cout << "onSessionStart-Aufrufe: " << sessionStartCalls
               << " (letzte Aufloesung " << lastWidth << "x" << lastHeight << ")\n";

    if (frameCount == 0) {
        std::cerr << "FEHLER: keine Frames dekodiert\n";
        return 1;
    }

    // Ersten Frame als PPM speichern (BGR24 -> PPM braucht RGB, also Kanaele tauschen)
    std::ofstream ppm("first_frame.ppm", std::ios::binary);
    ppm << "P6\n" << firstFrameWidth << " " << firstFrameHeight << "\n255\n";
    for (int y = 0; y < firstFrameHeight; ++y) {
        const uint8_t* row = firstFrameCopy.data() + (size_t)y * firstFrameStride;
        for (int x = 0; x < firstFrameWidth; ++x) {
            uint8_t b = row[x * 3 + 0];
            uint8_t g = row[x * 3 + 1];
            uint8_t r = row[x * 3 + 2];
            ppm.put((char)r).put((char)g).put((char)b);
        }
    }
    std::cout << "Erster Frame gespeichert: first_frame.ppm ("
              << firstFrameWidth << "x" << firstFrameHeight << ")\n";

    return 0;
}
