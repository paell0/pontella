#include "backend.h"
#include <QGuiApplication>
#include <QProcess>
#include <QStandardPaths>
#include <QThread>
#include <QUuid>
#include <QVersionNumber>

namespace {
QByteArray ctl(const QStringList &args)
{
    QProcess proc;
    proc.start(QStringLiteral("hyprctl"), args, QIODevice::ReadOnly);
    if (!proc.waitForFinished(1800) || proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        proc.kill();
        proc.waitForFinished(500);
        return {};
    }
    return proc.readAllStandardOutput().trimmed();
}

struct Output {
    int id;
    QRect rect;
    bool headless;
};
using Outputs = QMap<QString, Output>;
Outputs monitors()
{
    Outputs result;
    for (const auto &item : QJsonDocument::fromJson(ctl({"-j", "monitors"})).array()) {
        const auto m = item.toObject();
        const double scale = m["scale"].toDouble();
        if (scale <= 0 || m["disabled"].toBool()) continue;
        QSize size(m["width"].toInt(), m["height"].toInt());
        if (m["transform"].toInt() & 1) size.transpose();
        const QRect rect(QPoint(m["x"].toInt(), m["y"].toInt()), size / scale);
        const auto name = m["name"].toString();
        if (!rect.isValid() || name.isEmpty() || result.contains(name)) return {};
        result.insert(name, {m["id"].toInt(-1), rect, m["hardwareDetails"].toObject()["backend"] == "headless"});
    }
    return result;
}

class Desktop final : public Target {
    Q_DECLARE_TR_FUNCTIONS(HyprDesktop)
    std::unique_ptr<Hypr::Input> seat;
    std::vector<std::unique_ptr<Hypr::Stream>> video;
    QMap<QString, int> owned;
    PointerFence fence;
    QRect desktop;
    bool mouse = false, remote = false;
    QDBusUnixFileDescriptor inhibitor;

    bool add(const QString &name, const Monitor &m, QPoint pos)
    {
        if (monitors().contains(name) || ctl({"output", "create", "headless", name}) != "ok") return false;
        auto current = monitors();
        for (int retry = 0; !current.contains(name) && retry < 5; ++retry) {
            QThread::msleep(20);
            current = monitors();
        }
        if (!current.contains(name)) return false;
        const auto out = current.value(name);
        if (!out.headless || out.id < 0) return false;
        owned.insert(name, out.id);
        // Only a locally generated UUID and integers enter the Lua expression.
        const auto rule = QStringLiteral("hl.monitor({output='%1',mode='%2x%3@60',position='%4x%5',scale=1})")
            .arg(name).arg(m.w).arg(m.h).arg(pos.x()).arg(pos.y());
        return ctl({"eval", rule}) == "ok";
    }

