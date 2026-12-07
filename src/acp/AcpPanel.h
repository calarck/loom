// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QToolButton;

namespace loom {

class AcpClient;

class AcpPanel : public QWidget
{
    Q_OBJECT

public:
    explicit AcpPanel(QWidget* parent = nullptr);
    ~AcpPanel() override;

    void setProjectRoot(const QString& root);
    void stop();

private:
    struct AgentEntry
    {
        QString name;
        QString program;
        QStringList arguments;
    };

    void populateAgents();
    void startTask();
    void sendMessage();
    void appendLine(const QString& text);
    void appendChunk(const QString& text);
    void handlePermission(const QJsonValue& requestId, const QJsonObject& toolCall, const QJsonArray& options);

    AcpClient* m_client = nullptr;
    QComboBox* m_agents = nullptr;
    QPlainTextEdit* m_transcript = nullptr;
    QLineEdit* m_input = nullptr;
    QLabel* m_status = nullptr;
    QToolButton* m_sendButton = nullptr;
    QToolButton* m_stopButton = nullptr;
    QVector<AgentEntry> m_entries;
    QString m_projectRoot;
};

} // namespace loom
