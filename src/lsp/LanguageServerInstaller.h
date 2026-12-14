// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

class QNetworkAccessManager;
class QNetworkReply;
class QProcess;

namespace loom {

class LanguageServerInstaller : public QObject
{
    Q_OBJECT

public:
    struct Target
    {
        QString languageId;
        QString displayName;
        QString packageHint;
        bool installable = true;
    };

    explicit LanguageServerInstaller(QObject* parent = nullptr);
    ~LanguageServerInstaller() override;

    static QVector<Target> targets();
    static QString installRoot();
    static QString managedExecutable(const QString& languageId);
    static QString detectedExecutable(const QString& languageId);
    static QStringList executableCandidates(const QString& languageId);
    static QString runtimeBinDirectory();

    bool isRunning() const;
    void install(const QString& languageId);

signals:
    void output(const QString& text);
    void finished(const QString& languageId, bool success, const QString& message);

private:
    struct Step
    {
        QString program;
        QStringList arguments;
    };

    enum class Phase
    {
        Idle,
        FetchingIndex,
        DownloadingRuntime,
    };

    static QString runtimeDirectory();
    static QString runtimeNodeExecutable();
    static QString runtimeNpmCli();
    static QString nodeDirectory();
    static QString nodeBinDirectory();
    static QString nodeServerExecutable();
    static QString platformFileKey();
    static QString platformBinaryKey();
    static bool platformUsesZip();

    QVector<Step> buildSteps(const QString& languageId) const;
    void startDownload(const QString& url);
    void handleDownloadFinished();
    void startPackageInstall();
    void startNextStep();
    void finish(bool success, const QString& message);

    QNetworkAccessManager* m_network = nullptr;
    QNetworkReply* m_reply = nullptr;
    QProcess* m_process = nullptr;
    Phase m_phase = Phase::Idle;
    QString m_languageId;
    QByteArray m_download;
    int m_lastProgress = -1;
    QVector<Step> m_steps;
    int m_stepIndex = 0;
};

} // namespace loom
