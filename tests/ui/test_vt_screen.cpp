// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "run/RunService.h"
#include "settings/Settings.h"
#include "terminal/TerminalPanel.h"
#include "terminal/TerminalView.h"
#include "terminal/VtScreen.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QToolButton>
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
    void pythonEnvironmentDetection();
    void newConsoleCreatesTab();
    void newConsoleActivatesSelectedPythonEnvironment();
    void newConsoleKeepsSelectedCondaEnvironment();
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
#else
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
#endif
}

namespace {

bool createFakeExecutable(const QString& path, const QByteArray& contents)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.write(contents);
    file.close();
    return file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
}

void writeFile(const QString& path, const QByteArray& contents)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(contents);
    file.close();
}

bool viewContains(const TerminalView* view, const QString& needle)
{
    for (int row = 0; row < 40; ++row) {
        if (view->screenLine(row).contains(needle)) {
            return true;
        }
    }
    return false;
}

bool viewHasAnyOutput(const TerminalView* view)
{
    for (int row = 0; row < 40; ++row) {
        if (!view->screenLine(row).trimmed().isEmpty()) {
            return true;
        }
    }
    return false;
}

// Types a command into the console and reads its output from a file instead of
// the screen. Retries while the shell is still starting up, and avoids relying
// on terminal line wrapping or scrollback when matching the result. Waits for a
// completion marker because the shell creates the redirect target before the
// command finishes writing its output.
QString runInConsole(TerminalView* console, const QString& outputFile, const QString& command)
{
    const QString marker = QStringLiteral("__LOOM_CONSOLE_DONE__");
    QFile::remove(outputFile);
    const auto outputComplete = [&outputFile, &marker] {
        QFile file(outputFile);
        if (!file.open(QIODevice::ReadOnly)) {
            return false;
        }
        return file.readAll().contains(marker.toUtf8());
    };
    for (int attempt = 0; attempt < 3 && !outputComplete(); ++attempt) {
        QTest::keyClicks(console, QStringLiteral("{ %1; echo %2; } > %3 2>&1").arg(command, marker, outputFile));
        QTest::keyClick(console, Qt::Key_Return);
        (void)QTest::qWaitFor(outputComplete, 5000);
    }
    QFile file(outputFile);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    QString output = QString::fromUtf8(file.readAll());
    const qsizetype markerIndex = output.indexOf(marker);
    if (markerIndex >= 0) {
        output.truncate(markerIndex);
    }
    return output.trimmed();
}

} // namespace

void TestVtScreen::pythonEnvironmentDetection()
{
#ifdef Q_OS_WIN
    QSKIP("Test uses Unix venv layout");
#endif
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString venv = dir.filePath(QStringLiteral(".venv"));
    const QString python = venv + QStringLiteral("/bin/python");
    const QString basePython = dir.filePath(QStringLiteral("base-python"));
    QVERIFY(createFakeExecutable(basePython, QByteArrayLiteral("#!/bin/sh\n")));
    QVERIFY(QDir().mkpath(venv + QStringLiteral("/bin")));
    QVERIFY(QFile::link(basePython, python));
    writeFile(venv + QStringLiteral("/pyvenv.cfg"), QByteArrayLiteral("home = /usr/bin\n"));

    const PythonEnvironmentInfo environment = pythonEnvironmentForInterpreter(python);
    QCOMPARE(environment.kind, QStringLiteral("venv"));
    QCOMPARE(environment.root, QDir::cleanPath(venv));
    QCOMPARE(environment.binDirectory, QDir::cleanPath(venv + QStringLiteral("/bin")));

    const QString conda = dir.filePath(QStringLiteral("conda-env"));
    QVERIFY(QDir().mkpath(conda + QStringLiteral("/bin")));
    QVERIFY(createFakeExecutable(conda + QStringLiteral("/bin/python"), QByteArrayLiteral("#!/bin/sh\n")));
    QVERIFY(QDir().mkpath(conda + QStringLiteral("/conda-meta")));
    const PythonEnvironmentInfo condaEnvironment =
        pythonEnvironmentForInterpreter(conda + QStringLiteral("/bin/python"));
    QCOMPARE(condaEnvironment.kind, QStringLiteral("conda"));
    QCOMPARE(condaEnvironment.root, QDir::cleanPath(conda));

    QVERIFY(pythonEnvironmentForInterpreter(QStringLiteral("/usr/bin/python3")).root.isEmpty());
}

