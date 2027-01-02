#include "language.h"
#include "notify.h"
#include "window.h"
#ifdef Q_OS_WIN
#include "virtual_displays_win.h"
#elif defined(Q_OS_MACOS)
#include "macos/mac.h"
#endif
#ifdef Q_OS_LINUX
#include <QStandardPaths>
#include <cerrno>
#include <sys/stat.h>
#endif
#include <QApplication>
#include <QCommandLineParser>
#include <QMessageBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTextStream>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>

struct Strings { Q_DECLARE_TR_FUNCTIONS(Strings) };

static int runPontella(QApplication &a)
{
    QApplication::setApplicationName("Pontella");
    QGuiApplication::setDesktopFileName("io.github.paell0.Pontella");
    QApplication::setApplicationVersion(PONTELLA_VERSION);
    // Language goes first: help text is translated too
    const auto args = QCoreApplication::arguments();
    QString lang;
    for (int i = 1; i < args.size(); ++i) for (const QString o : {"--lang", "--idioma"}) {
        if (args[i] == o) lang = args.value(i + 1);
        else if (args[i].startsWith(o + '=')) lang = args[i].mid(o.size() + 1);
    }
    Language::apply(lang);
    QCommandLineParser p;
    p.addHelpOption();
    p.addVersionOption();
    const QCommandLineOption dirOpt({"dir", "carpeta"}, Strings::tr("Testing: where to keep the identity and the computers."), Strings::tr("path"));
    const QCommandLineOption portOpt({"port", "puerto"}, Strings::tr("Testing: port to listen on."), "n", QString::number(Network::Port));
    const QCommandLineOption hiddenOpt({"hidden", "oculto"}, Strings::tr("Testing: keep windows out of sight and leave the keyboard and mouse alone."));
    const QCommandLineOption checkOpt({"check", "comprobar"}, Strings::tr("Says what this computer can do and exits."));
    const QCommandLineOption langOpt({"lang", "idioma"}, Strings::tr("Application language, instead of the system's: en, es, pt_BR, zh_CN, zh_TW, ja, de, fr or ru."), "lang");
    p.addOptions({dirOpt, portOpt, hiddenOpt, checkOpt, langOpt});
    p.process(a);

    QString dataDir = p.value(dirOpt);
    QString portableRoot;
#ifdef PONTELLA_PORTABLE
    portableRoot = QCoreApplication::applicationDirPath();
#elif defined(Q_OS_MACOS)
    QDir bundle(QCoreApplication::applicationDirPath());
    if (QFileInfo::exists(bundle.filePath("../Resources/PontellaPortable")))
        portableRoot = QDir::cleanPath(bundle.filePath("../../.."));
#elif defined(Q_OS_LINUX)
    if (qEnvironmentVariableIsSet("PONTELLA_APPIMAGE")) {
        portableRoot = QFileInfo(qEnvironmentVariable("PONTELLA_APPIMAGE")).absolutePath();
        if (dataDir.isEmpty() && !p.isSet(checkOpt)) {
            // Try the real operation: a read-only mount can still have writable mode bits.
            // Never replace an existing portable profile (including a link) with a new identity.
            const auto path = QFile::encodeName(portableRoot + "/Data");
            struct stat st {};
            if (::lstat(path.constData(), &st) < 0 && errno == ENOENT &&
                ::mkdir(path.constData(), 0700) < 0 && (errno == EROFS || errno == EACCES || errno == ENOENT)) {
                const auto base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
                if (!base.isEmpty()) dataDir = base + "/pontella-appimage/Data";
            }
        }
    }
#endif
    if (!portableRoot.isEmpty() && dataDir.isEmpty()) dataDir = portableRoot + "/Data";
    Identity self(dataDir);
    if (p.isSet(checkOpt)) {
        if (QSslSocket::activeBackend() != "openssl") QSslSocket::setActiveBackend("openssl");
        QTextStream out(stdout);
        out << Strings::tr("encryption: ") << (QSslSocket::supportsSsl() ? QSslSocket::activeBackend() + ", " + QSslSocket::sslLibraryVersionString() : Strings::tr("no")) << "\n" << Strings::tr("lend monitors: ") << (Capture::available() ? Strings::tr("yes") : Strings::tr("no"));
        const bool canUse = Target::available();
#ifdef Q_OS_MACOS
        const auto status = [](bool on) { return on ? Strings::tr("yes") : Strings::tr("no"); };
        const bool recording = Mac::canRecord(), control = Mac::canControl();
        out << "\n" << Strings::tr("use another one's: ") << status(canUse && recording && control)
            << "\n" << Strings::tr("screen recording: ") << status(recording)
            << "\n" << Strings::tr("accessibility: ") << status(control) << Qt::endl;
#else
        out << "\n" << Strings::tr("use another one's: ") << (!canUse ? Strings::tr("no") : Target::create(self.dir())->hasPermission() ? Strings::tr("yes") : Strings::tr("system permission missing: it has to be installed, not just opened")) << Qt::endl;
#endif
#ifdef Q_OS_WIN
        out << Strings::tr("create new displays: ") << (VirtualDisplays::available() ? Strings::tr("yes") : Strings::tr("no, the service is missing; mirror only")) << Qt::endl;
#endif
        return 0;
    }
    QString error;
    if (!self.prepare(&error)) { QMessageBox::critical(nullptr, "Pontella", error); return 1; }
    if (lang.isEmpty() && !self.language().isEmpty()) Language::apply(self.language());
    Network net(&self);
    // Test the packaged GUI with a separate identity and no LAN announcements.
    const bool loopback = (p.isSet(dirOpt) || !portableRoot.isEmpty()) && qEnvironmentVariableIntValue("PONTELLA_LOOPBACK") == 1;
    if (!net.listen(p.value(portOpt).toUShort(), loopback)) {
        QMessageBox::critical(nullptr, "Pontella", Strings::tr("Pontella is already open, or another program is using port %1.").arg(p.value(portOpt)));
        return 1;
    }
    net.setCapabilities(Capture::available(), Target::available());
    if (!loopback) net.announce(true);
    Session::Parts parts;
    if (!portableRoot.isEmpty()) parts.receiveDir = self.dir() + "/clipboard";
    parts.target = [&self] { return Target::create(self.dir()); };
    parts.hidden = p.isSet(hiddenOpt);
    if (!parts.hidden) {
        parts.speakers = &AudioOutput::create;
        parts.microphone = &AudioInput::create;
        parts.camera = [&self] { return Camera::create(self.camera()); };
        parts.virtualAudio = [&self] { return VirtualAudio::create(self.dir()); };
        parts.virtualCamera = [&self] { return VirtualCamera::create(self.dir()); };
        parts.localInput = &LocalInput::create;
        parts.clipboard = parts.fastWifi = true;
        parts.notify = &notifySystem;
    }
    if (parts.hidden) parts.capture = [] { return std::make_unique<NullCapture>(); };
#ifdef Q_OS_MACOS
    if (parts.hidden) parts.target = [] { return Mac::targetWithoutInput(); };
#endif
    std::unique_ptr<Updater> updater;
    const auto package = parts.hidden || !portableRoot.isEmpty() ? QString() : Updater::installedPackage();
    if (!package.isEmpty()) updater = std::make_unique<Updater>(package);
    // Changing the language replaces the window: its texts are set when it is built
    std::unique_ptr<Window> w;
    std::function<void()> open = [&] {
        auto next = std::make_unique<Window>(&self, &net, parts, updater.get());
        QObject::connect(next.get(), &Window::languageChosen, &a, [&] { Language::apply(self.language()); open(); }, Qt::QueuedConnection);
        if (w) next->restoreGeometry(w->saveGeometry());
        next->show();
        w = std::move(next);
    };
    open();
    if (updater) updater->setEnabled(self.checkUpdates());
    return a.exec();
}

int main(int argc, char **argv)
{
    QApplication a(argc, argv);
    const QString exe = QCoreApplication::applicationFilePath(); // beforehand: when updating, the running executable has already been replaced
    const int r = runPontella(a);
    if (r == Updater::RestartExitCode) QProcess::startDetached(exe, QCoreApplication::arguments().mid(1));
#ifdef PONTELLA_KDE
    // Everything of ours is already closed. KGuiAddons (6.33) hangs while destroying its clipboard: skip cleanup
    fflush(nullptr);
    _Exit(r);
#endif
    return r;
}
