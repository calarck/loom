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

QVector<RunConfiguration> detectRunConfigurations(const QString& projectRoot);
QString pythonInterpreterForProject(const QString& projectRoot);
QString nodeExecutableForProject(const QString& projectRoot);
QString stripAnsiSequences(const QString& text);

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
    QProcess* m_process = nullptr;
    bool m_running = false;
};

} // namespace loom
