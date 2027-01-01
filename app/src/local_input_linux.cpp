// On Wayland no app sees input outside its windows: pontella-bothctrl reads the real devices and reports it.
// Input from the peer enters through the compositor and bypasses them.
#include "local_input.h"
#include <QFile>
#include <QProcess>

// From the package or from install-system.sh
QString bothCtrlPath()
{
    for (const char *p : {"/usr/lib/pontella/pontella-bothctrl", "/usr/local/bin/pontella-bothctrl", "/usr/local/bin/pontella-dosctrl"}) if (QFile::exists(p)) return p;
    return {};
}

namespace {
class LinuxLocalInput : public LocalInput
{
public:
    LinuxLocalInput()
    {
        connect(&m_proc, &QProcess::readyReadStandardOutput, this, [this] { m_proc.readAllStandardOutput(); Q_EMIT used(); });
        m_proc.start(bothCtrlPath(), {"actividad"});
    }
    ~LinuxLocalInput() override
    {
        m_proc.disconnect(this);
        m_proc.closeWriteChannel();
        if (m_proc.state() != QProcess::NotRunning && !m_proc.waitForFinished(500)) m_proc.kill();
    }
    bool valid() { return m_proc.waitForStarted(1000); }
private:
    QProcess m_proc;
};
}

std::unique_ptr<LocalInput> LocalInput::create()
{
    if (bothCtrlPath().isEmpty()) return nullptr;
    auto m = std::make_unique<LinuxLocalInput>();
    if (!m->valid()) return nullptr;
    return m;
}
