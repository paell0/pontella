#include "language.h"
#include "local_input.h"
#include "notify.h"
#include "window.h"
#ifdef Q_OS_WIN
#include "virtual_displays_win.h"
#elif defined(Q_OS_MACOS)
#include "macos/mac.h"
#endif
#include <QApplication>
#include <QCommandLineParser>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QMessageBox>
#include <QProcess>
#include <QTextStream>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#ifdef Q_OS_LINUX
#include <QDir>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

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

    Identity self(p.value(dirOpt));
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
        out << "\n" << Strings::tr("use another one's: ") << (!canUse ? Strings::tr("no") : Target::create(self.dir())->hasPermission() ? Strings::tr("yes") : Strings::tr("system permission missing: it has to be installed, not just opened")) << "\n";
#endif
        bool essentialOk = true;
#ifdef Q_OS_WIN
        out << Strings::tr("create new displays: ") << (VirtualDisplays::available() ? Strings::tr("yes") : Strings::tr("no, the service is missing; mirror only")) << "\n";
#endif
#ifdef Q_OS_LINUX
        const QString hyprSig = qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE");
        const bool hyprDesktop = !hyprSig.isEmpty() || qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains("Hyprland", Qt::CaseInsensitive);
        if (hyprDesktop) {
            const auto ipc = [](const QString &path, const QByteArray &cmd) -> QByteArray {
                if (path.isEmpty()) return {};
                QLocalSocket s;
                s.connectToServer(path);
                if (!s.waitForConnected(1500)) return {};
                s.write(cmd);
                s.flush();
                const qintptr sd = s.socketDescriptor();
                if (sd >= 0) ::shutdown(int(sd), SHUT_WR);
                QByteArray answer;
                QElapsedTimer timer;
                timer.start();
                while (timer.elapsed() < 1500) {
                    if (s.state() == QLocalSocket::UnconnectedState) break;
                    if (s.bytesAvailable() > 0) { answer += s.readAll(); continue; }
                    const int left = int(1500 - timer.elapsed());
                    if (left <= 0) break;
                    if (!s.waitForReadyRead(left)) {
                        if (s.bytesAvailable() > 0) answer += s.readAll();
                        break;
                    }
                    answer += s.readAll();
                }
                if (s.bytesAvailable() > 0) answer += s.readAll();
                s.disconnectFromServer();
                return answer;
            };
            const auto fail = [&](const QString &label, const QString &reason, const QString &fix) {
                essentialOk = false;
                out << label << Strings::tr("no") << " (" << reason << ")\n" << "  " << Strings::tr("fix: ") << fix << "\n";
            };
            out << Strings::tr("hyprland session: ");
            if (hyprSig.isEmpty()) {
                out << Strings::tr("no") << "\n";
                essentialOk = false;
                out << "  " << Strings::tr("fix: ") << Strings::tr("start Pontella from inside the Hyprland session") << "\n";
            } else {
                out << Strings::tr("yes") << "\n";
            }
            QString hyprSock;
            if (!hyprSig.isEmpty()) {
                const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
                QStringList candidates;
                if (!runtime.isEmpty()) candidates << runtime + "/hypr/" + hyprSig + "/.socket.sock";
                candidates << "/tmp/hypr/" + hyprSig + "/.socket.sock";
                for (const auto &p : candidates) {
                    if (QFileInfo::exists(p)) { hyprSock = p; break; }
                }
            }
            out << Strings::tr("hyprland socket: ");
            if (!hyprSock.isEmpty()) {
                out << hyprSock << "\n";
            } else {
                out << Strings::tr("no") << "\n";
                essentialOk = false;
                const QString why = hyprSig.isEmpty() ? Strings::tr("HYPRLAND_INSTANCE_SIGNATURE is not set") : Strings::tr("not found");
                out << "  " << Strings::tr("fix: ") << why << "; " << Strings::tr("start Hyprland or set HYPRLAND_INSTANCE_SIGNATURE to the running instance") << "\n";
            }
            QString hyprVersion;
            QString evalAnswer;
            if (!hyprSock.isEmpty()) {
                const auto versionObj = QJsonDocument::fromJson(ipc(hyprSock, "j/version")).object();
                hyprVersion = versionObj.value("version").toString();
                if (hyprVersion.isEmpty()) {
                    const QString text = QString::fromUtf8(ipc(hyprSock, "version"));
                    const QStringList words = text.section('\n', 0, 0).split(' ', Qt::SkipEmptyParts);
                    if (words.size() >= 2 && words[0].contains("Hyprland")) hyprVersion = words[1];
                }
                evalAnswer = QString::fromUtf8(ipc(hyprSock, "eval return 1")).trimmed();
            }
            out << Strings::tr("hyprland version: ");
            if (!hyprVersion.isEmpty()) {
                out << hyprVersion << "\n";
            } else {
                fail("", Strings::tr("no answer"), Strings::tr("check that the Hyprland socket above exists and is reachable"));
            }
            out << Strings::tr("hyprland eval: ");
            if (evalAnswer == "ok") {
                out << Strings::tr("yes") << "\n";
            } else {
                fail("", Strings::tr("did not answer ok"), Strings::tr("use Hyprland 0.57.2 with Lua eval available, or repair the IPC socket"));
            }
#ifdef PONTELLA_HYPRLAND
            out << Strings::tr("hyprland support: ") << Strings::tr("yes") << " (PONTELLA_HYPRLAND)\n";
#else
            fail(Strings::tr("hyprland support: "), Strings::tr("built without PONTELLA_HYPRLAND"), Strings::tr("install wlr-protocols and rebuild with -DPONTELLA_HYPRLAND=ON"));
#endif
            out << Strings::tr("wlr-protocols: ");
#ifdef PONTELLA_WLR_PROTOCOLS_VERSION
            out << QStringLiteral(PONTELLA_WLR_PROTOCOLS_VERSION) << "\n";
#else
            out << Strings::tr("no") << "\n";
            essentialOk = false;
            out << "  " << Strings::tr("fix: ") << Strings::tr("install wlr-protocols and rebuild with -DPONTELLA_HYPRLAND=ON") << "\n";
#endif
            out << Strings::tr("/dev/input: ");
            bool inputReadable = false;
            bool inputViaHelper = false;
            QStringList events;
            const QDir inputDir("/dev/input");
            for (const QString &name : inputDir.entryList(QStringList() << "event*", QDir::System | QDir::Files | QDir::NoDotAndDotDot))
                events << inputDir.filePath(name);
            for (const QString &path : events) {
                const int fd = ::open(path.toUtf8().constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
                if (fd >= 0) { ::close(fd); inputReadable = true; break; }
            }
            if (!inputReadable && !events.isEmpty()) {
                const QString helper = bothCtrlPath();
                struct stat hs{}, ds{};
                if (!helper.isEmpty() && ::stat(helper.toUtf8().constData(), &hs) == 0 && S_ISREG(hs.st_mode) && (hs.st_mode & S_ISGID) && (hs.st_mode & S_IXUSR)
                    && ::stat(events.first().toUtf8().constData(), &ds) == 0 && hs.st_gid == ds.st_gid) {
                    inputReadable = true;
                    inputViaHelper = true;
                }
            }
            if (inputReadable) {
                out << Strings::tr("yes") << (inputViaHelper ? QStringLiteral(" (setgid helper)") : QString()) << "\n";
            } else {
                out << Strings::tr("no") << "\n";
                essentialOk = false;
                if (events.isEmpty()) {
                    out << "  " << Strings::tr("fix: ") << Strings::tr("check that /dev/input exists and has event devices") << "\n";
                } else {
                    out << "  " << Strings::tr("fix: ") << Strings::tr("add your user to the input group and log out and back in, or reinstall Pontella to restore its setgid pontella-dosctrl helper") << "\n";
                }
            }
        }
#endif
        out.flush();
        return essentialOk ? 0 : 1;
    }
    QString error;
    if (!self.prepare(&error)) { QMessageBox::critical(nullptr, "Pontella", error); return 1; }
    if (lang.isEmpty() && !self.language().isEmpty()) Language::apply(self.language());
    Network net(&self);
    // Test the packaged GUI with a separate identity and no LAN announcements.
    const bool loopback = p.isSet(dirOpt) && qEnvironmentVariableIntValue("PONTELLA_LOOPBACK") == 1;
    if (!net.listen(p.value(portOpt).toUShort(), loopback)) {
        QMessageBox::critical(nullptr, "Pontella", Strings::tr("Pontella is already open, or another program is using port %1.").arg(p.value(portOpt)));
        return 1;
    }
    net.setCapabilities(Capture::available(), Target::available());
    if (!loopback) net.announce(true);
    Session::Parts parts;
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
    const auto package = parts.hidden ? QString() : Updater::installedPackage();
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
