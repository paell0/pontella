// Virtual displays, keyboard and mouse on Hyprland. Skeleton until the implementation is added.
#include "target_linux.h"
#include <QFileInfo>

namespace {
class HyprTarget : public Target
{
    Q_OBJECT
public:
    explicit HyprTarget(const QString &dir) : m_dir(dir) {}
    bool hasPermission() override { return true; }
    bool open(const QList<Monitor> &, QString *error) override
    {
        if (error) *error = QStringLiteral("not implemented");
        return false;
    }
    void close() override {}
    void startVideo(int) override {}
    void stopVideo(int) override {}
    void setPaused(int, bool) override {}
    void movePointer(int, int) override {}
    void mouseButton(quint16, bool) override {}
    void mouseWheel(int, int) override {}
    void keyEvent(quint16, bool) override {}
    void setControl(bool) override {}
private:
    const QString m_dir;
};
}

bool hasHyprland()
{
    const auto sig = qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE");
    if (sig.isEmpty()) return false;
    const auto runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (!runtime.isEmpty() && QFileInfo::exists(runtime + "/hypr/" + sig + "/.socket.sock")) return true;
    return QFileInfo::exists("/tmp/hypr/" + sig + "/.socket.sock");
}
std::unique_ptr<Target> createHyprTarget(const QString &dir) { return std::make_unique<HyprTarget>(dir); }
#include "target_hyprland.moc"
