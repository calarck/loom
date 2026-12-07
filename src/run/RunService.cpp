// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "run/RunService.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>

namespace {

QString pythonInterpreter(const QString& projectRoot)
{
    const QStringList candidates{
        projectRoot + QStringLiteral("/.venv/bin/python"),
        projectRoot + QStringLiteral("/venv/bin/python"),
    };
    for (const QString& candidate : candidates) {
        if (QFileInfo(candidate).isExecutable()) {
            return candidate;
        }
    }
    return QStandardPaths::findExecutable(QStringLiteral("python3"));
}

QString packageManager(const QString& projectRoot)
{
    if (QFileInfo::exists(projectRoot + QStringLiteral("/pnpm-lock.yaml"))) {
        return QStringLiteral("pnpm");
    }
    if (QFileInfo::exists(projectRoot + QStringLiteral("/yarn.lock"))) {
        return QStringLiteral("yarn");
    }
    if (QFileInfo::exists(projectRoot + QStringLiteral("/bun.lockb"))) {
        return QStringLiteral("bun");
    }
    return QStringLiteral("npm");
}

} // namespace

namespace loom {

QString stripAnsiSequences(const QString& text)
{
    QString result = text;

    static const QRegularExpression osc(QStringLiteral("\x1b\\].*?(?:\x07|\x1b\\\\)"),
                                        QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression csi(QStringLiteral("\x1b\\[[0-9;?]*[ -/]*[@-~]"));
    result.remove(osc);
    result.remove(csi);
    return result;
}

QVector<RunConfiguration> detectRunConfigurations(const QString& projectRoot)
{
    QVector<RunConfiguration> configurations;

    const QString packageJsonPath = projectRoot + QStringLiteral("/package.json");
    QFile packageJson(packageJsonPath);
    if (packageJson.open(QIODevice::ReadOnly)) {
        const QJsonObject object = QJsonDocument::fromJson(packageJson.readAll()).object();
        const QJsonObject scripts = object.value(QStringLiteral("scripts")).toObject();
        const QString manager = packageManager(projectRoot);
        for (auto it = scripts.begin(); it != scripts.end(); ++it) {
            RunConfiguration configuration;
            configuration.id = QStringLiteral("node:") + it.key();
            configuration.name = QStringLiteral("%1: %2").arg(manager, it.key());
            configuration.type = QStringLiteral("node");
            configuration.program = manager;
            configuration.arguments = {QStringLiteral("run"), it.key()};
            configuration.workingDirectory = projectRoot;
            configurations.append(configuration);
        }
    }

    const QString python = pythonInterpreter(projectRoot);
    if (!python.isEmpty()) {
        if (QFileInfo::exists(projectRoot + QStringLiteral("/main.py"))) {
            configurations.append(RunConfiguration{QStringLiteral("python:main"),
                                                   QStringLiteral("Python: main.py"),
                                                   QStringLiteral("python"),
                                                   python,
                                                   {QStringLiteral("main.py")},
                                                   projectRoot});
        }
        if (QFileInfo::exists(projectRoot + QStringLiteral("/manage.py"))) {
            configurations.append(RunConfiguration{QStringLiteral("python:django"),
                                                   QStringLiteral("Django: runserver"),
                                                   QStringLiteral("python"),
                                                   python,
                                                   {QStringLiteral("manage.py"), QStringLiteral("runserver")},
                                                   projectRoot});
        }
        if (QFileInfo::exists(projectRoot + QStringLiteral("/pyproject.toml")) ||
            QFileInfo::exists(projectRoot + QStringLiteral("/pytest.ini"))) {
            configurations.append(RunConfiguration{QStringLiteral("python:pytest"),
                                                   QStringLiteral("pytest"),
                                                   QStringLiteral("python"),
                                                   python,
                                                   {QStringLiteral("-m"), QStringLiteral("pytest")},
                                                   projectRoot});
        }
    }

    return configurations;
}

RunService::RunService(QObject* parent) : QObject(parent), m_process(new QProcess(this))
{
    m_process->setProcessChannelMode(QProcess::MergedChannels);

    connect(m_process, &QProcess::readyReadStandardOutput, this, [this] {
        const QString text = stripAnsiSequences(QString::fromUtf8(m_process->readAllStandardOutput()));
        if (!text.isEmpty()) {
            emit outputReady(text);
        }
    });
    connect(m_process, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus) {
        m_running = false;
        emit outputReady(QStringLiteral("\n[exit %1]\n").arg(exitCode));
        emit runFinished(exitCode);
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            m_running = false;
            emit outputReady(QStringLiteral("[failed to start: %1]\n").arg(m_process->errorString()));
            emit runFinished(-1);
        }
    });
}

RunService::~RunService()
{
    if (m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(500);
    }
}

void RunService::run(const RunConfiguration& configuration)
{
    if (m_running) {
        emit outputReady(tr("\n[a process is already running]\n"));
        return;
    }

    m_running = true;
    m_process->setWorkingDirectory(configuration.workingDirectory);
    m_process->start(configuration.program, configuration.arguments);
    emit runStarted(configuration.name);
    emit outputReady(
        QStringLiteral("$ %1 %2\n").arg(configuration.program, configuration.arguments.join(QLatin1Char(' '))));
}

void RunService::stop()
{
    if (m_process->state() == QProcess::NotRunning) {
        return;
    }

    m_process->terminate();
    QProcess* process = m_process;
    QTimer::singleShot(500, process, [process] {
        if (process->state() != QProcess::NotRunning) {
            process->kill();
        }
    });
}

bool RunService::isRunning() const { return m_running; }

} // namespace loom
