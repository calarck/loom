// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "acp/AgentTask.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QStringList>
#include <QVector>
#include <QWidget>

#include <memory>

class QComboBox;
class QDragEnterEvent;
class QDropEvent;
class QEvent;
class QFrame;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QMenu;
class QPlainTextEdit;
class QTimer;
class QToolButton;

namespace loom {

class AcpClient;
class AgentChatView;
class AgentTaskStore;
class GitService;

class AcpPanel : public QWidget
{
    Q_OBJECT

public:
    explicit AcpPanel(QWidget* parent = nullptr);
    ~AcpPanel() override;

    void setProjectRoot(const QString& root);
    void setUseWorktreeEnabled(bool enabled);
    void setRestricted(bool restricted);
    void setActiveFile(const QString& path);
    void addContextFile(const QString& path);
    void addContextSnippet(const QString& path, const QString& text, int startLine, int endLine);
    void reloadAgents();
    void stop();

signals:
    void trustRequested();
    /// Line and column are 1-based; 0 means unset.
    void openFileRequested(const QString& path, int line, int column);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    struct ContextSnippet
    {
        QString path;
        QString text;
        int startLine = 0;
        int endLine = 0;
    };

    struct AgentEntry
    {
        QString name;
        QString program;
        QStringList arguments;
    };

    struct AgentCatalog
    {
        QJsonArray models;
        QJsonArray modes;
        QJsonArray thoughtLevels;
        QString modelId;
        QString modeId;
        QString thoughtLevelId;
        bool valid = false;
    };

    void populateAgents();
    QString resolveExecutable(const QString& program) const;
    void startTask();
    void launchAgent(const QString& workingDirectory, bool allowRevert);
    void reviewChanges();
    void resumeTask();
    void sendMessage();
    void cancelTurn();
    void persistAgentBuffer();
    void appendLine(const QString& text);
    void setStatus(const QString& text);
    void updateSendButton();
    void handlePermission(const QJsonValue& requestId, const QJsonObject& toolCall, const QJsonArray& options);
    void reloadTasks(const QString& selectId = {});
    void showTask(const AgentTask& task);
    void saveTask();
    void recordMessage(const QString& role, const QString& text);
    void updateModelCombos();
    void updateModelButton();
    void updateModeControls();
    QJsonArray modelChoices() const;
    QJsonArray modeChoices() const;
    QJsonArray thoughtLevelChoices() const;
    QString selectedModelId() const;
    QString selectedModeId() const;
    QString selectedThoughtLevelId() const;
    bool hasAgentEntry(const QString& name) const;
    bool needsModelCatalog() const;
    void applyCachedCatalog();
    void requestModelCatalog();
    void stopModelCatalogClient();
    void applyTaskAgentOptions();
    void updateSavedTask();
    void filterModels(const QString& text);
    void applyModelSelection(const QString& modelId);
    void applyModeSelection(const QString& modeId);
    void applyThoughtLevelSelection(const QString& levelId);
    void rebuildContextChips();
    void removeContextFile(const QString& path);
    QStringList contextFiles() const;
    QStringList imageContextFiles() const;
    QString promptWithContext(const QString& text) const;
    void deleteSelectedTask();
    void openTask(const QString& id);
    void importSessions();
    void importSession(const QJsonObject& session);
    void stopImportClient();
    void rebuildOverflowMenu();

    AcpClient* m_client = nullptr;
    // What the current client process was started with. A client is reused
    // only when these match, so one agent process (and its MCP connections)
    // can serve many tasks.
    QString m_clientProgram;
    QStringList m_clientArguments;
    QVector<QString> m_pendingSessionTasks;
    GitService* m_git = nullptr;
    std::unique_ptr<AgentTaskStore> m_taskStore;
    AgentTask m_currentTask;
    QVector<AgentTask> m_savedTasks;
    QComboBox* m_agents = nullptr;
    QComboBox* m_tasks = nullptr;
    QWidget* m_taskRow = nullptr;
    QComboBox* m_modes = nullptr;
    QComboBox* m_thoughtLevels = nullptr;
    QToolButton* m_modelButton = nullptr;
    QMenu* m_modelMenu = nullptr;
    QLineEdit* m_modelSearch = nullptr;
    QListWidget* m_modelList = nullptr;
    bool m_useWorktreeEnabled = false;
    QLabel* m_worktreeLabel = nullptr;
    AgentChatView* m_chat = nullptr;
    QFrame* m_composer = nullptr;
    QWidget* m_contextBar = nullptr;
    QHBoxLayout* m_contextLayout = nullptr;
    QString m_activeFile;
    QStringList m_addedContextFiles;
    QVector<ContextSnippet> m_contextSnippets;
    bool m_defaultContextEnabled = true;
    QPlainTextEdit* m_input = nullptr;
    QLabel* m_status = nullptr;
    QToolButton* m_newTaskButton = nullptr;
    QToolButton* m_reviewButton = nullptr;
    QToolButton* m_resumeButton = nullptr;
    QToolButton* m_deleteTaskButton = nullptr;
    QToolButton* m_sendButton = nullptr;
    QToolButton* m_overflowButton = nullptr;
    QMenu* m_overflowMenu = nullptr;
    QTimer* m_readyTimer = nullptr;
    QLabel* m_restrictedLabel = nullptr;
    QToolButton* m_trustButton = nullptr;
    QVector<AgentEntry> m_entries;
    QString m_projectRoot;
    QString m_worktreePath;
    QString m_activeTaskDirectory;
    QString m_agentTextBuffer;
    QString m_thoughtTextBuffer;
    // Task that owns the prompt currently running on the agent.
    QString m_turnTaskId;
    QString m_resumeSessionId;
    QString m_pendingAfterResume;
    QStringList m_queue;

    AcpClient* m_importClient = nullptr;
    QString m_importAgentName;

    AcpClient* m_catalogClient = nullptr;
    QString m_catalogAgentName;
    QHash<QString, AgentCatalog> m_agentCatalogs;

    bool m_allowRevert = false;
    bool m_turnRunning = false;
    bool m_showingHistory = false;
    bool m_restricted = false;
};

} // namespace loom
