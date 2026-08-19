#include "SessionRecorder.h"

#include <chrono>
#include <cstring>
#include <iostream>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
}

namespace {

int64_t nowMicros() {
    return std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

// Obergrenze fuer die Queue Capture-Thread -> Writer-Thread. Bei ~8 Mbit/s
// Stream-Bitrate entspricht das >30 Sekunden Rueckstau - wird sie erreicht,
// kommt der Writer dauerhaft nicht hinterher (Platte defekt/voll) und die
// Aufnahme wird als fehlgeschlagen beendet, statt unbegrenzt RAM zu belegen.
constexpr size_t kMaxQueuedBytes = 32 * 1024 * 1024;

// Iteriert ueber die NAL-Units einer Annex-B-Access-Unit (3- oder 4-Byte-
// Startcodes) und ruft fn(nalType, nalStartInklStartcode, nalSizeInklStartcode).
template <typename Fn>
void forEachNal(const uint8_t* data, int size, Fn fn) {
    int i = 0;
    int nalStart = -1;
    while (i + 3 <= size) {
        int scLen = 0;
        if (data[i] == 0 && data[i + 1] == 0 && data[i + 2] == 1) {
            scLen = 3;
        } else if (i + 4 <= size && data[i] == 0 && data[i + 1] == 0 &&
                   data[i + 2] == 0 && data[i + 3] == 1) {
            scLen = 4;
        }
        if (scLen == 0) {
            ++i;
            continue;
        }
        if (nalStart >= 0) {
            fn(data[nalStart + (data[nalStart + 2] == 1 ? 3 : 4)] & 0x1F,
               data + nalStart, i - nalStart);
        }
        nalStart = i;
        i += scLen;
    }
    if (nalStart >= 0 && nalStart < size) {
        int header = nalStart + (data[nalStart + 2] == 1 ? 3 : 4);
        if (header < size) {
            fn(data[header] & 0x1F, data + nalStart, size - nalStart);
        }
    }
}

bool containsIdr(const uint8_t* data, int size) {
    bool idr = false;
    forEachNal(data, size, [&](int type, const uint8_t*, int) {
        if (type == 5) idr = true;
    });
    return idr;
}

// Extrahiert SPS+PPS (inkl. Startcodes) aus einer Access Unit als
// Extradata-Puffer. Liefert leeren Vektor, wenn nicht beides vorhanden ist.
std::vector<uint8_t> extractSpsPps(const uint8_t* data, int size) {
    std::vector<uint8_t> out;
    bool haveSps = false, havePps = false;
    forEachNal(data, size, [&](int type, const uint8_t* nal, int nalSize) {
        if (type == 7 || type == 8) {
            out.insert(out.end(), nal, nal + nalSize);
            if (type == 7) haveSps = true;
            if (type == 8) havePps = true;
        }
    });
    if (!haveSps || !havePps) out.clear();
    return out;
}

} // namespace

SessionRecorder::SessionRecorder(std::string outputPath)
    : outputPath_(std::move(outputPath)) {}

SessionRecorder::~SessionRecorder() {
    onStreamEnd(); // Sicherheitsnetz, falls der Aufrufer onStreamEnd vergisst
}

bool SessionRecorder::failed() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return failed_;
}

uint64_t SessionRecorder::bytesWritten() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return bytesWritten_;
}

void SessionRecorder::onStreamStart() {
    if (writerStarted_) return; // Recorder ist einweg - ein Stream pro Instanz
    writerStarted_ = true;
    writerThread_ = std::thread(&SessionRecorder::writerLoop, this);
}

void SessionRecorder::onStreamData(const uint8_t* data, int size) {
    if (size <= 0) return;
    Chunk chunk;
    chunk.data.assign(data, data + size);
    chunk.arrivalUs = nowMicros();

    std::lock_guard<std::mutex> lock(mutex_);
    if (failed_ || stopRequested_) return;
    if (queuedBytes_ + chunk.data.size() > kMaxQueuedBytes) {
        // Nicht blockieren und nicht mitten im Stream Luecken erzeugen
        // (ergaebe kaputte Referenzframes) - Aufnahme kontrolliert beenden.
        failed_ = true;
        std::cerr << "[SessionRecorder] Queue-Ueberlauf (>" << kMaxQueuedBytes
                  << " Bytes) - Aufnahme abgebrochen: " << outputPath_ << "\n";
        queue_.clear();
        queuedBytes_ = 0;
        cv_.notify_all();
        return;
    }
    queuedBytes_ += chunk.data.size();
    queue_.push_back(std::move(chunk));
    cv_.notify_all();
}

