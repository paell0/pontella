#pragma once
// Encodes BGRX frames of one display to H.264, recreating the encoder if the size changes.
#include <QByteArray>
#include <QObject>
#include <QSize>
#include <memory>
#include <vector>

class Encoder;

class FrameEncoder : public QObject
{
    Q_OBJECT
public:
    explicit FrameEncoder(QObject *parent = nullptr);
    ~FrameEncoder() override;
    // Called from the source's thread, never concurrently.
    void pushBgrx(const std::vector<uint8_t> &bgrx, QSize size, bool keyframe);
Q_SIGNALS:
    void packet(bool keyframe, const QByteArray &h264);
    void failed(const QString &why);
private:
    std::unique_ptr<Encoder> m_enc;
    QSize m_size;
    bool m_broken = false;
};
