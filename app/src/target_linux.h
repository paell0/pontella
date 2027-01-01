#pragma once
// Common code for Linux desktops
#include "layout.h"
#include "target.h"
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDBusUnixFileDescriptor>

#ifdef PONTELLA_KDE
bool hasKwin();
std::unique_ptr<Target> createKwinTarget(const QString &dir);
#endif
#ifdef PONTELLA_HYPRLAND
bool hasHyprland();
std::unique_ptr<Target> createHyprTarget(const QString &dir);
std::unique_ptr<ClipboardBackend> createHyprClipboard(); // for Hyprland; wl-clipboard only if data_control is missing
struct HyprOutputCheck {
    QString name;
    bool present = false;
    bool disabled = false;
    int width = 0, height = 0;
    int requestedWidth = 0, requestedHeight = 0;
};
QString hyprlandOutputError(const HyprOutputCheck &check);
#endif
bool hasGnome();
std::unique_ptr<Target> createGnomeTarget(const QString &dir);
std::unique_ptr<ClipboardBackend> createGnomeClipboard(); // for the lending side; null if unavailable
QString gnomePrimaryMonitor();

// While the returned object is held, the computer won't suspend
inline QDBusUnixFileDescriptor inhibitSleep()
{
    QDBusInterface lg("org.freedesktop.login1", "/org/freedesktop/login1", "org.freedesktop.login1.Manager", QDBusConnection::systemBus());
    const QDBusReply<QDBusUnixFileDescriptor> r = lg.call("Inhibit", "sleep:idle", "Pontella", Target::tr("Another computer's monitors are in use"), "block");
    return r.isValid() ? r.value() : QDBusUnixFileDescriptor();
}

// Lending side: also prevent screen blanking and locking
struct AwakeGuard {
    QDBusUnixFileDescriptor f = inhibitSleep();
    uint cookie = 0;
    AwakeGuard()
    {
        const QDBusReply<uint> r = screenSaver().call("Inhibit", "Pontella", Target::tr("The monitors are on loan"));
        if (r.isValid()) cookie = r.value();
    }
    ~AwakeGuard() { if (cookie) screenSaver().call(QDBus::NoBlock, "UnInhibit", cookie); }
    static std::shared_ptr<void> keep() { return std::make_shared<AwakeGuard>(); }
    static QDBusInterface &screenSaver() { static QDBusInterface i("org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver", "org.freedesktop.ScreenSaver"); return i; }
};