void SessionRecorder::onStreamEnd() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopRequested_ && !writerThread_.joinable()) return;
        stopRequested_ = true;
        cv_.notify_all();
    }
    if (writerThread_.joinable()) {
        writerThread_.join(); // Writer arbeitet die Queue ab und finalisiert
    }
}

void SessionRecorder::fail(const std::string& message) {
    std::cerr << "[SessionRecorder] " << message << " (" << outputPath_ << ")\n";
    finalizeMuxer();
    std::lock_guard<std::mutex> lock(mutex_);
    failed_ = true;
    queue_.clear();
    queuedBytes_ = 0;
}

void SessionRecorder::writerLoop() {
    parser_ = av_parser_init(AV_CODEC_ID_H264);
    const AVCodec* codec = avcodec_find_decoder(AV_CODEC_ID_H264);
    // Der Parser braucht nur einen (nicht geoeffneten) Codec-Kontext als
    // Traeger fuer Stream-Parameter - es wird nichts dekodiert.
    parserCodecCtx_ = codec ? avcodec_alloc_context3(codec) : nullptr;
    packet_ = av_packet_alloc();
    if (!parser_ || !parserCodecCtx_ || !packet_) {
        fail("FFmpeg-Initialisierung fehlgeschlagen (Parser/Kontext/Paket)");
    }

    while (true) {
        Chunk chunk;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this] {
                return !queue_.empty() || stopRequested_ || failed_;
            });
            if (failed_) {
                // Nur noch entleeren, bis Stop kommt.
                queue_.clear();
                queuedBytes_ = 0;
                if (stopRequested_) break;
                continue;
            }
            if (queue_.empty()) {
                if (stopRequested_) break;
                continue;
            }
            chunk = std::move(queue_.front());
            queue_.pop_front();
            queuedBytes_ -= chunk.data.size();
        }
        processChunk(chunk.data.data(), static_cast<int>(chunk.data.size()),
                     chunk.arrivalUs);
    }

    if (!failed()) {
        // Parser-Flush: letzte gepufferte Access Unit herausholen.
        processChunk(nullptr, 0, nowMicros());
    }
    finalizeMuxer();

    if (packet_) av_packet_free(&packet_);
    if (parserCodecCtx_) avcodec_free_context(&parserCodecCtx_);
    if (parser_) { av_parser_close(parser_); parser_ = nullptr; }
}

void SessionRecorder::processChunk(const uint8_t* data, int size,
                                   int64_t arrivalUs) {
    static const uint8_t kEmpty[1] = {0};
    const uint8_t* cursor = data ? data : kEmpty; // size 0 = Flush (EOF)
    int remaining = size;

    do {
        uint8_t* outData = nullptr;
        int outSize = 0;
        int consumed = av_parser_parse2(parser_, parserCodecCtx_, &outData,
                                        &outSize, cursor, remaining,
                                        AV_NOPTS_VALUE, AV_NOPTS_VALUE, 0);
        if (consumed < 0) {
            fail("av_parser_parse2 fehlgeschlagen");
            return;
        }
        cursor += consumed;
        remaining -= consumed;

        if (outSize > 0) {
            handleAccessUnit(outData, outSize, arrivalUs);
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (failed_) return;
            }
        }
    } while (remaining > 0);
}