    bool configure(const QList<Monitor> &list)
    {
        // Require an explicit backend identity before creating any outputs.
        const auto local = monitors();
        if (list.isEmpty() || list.size() > Monitor::Max || local.isEmpty()) return false;
        if (QVersionNumber::fromString(QJsonDocument::fromJson(ctl({"-j", "version"})).object()["version"].toString())
            < QVersionNumber(0, 57, 2)) return false;
        seat = Hypr::input();
        if (!seat) return false;
        QRect all, requested;
        QList<QRect> occupied;
        for (const auto &o : local) { all |= o.rect; occupied << o.rect; }
        for (const auto &m : list) {
            if (!m.name.isEmpty() && !local.contains(m.name)) return false;
            if (m.name.isEmpty()) requested |= QRect(m.x, m.y, m.w, m.h);
        }
        QList<QPoint> positions;
        if (!list.first().name.isEmpty())
            positions = Layouts::placeBeside(list, local.value(list.first().name).rect, occupied);
        else
            for (const auto &m : list)
                positions << QPoint(m.x, m.y) - requested.topLeft() + QPoint(all.right() + 1, all.top());

        QStringList names;
        for (const auto &m : list) {
            auto name = m.name;
            if (name.isEmpty()) {
                name = "Pontella-" + QUuid::createUuid().toString(QUuid::Id128);
                if (!add(name, m, positions.takeFirst())) return false;
            }
            names << name;
        }

        // Output mode changes are asynchronous. Re-read logical coordinates after placement.
        QList<QRectF> bounds;
        for (int attempt = 0; attempt < 20; ++attempt) {
            const auto now = monitors();
            bounds.clear();
            for (int i = 0; i < names.size(); ++i) {
                const auto &name = names[i];
                if (!now.contains(name)) break;
                const auto o = now.value(name);
                if (owned.contains(name) && (!o.headless || owned[name] != o.id ||
                    o.rect.size() != QSize(list[i].w, list[i].h))) break;
                bounds << o.rect;
            }
            if (bounds.size() == names.size()) {
                for (const auto &o : now) desktop |= o.rect;
                break;
            }
            QThread::msleep(20);
        }
        if (bounds.size() != list.size()) return false;
        fence.setBounds(bounds);
        for (const auto &name : names) {
            const int index = int(video.size());
            auto &stream = video.emplace_back(std::make_unique<Hypr::Stream>(name));
            connect(stream.get(), &Hypr::Stream::encoded, this, [this, index](bool key, const QByteArray &data) {
                Q_EMIT packet(index, key, data);
            });
            connect(stream.get(), &Hypr::Stream::failed, this, [this] {
                QMetaObject::invokeMethod(this, [this] {
                    if (seat) Q_EMIT lost(tr("Hyprland could not share the display."));
                }, Qt::QueuedConnection);
            });
        }
        inhibitor = inhibitSleep();
        return true;
    }

    Hypr::Stream *channel(int n) { return n >= 0 && n < int(video.size()) ? video[n].get() : nullptr; }

public:
    ~Desktop() override { close(); }
    bool hasPermission() override { return hasHyprland() && !monitors().isEmpty(); }
    bool open(const QList<Monitor> &list, QString *error) override
    {
        close();
        if (configure(list)) return true;
        close();
        *error = tr("Hyprland could not share the display.");
        return false;
    }
    void close() override
    {
        mouse = remote = false;
        seat.reset();
        video.clear();
        desktop = {};
        inhibitor = {};
        for (auto it = owned.cbegin(); it != owned.cend(); ++it) {
            const auto now = monitors();
            const auto out = now.constFind(it.key());
            if (out != now.cend() && out->id == it.value() && out->headless)
                ctl({"output", "remove", it.key()});
        }
        owned.clear();
    }
    void startVideo(int n) override { if (auto *s = channel(n)) s->play(true); }
    void stopVideo(int n) override { if (auto *s = channel(n)) s->play(false); }
    void setPaused(int n, bool on) override { if (auto *s = channel(n)) s->pause(on); }
    void setControl(bool here) override { setRemoteInput(here, here); }
    void setRemoteInput(bool here, bool allowed) override
    {
        if (!seat) return;
        remote = here;
        if (!here) seat->release();
        const bool start = !mouse && here && allowed;
        mouse = here && allowed;
        if (start) { fence.center(); movePointer(0, 0); }
    }
    void movePointer(int dx, int dy) override
    {
        if (!mouse) return;
        int screen;
        seat->move(fence.move(dx, dy, &screen).toPoint(), desktop);
    }
    void mouseButton(quint16 code, bool down) override { if (seat && (mouse || !down)) seat->button(code, down); }
    void mouseWheel(int v, int h) override { if (mouse) seat->wheel(v, h); }
    void keyEvent(quint16 code, bool down) override { if (seat && (remote || !down)) seat->key(code, down); }
};
}

bool hasHyprland()
{
    return QGuiApplication::platformName() == "wayland" && !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE")
        && qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(':').contains("Hyprland", Qt::CaseInsensitive)
        && !QStandardPaths::findExecutable("hyprctl").isEmpty();
}

std::unique_ptr<Target> createHyprlandTarget() { return std::make_unique<Desktop>(); }
