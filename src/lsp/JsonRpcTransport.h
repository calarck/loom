// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QStringList>

class QProcess;

namespace loom {

class JsonRpcTransport : public QObject
{
    Q_OBJECT

public:
    enum class Framing
    {
        ContentLength,
        NewlineDelimited,
    };

    explicit JsonRpcTransport(QObject* parent = nullptr);
    ~JsonRpcTransport() override;

    void setFraming(Framing framing);
    void setExtraSearchPaths(const QStringList& directories);

    bool start(const QString& program, const QStringList& arguments, const QString& workingDirectory,
               QString* errorMessage);
    void stop();

    bool isRunning() const;
    qint64 processId() const;
    void send(const QJsonObject& message);

signals:
    void started();
    void messageReceived(const QJsonObject& message);
    void errorOccurred(const QString& message);
    void finished();

private:
    void readStandardOutput();
    void readStandardError();
    void parseBuffer();

    QProcess* m_process = nullptr;
    QByteArray m_buffer;
    QStringList m_extraSearchPaths;
    Framing m_framing = Framing::ContentLength;
};

} // namespace loom
