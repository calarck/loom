// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QObject>
#include <QStringList>
#include <QVector>

class QProcess;

namespace loom {

struct RunConfiguration
{
    QString id;
    QString name;
    QString type;
    QString program;
    QStringList arguments;
    QString workingDirectory;
};

/// Python interpreter and the environment it belongs to. \c root and \c kind
/// are empty for a standalone/system interpreter that needs no activation.
struct PythonEnvironmentInfo
{
    QString interpreter;
    QString root;
    QString binDirectory;
    /// "venv", "uv", "virtualenv", "conda" or "pyenv"; empty when not an environment.
    QString kind;
    QString name;
};

QVector<RunConfiguration> detectRunConfigurations(const QString& projectRoot);
QString pythonInterpreterForProject(const QString& projectRoot);
PythonEnvironmentInfo pythonEnvironmentForInterpreter(const QString& interpreter);
PythonEnvironmentInfo pythonEnvironmentForProject(const QString& projectRoot);
QString nodeExecutableForProject(const QString& projectRoot);
QString javaExecutableForProject(const QString& projectRoot);
QString javaHomeForProject(const QString& projectRoot);
QString mavenExecutableForProject(const QString& projectRoot);
QString springBootMainClassForProject(const QString& projectRoot);
QString stripAnsiSequences(const QString& text);

/// Fully qualified main class of a Java source file, or empty when the file
/// has no main method. Only the package declaration and the file name are
/// used, so a top-level class must match its file name (as Java requires).
QString javaMainClassFromSource(const QString& source, const QString& fileName);
QString javaMainClassForFile(const QString& path);

class RunService : public QObject
{
    Q_OBJECT

public:
    explicit RunService(QObject* parent = nullptr);
    ~RunService() override;

    void run(const RunConfiguration& configuration);
    void stop();
    bool isRunning() const;

signals:
    void outputReady(const QString& text);
    void runStarted(const QString& name);
    void runFinished(int exitCode);

private:
    /// Signals the run process and everything it spawned. The run process is
    /// started in its own process group on Unix, so a tool such as npm cannot
    /// leave its node server behind.
    void terminateProcessTree(bool force);
#ifndef Q_OS_WIN
    /// Whether any process in the tracked run process group is still alive,
    /// even after the group leader (npm, sh, ...) has exited.
    bool hasLiveProcessGroup() const;
#endif

    QProcess* m_process = nullptr;
#ifndef Q_OS_WIN
    qint64 m_processGroupId = 0;
#endif
    int m_runGeneration = 0;
    bool m_running = false;
};

} // namespace loom
