#pragma once
// On the using side: notifies when its owner touches their own mouse, trackpad or keyboard. Peer input doesn't count.
// Only reports that it happened: neither which key nor where the pointer goes.
#include <QObject>
#include <memory>

class LocalInput : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    static std::unique_ptr<LocalInput> create(); // null if the system doesn't support it
Q_SIGNALS:
    void used(); // on start, and several times per second while it continues
};
#ifdef Q_OS_LINUX
QString bothCtrlPath(); // path to pontella-bothctrl; empty if missing
#endif
