// Run only under a disposable, isolated Hyprland instance.
#include "target.h"
#include "clipboard.h"
#include <QLineEdit>
#include <QJsonDocument>
#include <QProcess>
#include <QClipboard>
#include <QGuiApplication>
#include <QScreen>
#include <QSignalSpy>
#include <QTest>

class HyprlandTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        if (qEnvironmentVariable("PONTELLA_TEST_ISOLATED_HYPRLAND") != "1")
            QSKIP("Needs a private compositor, input seat and clipboard");
        QCOMPARE(QGuiApplication::platformName(), QString("wayland"));
        QVERIFY(!qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE"));
        QVERIFY(qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(':').contains("Hyprland", Qt::CaseInsensitive));
        QVERIFY(Target::available());
    }
    void session_data()
    {
        QTest::addColumn<bool>("mirror");
        QTest::addColumn<bool>("extend");
        QTest::newRow("extend") << false << true;
        QTest::newRow("mirror") << true << false;
        QTest::newRow("mixed") << true << true;
    }
    void session()
    {
        QFETCH(bool, mirror);
        QFETCH(bool, extend);
        auto target = Target::create({});
        QVERIFY(target && target->hasPermission());
        const int before = qGuiApp->screens().size();
        auto *screen = qGuiApp->primaryScreen();
        QList<Monitor> list;
        if (mirror) list << Monitor{0, 0, screen->size().width(), screen->size().height(), screen->name()};
        if (extend) list << Monitor{mirror ? list.first().w : 0, 0, 800, 600};
        QString error;
        QSignalSpy packets(target.get(), &Target::packet), lost(target.get(), &Target::lost);
        QVERIFY2(target->open(list, &error), qPrintable(error));
        QTRY_COMPARE(qGuiApp->screens().size(), before + int(extend));
        for (int i = 0; i < list.size(); ++i) {
            packets.clear();
            target->startVideo(i);
            QTRY_VERIFY_WITH_TIMEOUT(!lost.isEmpty() || !packets.isEmpty(), 7000);
            QVERIFY(lost.isEmpty());
            QCOMPARE(packets.first()[0].toInt(), i);
            QVERIFY(packets.first()[1].toBool());
            QVERIFY(!packets.first()[2].toByteArray().isEmpty());
            target->setPaused(i, true);
            packets.clear();
            target->setPaused(i, false);
            QTRY_VERIFY_WITH_TIMEOUT(!packets.isEmpty(), 7000);
            QVERIFY(packets.first()[1].toBool());
            target->stopVideo(i);
        }
        target->close();
        QTRY_COMPARE(qGuiApp->screens().size(), before);
        QVERIFY(lost.isEmpty());
    }
    void controls()
    {
        QLineEdit field;
        field.show();
        QVERIFY(QTest::qWaitForWindowActive(&field));
        auto target = Target::create({});
        auto *screen = qGuiApp->primaryScreen();
        QString error;
        QVERIFY2(target->open({Monitor{0, 0, screen->size().width(), screen->size().height(), screen->name()}}, &error),
                 qPrintable(error));
        target->setControl(true);
        target->movePointer(10, 10);
        const auto cursor = [] {
            QProcess query;
            query.start("hyprctl", {"-j", "cursorpos"});
            if (!query.waitForFinished(1000)) return QPoint(-1, -1);
            const auto o = QJsonDocument::fromJson(query.readAllStandardOutput()).object();
            return QPoint(o["x"].toInt(-1), o["y"].toInt(-1));
        };
        QTRY_VERIFY((cursor() - screen->geometry().center()).manhattanLength() < 40);
        target->keyEvent(42, true);
        target->keyEvent(30, true);
        target->keyEvent(30, false);
        target->setControl(false);
        QTRY_COMPARE(field.text(), QString("A"));
        target->setControl(true);
        target->keyEvent(30, true);
        target->keyEvent(30, false);
        QTRY_COMPARE(field.text(), QString("Aa"));
        target->setRemoteInput(true, false);
        const auto pos = cursor();
        target->movePointer(200, 200);
        QTest::qWait(100);
        QCOMPARE(cursor(), pos);
    }
    void copies()
    {
        Clipboard clip(nullptr);
        QSignalSpy sent(&clip, &Clipboard::copied);
        QCOMPARE(QProcess::execute("wl-copy", {"test-pontella"}), 0);
        QTRY_COMPARE(sent.size(), 1);
        Clipboard::Clip result;
        QVERIFY(Clipboard::unpack(sent.takeFirst()[0].toByteArray(), &result));
        QCOMPARE(result.parts.first().data, QByteArray("test-pontella"));
        clip.setMuted(true);
        QCOMPARE(QProcess::execute("wl-copy", {"muted-pontella"}), 0);
        QTest::qWait(300);
        clip.setMuted(false);
        clip.read();
        QVERIFY(sent.empty());
        auto *secret = new QMimeData;
        secret->setData("x-kde-passwordManagerHint", "secret");
        secret->setText("test-private");
        qGuiApp->clipboard()->setMimeData(secret);
        QTest::qWait(300);
        clip.read();
        QVERIFY(sent.empty());
    }
    void rollback()
    {
        auto target = Target::create({});
        QVERIFY(target);
        QString error;
        QVERIFY(!target->open({Monitor{0, 0, 800, 600}, Monitor{800, 0, 800, 600, "missing-output"}}, &error));
        QVERIFY(!error.isEmpty());
    }
};
QTEST_MAIN(HyprlandTest)
#include "hyprland.moc"
