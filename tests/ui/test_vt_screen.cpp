// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "terminal/TerminalView.h"
#include "terminal/VtScreen.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest/QtTest>

#ifndef Q_OS_WIN
#include <signal.h>
#include <unistd.h>
#endif

using namespace loom;

class TestVtScreen : public QObject
{
    Q_OBJECT

private slots:
    void plainText();
    void newlineAndScrollback();
    void sgrColors();
    void cursorMovement();
    void wideCharacter();
    void alternateScreen();
    void titleOsc();
    void clipboardOsc52();
    void inputEncoding();
    void controlKeysReachTerminal();
    void shellEcho();
    void stoppingShellTerminatesJobs();
};

void TestVtScreen::plainText()
{
    VtScreen screen;
    screen.setSize(5, 20);
    screen.feed(QByteArrayLiteral("hello"));

    QCOMPARE(screen.cellAt(0, 0).text, QStringLiteral("h"));
    QCOMPARE(screen.cellAt(0, 4).text, QStringLiteral("o"));
    QCOMPARE(screen.cursorPosition(), QPoint(5, 0));
}

void TestVtScreen::newlineAndScrollback()
{
    VtScreen screen;
    screen.setSize(3, 10);
    screen.feed(QByteArrayLiteral("a\r\nb\r\nc\r\nd\r\n"));

    QVERIFY(screen.scrollbackCount() > 0);
}

void TestVtScreen::sgrColors()
{
    VtScreen screen;
    screen.setSize(5, 20);
    screen.feed(QByteArrayLiteral("\x1b[31mR\x1b[0mN"));

    QCOMPARE(screen.cellAt(0, 0).foreground, screen.palette().ansi[1]);
    QCOMPARE(screen.cellAt(0, 1).foreground, screen.palette().defaultForeground);
}

void TestVtScreen::cursorMovement()
{
    VtScreen screen;
    screen.setSize(5, 20);
    screen.feed(QByteArrayLiteral("\x1b[2;3HX"));

    QCOMPARE(screen.cellAt(1, 2).text, QStringLiteral("X"));
}

void TestVtScreen::wideCharacter()
{
    VtScreen screen;
    screen.setSize(5, 20);
    screen.feed(QStringLiteral("\u4e2d").toUtf8());

    QCOMPARE(screen.cellAt(0, 0).width, 2);
    QCOMPARE(screen.cursorPosition(), QPoint(2, 0));
}

void TestVtScreen::alternateScreen()
{
    VtScreen screen;
    screen.setSize(5, 20);
    screen.feed(QByteArrayLiteral("\x1b[?1049h"));
    QVERIFY(screen.isAlternateScreen());

    screen.feed(QByteArrayLiteral("\x1b[?1049l"));
    QVERIFY(!screen.isAlternateScreen());
}

void TestVtScreen::titleOsc()
{
    VtScreen screen;
    screen.setSize(5, 20);
    screen.feed(QByteArrayLiteral("\x1b]2;My Title\x07"));

    QCOMPARE(screen.title(), QStringLiteral("My Title"));
}

void TestVtScreen::clipboardOsc52()
{
    VtScreen screen;
    screen.setSize(5, 20);
    QSignalSpy clipboard(&screen, &VtScreen::clipboardRequested);

    screen.feed(QByteArrayLiteral("\x1b]52;c;SGVsbG8=\x07"));

    QCOMPARE(clipboard.count(), 1);
    QCOMPARE(clipboard.at(0).at(0).toString(), QStringLiteral("Hello"));
}

void TestVtScreen::inputEncoding()
{
    VtScreen screen;
    screen.setSize(5, 20);

    QByteArray encoded;
    connect(&screen, &VtScreen::outputReady, this, [&encoded](const QByteArray& data) { encoded.append(data); });

    screen.sendText(QStringLiteral("a"));
    QCOMPARE(encoded, QByteArrayLiteral("a"));

    encoded.clear();
    screen.sendKey(VTERM_KEY_UP, VTERM_MOD_NONE);
    QCOMPARE(encoded, QByteArrayLiteral("\x1b[A"));

    encoded.clear();
    screen.sendKey(VTERM_KEY_ENTER, VTERM_MOD_NONE);
    QCOMPARE(encoded, QByteArrayLiteral("\r"));
}

