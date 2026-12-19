// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "run/RunService.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest/QtTest>

#ifndef Q_OS_WIN
#include <signal.h>
#include <unistd.h>
#endif

using namespace loom;

class TestRunService : public QObject
{
    Q_OBJECT

private slots:
    void stopTerminatesSpawnedProcesses();
    void stopKillsChildrenThatSurviveTheLeader();
    void destructionTerminatesSpawnedProcesses();
};

namespace {

RunConfiguration spawningConfiguration(const QString& workingDirectory, const QString& pidFile)
{
    RunConfiguration configuration;
    configuration.program = QStringLiteral("/bin/sh");
    configuration.arguments = {QStringLiteral("-c"), QStringLiteral("sleep 300 & echo $! > %1; wait").arg(pidFile)};
    configuration.workingDirectory = workingDirectory;
    return configuration;
}

#ifndef Q_OS_WIN
pid_t waitForChildPid(const QString& pidFile)
{
    if (!QTest::qWaitFor([&pidFile] { return QFile::exists(pidFile); }, 10000)) {
        return 0;
    }
    QFile file(pidFile);
    if (!file.open(QIODevice::ReadOnly)) {
        return 0;
    }
    return pid_t(file.readAll().trimmed().toLongLong());
}
#endif

} // namespace

void TestRunService::stopTerminatesSpawnedProcesses()
{
#ifdef Q_OS_WIN
    QSKIP("Requires Unix process groups");
#else
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString pidFile = dir.filePath(QStringLiteral("child.pid"));

    RunService service;
    service.run(spawningConfiguration(dir.path(), pidFile));
    QVERIFY(service.isRunning());

    const pid_t childPid = waitForChildPid(pidFile);
    QVERIFY(childPid > 0);
    QCOMPARE(::kill(childPid, 0), 0);

    service.stop();

    QTRY_VERIFY_WITH_TIMEOUT(!service.isRunning(), 10000);
    QTRY_VERIFY_WITH_TIMEOUT(::kill(childPid, 0) != 0, 10000);
#endif
}

void TestRunService::stopKillsChildrenThatSurviveTheLeader()
{
#ifdef Q_OS_WIN
    QSKIP("Requires Unix process groups");
#else
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString pidFile = dir.filePath(QStringLiteral("child.pid"));

    // The leader exits on SIGTERM (like npm), while the server it spawned
    // ignores SIGTERM. Stopping must still kill the surviving server.
    RunConfiguration configuration;
    configuration.program = QStringLiteral("/bin/sh");
    configuration.arguments = {QStringLiteral("-c"), QStringLiteral("trap 'exit 0' TERM; "
                                                                    "(trap '' TERM; exec sleep 300) & "
                                                                    "echo $! > %1; wait")
                                                         .arg(pidFile)};
    configuration.workingDirectory = dir.path();

    RunService service;
    service.run(configuration);
    QVERIFY(service.isRunning());

    const pid_t childPid = waitForChildPid(pidFile);
    QVERIFY(childPid > 0);
    QCOMPARE(::kill(childPid, 0), 0);

    service.stop();

    QTRY_VERIFY_WITH_TIMEOUT(!service.isRunning(), 10000);
    QTRY_VERIFY_WITH_TIMEOUT(::kill(childPid, 0) != 0, 10000);
#endif
}

void TestRunService::destructionTerminatesSpawnedProcesses()
{
#ifdef Q_OS_WIN
    QSKIP("Requires Unix process groups");
#else
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString pidFile = dir.filePath(QStringLiteral("child.pid"));

    pid_t childPid = 0;
    {
        RunService service;
        service.run(spawningConfiguration(dir.path(), pidFile));
        childPid = waitForChildPid(pidFile);
        QVERIFY(childPid > 0);
        QCOMPARE(::kill(childPid, 0), 0);
    }

    QTRY_VERIFY_WITH_TIMEOUT(::kill(childPid, 0) != 0, 10000);
#endif
}

QTEST_MAIN(TestRunService)

#include "test_run_service.moc"
