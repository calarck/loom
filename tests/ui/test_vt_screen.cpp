// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "terminal/TerminalView.h"
#include "terminal/VtScreen.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest/QtTest>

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

QTEST_MAIN(TestVtScreen)

#include "test_vt_screen.moc"
