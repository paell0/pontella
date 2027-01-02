#pragma once
// Sound and camera. The lending side provides real devices; the using side creates virtual ones visible to all apps.
// Each system provides its own; create() returns null if unsupported here.
#include <QJsonObject>
#include <QMutex>
#include <QObject>
#include <QStringList>
#include <memory>
#include <vector>

// Lending side: 48 kHz, 16-bit PCM (stereo output, mono mic)
class AudioOutput : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    static std::unique_ptr<AudioOutput> create();
    virtual void play(const QByteArray &pcm) = 0;
};
class AudioInput : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    static std::unique_ptr<AudioInput> create();
    virtual void setOpen(bool on) = 0; // only while someone is listening on the other peer
Q_SIGNALS:
    void chunk(const QByteArray &pcm);
#ifdef Q_OS_MACOS
    void openFailed();
#endif
};
class Camera : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    struct Info { QString id, name; };
    static QList<Info> list(); // turns none on
    static std::unique_ptr<Camera> create(const QString &id = {});
    virtual void setActive(bool on) = 0;
    virtual void applyControls(const QJsonObject &o) = 0;
    virtual void requestKeyframe() = 0;
Q_SIGNALS:
    void frame(bool keyframe, const QByteArray &h264);
    void report(const QJsonObject &o); // {error} or {nueva, capacidades, valores, fabrica}
};

class VirtualAudio : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    static std::unique_ptr<VirtualAudio> create(const QString &dir);
    virtual bool open(const QString &peerName) = 0;
    virtual void pushVoice(const QByteArray &pcm) = 0;
    virtual bool micInUse() const = 0;
Q_SIGNALS:
    void audioOut(const QByteArray &pcm);
    void micActive(bool on);
};
class VirtualCamera : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    static std::unique_ptr<VirtualCamera> create(const QString &dir);
    virtual bool open() = 0;
    virtual void pushFrame(const QByteArray &h264) = 0;
    virtual void onReport(const QJsonObject &o) = 0;
    virtual bool inUse() const = 0;
#ifdef Q_OS_MACOS
    virtual void setViewerOpen(bool) {}
#endif
Q_SIGNALS:
    void needed(bool on);
    void setControls(const QJsonObject &o);
#ifdef Q_OS_MACOS
    void videoFailed();
#endif
};

// Audio jitter buffer: grows if the network stutters, and playback rate nudges slightly to avoid building up lag
class AudioJitterBuffer
{
public:
    void push(const QByteArray &pcm);
    void pop(float *stereo, int n); // n frames per channel; silence if empty
    struct Stats { int underruns; double ms, target; };
    Stats stats() const;
private:
    static constexpr int Size = 1 << 16; // frames per channel
    mutable QMutex m_mu;
    std::vector<float> m_buf = std::vector<float>(Size * 2);
    qint64 m_w = 0, m_r = 0, m_clock = 0, m_emptyAt = -1;
    double m_frac = 0, m_avg = 0;
    int m_target = 2400, m_underruns = 0;
    bool m_playing = false;
};

// NV12 frames to H.264, without buffering ahead
class Encoder
{
public:
    Encoder(int w, int h, int fps, int bitrate, const QString &only = {}); // "only": that encoder and no other, for tests
    struct Screen {}; // for a display: no bitrate cap, and hardware-accelerated if available
    Encoder(int w, int h, Screen, const QString &only = {}, bool baseline = false);
    ~Encoder();
    bool valid() const;
    QString name() const;
    struct Packet { bool keyframe; QByteArray data; };
    QList<Packet> encodeNv12(const uint8_t *y, int strideY, const uint8_t *uv, int strideUv, bool keyframe);
    QList<Packet> encodeBgrx(const uint8_t *p, int stride, bool keyframe);
private:
    QList<Packet> encode(bool keyframe);
    struct Impl;
    std::unique_ptr<Impl> d;
};