void TestVtScreen::newConsoleCreatesTab()
{
    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    service.setSettings(Settings{});

    TerminalPanel panel;
    panel.resize(900, 500);
    panel.show();
    QTest::qWait(50);
    QCOMPARE(panel.consoleCount(), 1);

    auto* newButton = panel.findChild<QToolButton*>(QStringLiteral("newTerminalButton"));
    QVERIFY(newButton != nullptr);
    QVERIFY(newButton->isEnabled());

    // The first console is not started by the panel alone; start it now.
    panel.startShell();
    auto* tabs = panel.findChild<QTabWidget*>(QStringLiteral("terminalTabs"));
    QVERIFY(tabs != nullptr);
    QCOMPARE(tabs->count(), 1);

    newButton->click();
    QTest::qWait(50);
    QCOMPARE(panel.consoleCount(), 2);
    QCOMPARE(tabs->count(), 2);
    QVERIFY(panel.currentConsole() != nullptr);
    QCOMPARE(tabs->currentWidget(), panel.currentConsole());

    panel.stopShell();
    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestVtScreen::newConsoleActivatesSelectedPythonEnvironment()
{
#ifdef Q_OS_WIN
    QSKIP("Requires Unix shell semantics for this test");
#endif
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    service.setSettings(Settings{});

    const QString venv = dir.filePath(QStringLiteral(".venv"));
    const QString python = venv + QStringLiteral("/bin/python");
    const QString basePython = dir.filePath(QStringLiteral("base-python"));
    QVERIFY(createFakeExecutable(basePython, QByteArrayLiteral("#!/bin/sh\necho FAKE_VENV_PYTHON\n")));
    QVERIFY(QDir().mkpath(venv + QStringLiteral("/bin")));
    QVERIFY(QFile::link(basePython, python));
    writeFile(venv + QStringLiteral("/pyvenv.cfg"), QByteArrayLiteral("home = /usr/bin\n"));

    Settings settings = service.settings();
    const QString project = QFileInfo(dir.path()).canonicalFilePath();
    settings.projectInterpreters.insert(project, python);
    service.setSettings(settings);

    TerminalPanel panel;
    panel.setWorkingDirectory(dir.path());
    panel.resize(900, 500);
    panel.show();
    panel.startShell();
    auto* tabs = panel.findChild<QTabWidget*>(QStringLiteral("terminalTabs"));
    auto* newButton = panel.findChild<QToolButton*>(QStringLiteral("newTerminalButton"));
    QVERIFY(tabs != nullptr);
    QVERIFY(newButton != nullptr);

    newButton->click();
    TerminalView* console = panel.currentConsole();
    QVERIFY(console != nullptr);
    QVERIFY(console != qobject_cast<TerminalView*>(tabs->widget(0)));

    QTRY_VERIFY_WITH_TIMEOUT(viewHasAnyOutput(console), 10000);
    const QString outputFile = dir.filePath(QStringLiteral("console-output.txt"));
    QCOMPARE(runInConsole(console, outputFile, QStringLiteral("echo $VIRTUAL_ENV")), QDir::cleanPath(venv));
    QVERIFY(runInConsole(console, outputFile, QStringLiteral("python --version"))
                .contains(QStringLiteral("FAKE_VENV_PYTHON")));

    panel.stopShell();
    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestVtScreen::newConsoleKeepsSelectedCondaEnvironment()
{
#ifdef Q_OS_WIN
    QSKIP("Requires Unix shell semantics for this test");
#endif
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir homeDir;
    QVERIFY(homeDir.isValid());
    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());

    const QString fakeBase = dir.filePath(QStringLiteral("base-conda"));
    QVERIFY(QDir().mkpath(fakeBase + QStringLiteral("/bin")));
    QVERIFY(QDir().mkpath(fakeBase + QStringLiteral("/conda-meta")));
    QVERIFY(createFakeExecutable(fakeBase + QStringLiteral("/bin/python"),
                                 QByteArrayLiteral("#!/bin/sh\necho FAKE_BASE_PYTHON\n")));

    const QString selectedEnv = dir.filePath(QStringLiteral("project-conda"));
    QVERIFY(QDir().mkpath(selectedEnv + QStringLiteral("/bin")));
    QVERIFY(QDir().mkpath(selectedEnv + QStringLiteral("/conda-meta")));
    const QString selectedPython = selectedEnv + QStringLiteral("/bin/python");
    QVERIFY(createFakeExecutable(selectedPython, QByteArrayLiteral("#!/bin/sh\necho FAKE_SELECTED_PYTHON\n")));

    const QString project = dir.filePath(QStringLiteral("project"));
    QVERIFY(QDir().mkpath(project));

    // Simulate conda init with auto_activate_base enabled in the user's shell
    // startup files: it reactivates base unless told otherwise.
    const QByteArray startup = "if [ \"${CONDA_AUTO_ACTIVATE_BASE:-true}\" != \"false\" ]; then\n"
                               "    export CONDA_PREFIX=\"" +
                               fakeBase.toUtf8() +
                               "\"\n"
                               "    export CONDA_DEFAULT_ENV=\"base\"\n"
                               "    export PATH=\"" +
                               fakeBase.toUtf8() +
                               "/bin:$PATH\"\n"
                               "fi\n";
    writeFile(homeDir.filePath(QStringLiteral(".bashrc")), startup);
    writeFile(homeDir.filePath(QStringLiteral(".profile")),
              QByteArrayLiteral("if [ -f \"$HOME/.bashrc\" ]; then . \"$HOME/.bashrc\"; fi\n"));

    const QByteArray oldHome = qgetenv("HOME");
    const QByteArray oldShell = qgetenv("SHELL");
    const bool hadHome = qEnvironmentVariableIsSet("HOME");
    const bool hadShell = qEnvironmentVariableIsSet("SHELL");
    qputenv("HOME", homeDir.path().toLocal8Bit());
    qputenv("SHELL", QByteArrayLiteral("/bin/bash"));
    const auto restoreEnvironment = qScopeGuard([&] {
        if (hadHome) {
            qputenv("HOME", oldHome);
        } else {
            qunsetenv("HOME");
        }
        if (hadShell) {
            qputenv("SHELL", oldShell);
        } else {
            qunsetenv("SHELL");
        }
    });

    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    const auto restoreSettings = qScopeGuard([&service] {
        service.setSettings(Settings{});
        service.setConfigPathForTests({});
    });
    Settings settings = service.settings();
    settings.projectInterpreters.insert(QFileInfo(project).canonicalFilePath(), selectedPython);
    service.setSettings(settings);

    TerminalPanel panel;
    panel.setWorkingDirectory(project);
    panel.resize(900, 500);
    panel.show();
    panel.startShell();
    auto* tabs = panel.findChild<QTabWidget*>(QStringLiteral("terminalTabs"));
    auto* newButton = panel.findChild<QToolButton*>(QStringLiteral("newTerminalButton"));
    QVERIFY(tabs != nullptr);
    QVERIFY(newButton != nullptr);
    newButton->click();

    TerminalView* console = panel.currentConsole();
    QVERIFY(console != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(viewHasAnyOutput(console), 10000);
    QTRY_VERIFY_WITH_TIMEOUT(viewContains(console, QStringLiteral("(project-conda)")), 10000);
    const QString outputFile = dir.filePath(QStringLiteral("console-output.txt"));
    QCOMPARE(runInConsole(console, outputFile, QStringLiteral("echo $CONDA_PREFIX")), QDir::cleanPath(selectedEnv));
    QVERIFY(runInConsole(console, outputFile, QStringLiteral("python --version"))
                .contains(QStringLiteral("FAKE_SELECTED_PYTHON")));

    panel.stopShell();
}

QTEST_MAIN(TestVtScreen)

#include "test_vt_screen.moc"
