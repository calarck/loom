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
class QCheckBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QToolButton;

namespace loom {

class AcpClient;
class GitService;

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
    void launchAgent(const QString& workingDirectory, bool allowRevert);
    void reviewChanges();
    void sendMessage();
    void appendLine(const QString& text);
    void appendChunk(const QString& text);
    void handlePermission(const QJsonValue& requestId, const QJsonObject& toolCall, const QJsonArray& options);

    AcpClient* m_client = nullptr;
    GitService* m_git = nullptr;
    QComboBox* m_agents = nullptr;
    QCheckBox* m_useWorktree = nullptr;
    QPlainTextEdit* m_transcript = nullptr;
    QLineEdit* m_input = nullptr;
    QLabel* m_status = nullptr;
    QToolButton* m_newTaskButton = nullptr;
    QToolButton* m_reviewButton = nullptr;
    QToolButton* m_sendButton = nullptr;
    QToolButton* m_stopButton = nullptr;
    QVector<AgentEntry> m_entries;
    QString m_projectRoot;
    QString m_worktreePath;
    QString m_activeTaskDirectory;
    bool m_allowRevert = false;
};

} // namespace loom
