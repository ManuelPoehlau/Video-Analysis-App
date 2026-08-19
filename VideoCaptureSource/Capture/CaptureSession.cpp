#include "CaptureSession.h"

CaptureSession::CaptureSession(std::unique_ptr<IVideoSource> source, IFrameSink& sink)
    : source_(std::move(source)), sink_(sink) {
}

CaptureSession::~CaptureSession() {
    // Sicherheitsnetz: falls der Aufrufer stop() vergisst, hier trotzdem
    // sauber beenden statt einer laufenden Quelle beim Zerstören zuzusehen.
    if (source_ && source_->isRunning()) {
        source_->stop();
    }
}

bool CaptureSession::start() {
    if (!source_) {
        return false;
    }
    return source_->start(sink_);
}

void CaptureSession::stop() {
    if (source_) {
        source_->stop();
    }
}

bool CaptureSession::isRunning() const {
    return source_ && source_->isRunning();
}
