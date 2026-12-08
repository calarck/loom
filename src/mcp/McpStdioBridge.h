// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QObject>
#include <QQueue>
#include <QString>
#include <QUrl>

class QNetworkAccessManager;
class QThread;

namespace loom {

class McpStdioBridge : public QObject
{
    Q_OBJECT

public:
    explicit McpStdioBridge(QObject* parent = nullptr);
    ~McpStdioBridge() override;

    bool connectToRunningInstance(QString* errorMessage);
    void start();

signals:
    void finished();

private:
    void queueLine(const QByteArray& line);
    void sendNext();

    QNetworkAccessManager* m_network = nullptr;
    QUrl m_url;
    QString m_token;
    QQueue<QByteArray> m_queue;
    QThread* m_readerThread = nullptr;
    bool m_busy = false;
    bool m_eof = false;
};

} // namespace loom