bool SessionRecorder::ensureMuxer(const uint8_t* auData, int auSize,
                                  std::string& errorOut) {
    if (headerWritten_) return true;

    // Erst ab dem ersten Keyframe (IDR) aufnehmen - alles davor waere ohne
    // Referenzen ohnehin nicht dekodierbar. scrcpy beginnt den Stream mit
    // SPS+PPS+IDR, in der Praxis wird also nichts verworfen.
    if (!containsIdr(auData, auSize)) {
        errorOut.clear(); // kein Fehler, nur noch warten
        return false;
    }

    std::vector<uint8_t> extradata = extractSpsPps(auData, auSize);
    if (extradata.empty()) {
        errorOut.clear();
        return false; // IDR ohne SPS/PPS im selben AU - naechsten abwarten
    }

    if (parser_->width <= 0 || parser_->height <= 0) {
        errorOut.clear();
        return false; // Parser hat die Aufloesung noch nicht aus dem SPS
    }

    int ret = avformat_alloc_output_context2(&formatCtx_, nullptr, "matroska",
                                             outputPath_.c_str());
    if (ret < 0 || !formatCtx_) {
        errorOut = "avformat_alloc_output_context2 fehlgeschlagen";
        return false;
    }

    stream_ = avformat_new_stream(formatCtx_, nullptr);
    if (!stream_) {
        errorOut = "avformat_new_stream fehlgeschlagen";
        return false;
    }

    AVCodecParameters* par = stream_->codecpar;
    par->codec_type = AVMEDIA_TYPE_VIDEO;
    par->codec_id = AV_CODEC_ID_H264;
    par->width = parser_->width;
    par->height = parser_->height;
    par->extradata = static_cast<uint8_t*>(
        av_mallocz(extradata.size() + AV_INPUT_BUFFER_PADDING_SIZE));
    if (!par->extradata) {
        errorOut = "Extradata-Allokation fehlgeschlagen";
        return false;
    }
    std::memcpy(par->extradata, extradata.data(), extradata.size());
    par->extradata_size = static_cast<int>(extradata.size());

    // Matroska arbeitet timestamp-basiert (Standard-Timebase 1 ms), eine
    // Framerate muss nicht deklariert werden - VFR ist ausdruecklich ok.
    stream_->time_base = AVRational{1, 1000};

    ret = avio_open(&formatCtx_->pb, outputPath_.c_str(), AVIO_FLAG_WRITE);
    if (ret < 0) {
        errorOut = "Ausgabedatei konnte nicht geoeffnet werden: " + outputPath_;
        return false;
    }

    ret = avformat_write_header(formatCtx_, nullptr);
    if (ret < 0) {
        errorOut = "avformat_write_header fehlgeschlagen";
        return false;
    }

    headerWritten_ = true;
    std::cout << "[SessionRecorder] Aufnahme laeuft: " << outputPath_ << " ("
              << par->width << "x" << par->height << ")\n";
    return true;
}

void SessionRecorder::handleAccessUnit(const uint8_t* data, int size,
                                       int64_t arrivalUs) {
    std::string error;
    if (!ensureMuxer(data, size, error)) {
        if (!error.empty()) fail(error);
        return; // noch kein Keyframe/SPS/PPS - AU verwerfen
    }

    if (firstAuArrivalUs_ < 0) firstAuArrivalUs_ = arrivalUs;

    // raw_stream=true liefert keine PTS im Stream - wir stempeln jede Access
    // Unit mit ihrer Ankunftszeit (steady_clock). Streng monoton halten,
    // damit der Muxer nie gleiche/zurueckspringende Timestamps sieht.
    int64_t ptsMs = (arrivalUs - firstAuArrivalUs_) / 1000;
    if (ptsMs <= lastPtsMs_) ptsMs = lastPtsMs_ + 1;
    lastPtsMs_ = ptsMs;

    uint8_t* buf = static_cast<uint8_t*>(
        av_malloc(static_cast<size_t>(size) + AV_INPUT_BUFFER_PADDING_SIZE));
    if (!buf) {
        fail("Paket-Allokation fehlgeschlagen");
        return;
    }
    std::memcpy(buf, data, static_cast<size_t>(size));
    std::memset(buf + size, 0, AV_INPUT_BUFFER_PADDING_SIZE);
    if (av_packet_from_data(packet_, buf, size) < 0) {
        av_free(buf);
        fail("av_packet_from_data fehlgeschlagen");
        return;
    }

    // Kein B-Frame-Reordering im scrcpy-Realtime-Stream -> DTS = PTS.
    packet_->pts = ptsMs;
    packet_->dts = ptsMs;
    packet_->stream_index = stream_->index;
    if (containsIdr(data, size)) {
        packet_->flags |= AV_PKT_FLAG_KEY;
    }

    int ret = av_interleaved_write_frame(formatCtx_, packet_);
    av_packet_unref(packet_);
    if (ret < 0) {
        fail("av_interleaved_write_frame fehlgeschlagen (Platte voll?)");
        return;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    bytesWritten_ += static_cast<uint64_t>(size);
}

void SessionRecorder::finalizeMuxer() {
    if (formatCtx_) {
        if (headerWritten_) {
            av_write_trailer(formatCtx_); // schreibt auch Cues/Seek-Index
            std::cout << "[SessionRecorder] Aufnahme finalisiert: "
                      << outputPath_ << "\n";
        }
        if (formatCtx_->pb) {
            avio_closep(&formatCtx_->pb);
        }
        avformat_free_context(formatCtx_);
        formatCtx_ = nullptr;
        stream_ = nullptr;
        headerWritten_ = false;
    }
}