void TestVtScreen::controlKeysReachTerminal()
{
    TerminalView view;

    // Ctrl+C must reach the shell as SIGINT instead of triggering the
    // application's copy shortcut.
    QKeyEvent ctrlC(QEvent::ShortcutOverride, Qt::Key_C, Qt::ControlModifier, QStringLiteral("\x03"));
    QApplication::sendEvent(&view, &ctrlC);
    QVERIFY(ctrlC.isAccepted());

    QKeyEvent plainC(QEvent::ShortcutOverride, Qt::Key_C, Qt::NoModifier, QStringLiteral("c"));
    QApplication::sendEvent(&view, &plainC);
    QVERIFY(!plainC.isAccepted());
}

void TestVtScreen::shellEcho()
{
#ifdef Q_OS_WIN
    // ConPTY relies on the child having no inherited std handles. ctest and
    // the test runner provide pipes, so the shell never talks to the
    // pseudoconsole. This needs a GUI parent or a dedicated launcher.
    QSKIP("ConPTY shell I/O is not wired when the test process has std handles");
#endif
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    TerminalView view;
    view.resize(900, 600);
    view.show();
    view.startShell(dir.path());

    const auto screenContains = [&view](const QString& needle) {
        for (int row = 0; row < 40; ++row) {
            if (view.screenLine(row).contains(needle)) {
                return true;
            }
        }
        return false;
    };
    const auto hasAnyOutput = [&view] {
        for (int row = 0; row < 40; ++row) {
            if (!view.screenLine(row).trimmed().isEmpty()) {
                return true;
            }
        }
        return false;
    };

    // Wait for the shell prompt first: keystrokes typed before the shell is
    // ready are dropped.
    QTRY_VERIFY_WITH_TIMEOUT(hasAnyOutput(), 10000);
    QTest::qWait(200);
    QTest::keyClicks(&view, QStringLiteral("echo LOOM_$((1+1))"));
    QTest::keyClick(&view, Qt::Key_Return);

    QTRY_VERIFY_WITH_TIMEOUT(screenContains(QStringLiteral("LOOM_2")), 10000);

    view.stopShell();
}

void TestVtScreen::stoppingShellTerminatesJobs()
{
#ifdef Q_OS_WIN
    QSKIP("Requires Unix process groups");
#endif
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    TerminalView view;
    view.resize(900, 600);
    view.show();
    view.startShell(dir.path());

    const auto hasAnyOutput = [&view] {
        for (int row = 0; row < 40; ++row) {
            if (!view.screenLine(row).trimmed().isEmpty()) {
                return true;
            }
        }
        return false;
    };
    const auto readPid = [](const QString& path) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            return pid_t(0);
        }
        return pid_t(file.readAll().trimmed().toLongLong());
    };

    QTRY_VERIFY_WITH_TIMEOUT(hasAnyOutput(), 10000);
    QTest::qWait(200);
    QVERIFY(!view.hasRunningProcess());

    // A background job lives in its own process group, like a dev server
    // started with '&'.
    const QString backgroundPidFile = dir.filePath(QStringLiteral("background.pid"));
    QTest::keyClicks(&view, QStringLiteral("sleep 300 & echo $! > %1").arg(backgroundPidFile));
    QTest::keyClick(&view, Qt::Key_Return);
    QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(backgroundPidFile), 10000);
    const pid_t backgroundPid = readPid(backgroundPidFile);
    QVERIFY(backgroundPid > 0);
    QCOMPARE(::kill(backgroundPid, 0), 0);

    // A foreground job owns the terminal.
    const QString foregroundPidFile = dir.filePath(QStringLiteral("foreground.pid"));
    QTest::keyClicks(&view, QStringLiteral("sh -c 'echo $$ > %1; sleep 300'").arg(foregroundPidFile));
    QTest::keyClick(&view, Qt::Key_Return);
    QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(foregroundPidFile), 10000);
    const pid_t foregroundPid = readPid(foregroundPidFile);
    QVERIFY(foregroundPid > 0);
    QTRY_VERIFY_WITH_TIMEOUT(view.hasRunningProcess(), 10000);

    view.stopShell();

    QTRY_VERIFY_WITH_TIMEOUT(::kill(foregroundPid, 0) != 0, 10000);
    QTRY_VERIFY_WITH_TIMEOUT(::kill(backgroundPid, 0) != 0, 10000);
    QVERIFY(!view.hasRunningProcess());
}

QTEST_MAIN(TestVtScreen)

#include "test_vt_screen.moc"
