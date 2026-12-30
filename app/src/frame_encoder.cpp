#include "frame_encoder.h"
#include "devices.h"
#include <QCoreApplication>
#include <QDebug>

FrameEncoder::FrameEncoder(QObject *parent) : QObject(parent) {}
FrameEncoder::~FrameEncoder() = default;

void FrameEncoder::pushBgrx(const std::vector<uint8_t> &bgrx, QSize size, bool keyframe)
{
    if (m_broken) return;
    if (!m_enc || m_size != size) { // when mirroring, the user can change its resolution
        m_size = size;
        keyframe = true;
        m_enc.reset();
        m_enc = std::make_unique<Encoder>(size.width() & ~1, size.height() & ~1, Encoder::Screen{});
        if (!m_enc->valid()) {
            m_broken = true;
            // Keep the existing PwVideo translation context used by GNOME and KWin
            Q_EMIT failed(QCoreApplication::translate("PwVideo", "The picture can't be compressed."));
            return;
        }
        qInfo("%dx%d display: %s", size.width(), size.height(), qPrintable(m_enc->name()));
    }
    for (const auto &t : m_enc->encodeBgrx(bgrx.data(), size.width() * 4, keyframe))
        Q_EMIT packet(t.keyframe, t.data);
}
