// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "acp/AcpPanel.h"

#include "acp/AcpClient.h"
#include "vcs/DiffReviewDialog.h"
#include "vcs/GitService.h"

#include <QAbstractButton>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

namespace loom {

AcpPanel::AcpPanel(QWidget* parent) : QWidget(parent), m_git(new GitService(this))
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(4);

    auto* topRow = new QHBoxLayout;
    topRow->setContentsMargins(0, 0, 0, 0);
    topRow->setSpacing(4);

    m_agents = new QComboBox(this);
    topRow->addWidget(m_agents, 1);

    m_newTaskButton = new QToolButton(this);
    m_newTaskButton->setText(tr("New Task"));
    topRow->addWidget(m_newTaskButton);

    m_stopButton = new QToolButton(this);
    m_stopButton->setText(tr("Stop"));
    topRow->addWidget(m_stopButton);

    root->addLayout(topRow);

    auto* secondRow = new QHBoxLayout;
    secondRow->setContentsMargins(0, 0, 0, 0);
    secondRow->setSpacing(4);

    m_useWorktree = new QCheckBox(tr("Worktree"), this);
    m_useWorktree->setChecked(true);
    m_useWorktree->setToolTip(tr("Run the agent in an isolated git worktree"));
    secondRow->addWidget(m_useWorktree);

    m_reviewButton = new QToolButton(this);
    m_reviewButton->setText(tr("Review Changes"));
    m_reviewButton->setEnabled(false);
    secondRow->addWidget(m_reviewButton);
    secondRow->addStretch(1);

    root->addLayout(secondRow);

    m_status = new QLabel(tr("ACP: idle"), this);
    m_status->setObjectName(QStringLiteral("PanelHint"));
    root->addWidget(m_status);

    m_transcript = new QPlainTextEdit(this);
    m_transcript->setReadOnly(true);
    m_transcript->setPlaceholderText(tr("Agent conversation will appear here."));
    root->addWidget(m_transcript, 1);

    auto* inputRow = new QHBoxLayout;
    inputRow->setContentsMargins(0, 0, 0, 0);
    inputRow->setSpacing(4);

    m_input = new QLineEdit(this);
    m_input->setPlaceholderText(tr("Ask the agent..."));
    m_input->setEnabled(false);
    inputRow->addWidget(m_input, 1);

    m_sendButton = new QToolButton(this);
    m_sendButton->setText(tr("Send"));
    m_sendButton->setEnabled(false);
    inputRow->addWidget(m_sendButton);

    root->addLayout(inputRow);

    populateAgents();

    connect(m_newTaskButton, &QToolButton::clicked, this, &AcpPanel::startTask);
    connect(m_reviewButton, &QToolButton::clicked, this, &AcpPanel::reviewChanges);
    connect(m_stopButton, &QToolButton::clicked, this, &AcpPanel::stop);
    connect(m_sendButton, &QToolButton::clicked, this, &AcpPanel::sendMessage);
    connect(m_input, &QLineEdit::returnPressed, this, &AcpPanel::sendMessage);
}

AcpPanel::~AcpPanel()
{
    if (m_client) {
        m_client->stop();
    }
}

void AcpPanel::setProjectRoot(const QString& root) { m_projectRoot = root; }

void AcpPanel::stop()
{
    if (m_client) {
        m_client->stop();
    }
    m_input->setEnabled(false);
    m_sendButton->setEnabled(false);
}

void AcpPanel::populateAgents()
{
    m_entries = {
        {QStringLiteral("OpenCode"), QStringLiteral("opencode"), {QStringLiteral("acp")}},
        {QStringLiteral("Gemini CLI"), QStringLiteral("gemini"), {QStringLiteral("--experimental-acp")}},
        {QStringLiteral("GitHub Copilot"), QStringLiteral("copilot"), {QStringLiteral("--acp")}},
        {QStringLiteral("Cursor"), QStringLiteral("cursor-agent"), {QStringLiteral("acp")}},
        {QStringLiteral("Qwen Code"), QStringLiteral("qwen"), {QStringLiteral("--experimental-acp")}},
        {QStringLiteral("Goose"), QStringLiteral("goose"), {QStringLiteral("acp")}},
        {QStringLiteral("Kimi CLI"), QStringLiteral("kimi"), {QStringLiteral("acp")}},
    };

    const QString custom = qEnvironmentVariable("LOOM_ACP_AGENT");
    if (!custom.isEmpty()) {
        const QStringList parts = QProcess::splitCommand(custom);
        if (!parts.isEmpty()) {
            m_entries.append(AgentEntry{QStringLiteral("Custom (LOOM_ACP_AGENT)"), parts.first(), parts.mid(1)});
        }
    }

    m_agents->clear();
    for (const AgentEntry& entry : m_entries) {
        m_agents->addItem(entry.name);
    }
}

void AcpPanel::startTask()
{
    if (m_client) {
        m_client->stop();
        m_client->deleteLater();
        m_client = nullptr;
    }

    m_reviewButton->setEnabled(false);
    m_worktreePath.clear();

    const bool useWorktree =
        m_useWorktree && m_useWorktree->isChecked() && QFileInfo::exists(m_projectRoot + QStringLiteral("/.git"));
    if (!useWorktree) {
        launchAgent(m_projectRoot, false);
        return;
    }

    const QString slug = QStringLiteral("task-") + QDateTime::currentDateTime().toString(QStringLiteral("MMdd-HHmmss"));
    const QString parent = m_projectRoot + QStringLiteral(".worktrees");
    QDir().mkpath(parent);
    const QString path = parent + QLatin1Char('/') + slug;
    const QString branch = QStringLiteral("agent/") + slug;

    m_newTaskButton->setEnabled(false);
    m_status->setText(tr("ACP: creating worktree..."));
    m_git->setRepositoryRoot(m_projectRoot);
    m_git->runCommand({QStringLiteral("worktree"), QStringLiteral("add"), QStringLiteral("-b"), branch, path},
                      [this, path, branch](int code, const QByteArray& output, const QByteArray& error) {
                          m_newTaskButton->setEnabled(true);
                          if (code != 0) {
                              appendLine(
                                  tr("Worktree failed: %1").arg(QString::fromUtf8(error.isEmpty() ? output : error)));
                              launchAgent(m_projectRoot, false);
                              return;
                          }
                          m_worktreePath = path;
                          appendLine(tr("Worktree: %1 (%2)").arg(path, branch));
                          launchAgent(path, true);
                      });
}

void AcpPanel::launchAgent(const QString& workingDirectory, bool allowRevert)
{
    m_activeTaskDirectory = workingDirectory;
    m_allowRevert = allowRevert;

    const int index = m_agents->currentIndex();
    if (index < 0 || index >= m_entries.size()) {
        return;
    }

    const AgentEntry entry = m_entries.at(index);
    m_transcript->clear();
    appendLine(tr("Starting %1...").arg(entry.name));

    m_client = new AcpClient(this);
    connect(m_client, &AcpClient::ready, this, [this](const QString& sessionId) {
        m_status->setText(tr("ACP: ready"));
        m_input->setEnabled(true);
        m_sendButton->setEnabled(true);
        appendLine(tr("[session %1]").arg(sessionId));
    });
    connect(m_client, &AcpClient::messageChunk, this, &AcpPanel::appendChunk);
    connect(m_client, &AcpClient::thoughtChunk, this,
            [this](const QString& text) { appendChunk(QStringLiteral("\n[thinking] ") + text); });
    connect(m_client, &AcpClient::toolCallStarted, this,
            [this](const QString& title, const QString& kind, const QString& status) {
                appendLine(QStringLiteral("\n[tool] %1 (%2, %3)").arg(title, kind, status));
            });
    connect(m_client, &AcpClient::toolCallUpdated, this, [this](const QString& title, const QString& status) {
        appendLine(QStringLiteral("[tool] %1: %2").arg(title, status));
    });
    connect(m_client, &AcpClient::permissionRequested, this, &AcpPanel::handlePermission);
    connect(m_client, &AcpClient::promptFinished, this, [this](const QString& reason) {
        appendLine(tr("\n[turn finished: %1]").arg(reason));
        m_input->setEnabled(true);
        m_sendButton->setEnabled(true);
        m_reviewButton->setEnabled(true);
    });
    connect(m_client, &AcpClient::stateChanged, this,
            [this](const QString& state) { m_status->setText(tr("ACP: %1").arg(state)); });
    connect(m_client, &AcpClient::logMessage, this,
            [this](const QString& message) { appendLine(QStringLiteral("[log] ") + message); });
    connect(m_client, &AcpClient::fileRead, this,
            [this](const QString& path) { appendLine(QStringLiteral("[fs] read %1").arg(path)); });
    connect(m_client, &AcpClient::fileWritten, this,
            [this](const QString& path) { appendLine(QStringLiteral("[fs] write %1").arg(path)); });

    AcpAgentConfig config;
    config.id = entry.name;
    config.name = entry.name;
    config.program = entry.program;
    config.arguments = entry.arguments;
    config.workingDirectory = workingDirectory;

    QString error;
    if (!m_client->start(config, &error)) {
        appendLine(tr("Failed to start: %1").arg(error));
    }
}

void AcpPanel::reviewChanges()
{
    if (m_activeTaskDirectory.isEmpty()) {
        return;
    }

    DiffReviewDialog dialog(m_activeTaskDirectory, m_allowRevert, this);
    dialog.exec();
}

void AcpPanel::sendMessage()
{
    const QString text = m_input->text().trimmed();
    if (text.isEmpty() || !m_client) {
        return;
    }

    appendLine(QStringLiteral("\nYou: ") + text);
    appendChunk(QStringLiteral("\nAgent: "));
    m_input->clear();
    m_input->setEnabled(false);
    m_sendButton->setEnabled(false);
    m_client->sendPrompt(text);
}

void AcpPanel::appendLine(const QString& text) { m_transcript->appendPlainText(text); }

void AcpPanel::appendChunk(const QString& text)
{
    QTextCursor cursor(m_transcript->document());
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(text);
    m_transcript->setTextCursor(cursor);
    m_transcript->ensureCursorVisible();
}

void AcpPanel::handlePermission(const QJsonValue& requestId, const QJsonObject& toolCall, const QJsonArray& options)
{
    QMessageBox box(this);
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(tr("Agent Permission"));
    box.setText(tr("The agent wants to: %1").arg(toolCall.value(QStringLiteral("title")).toString()));
    box.setInformativeText(toolCall.value(QStringLiteral("kind")).toString());

    QVector<QString> optionIds;
    QVector<QAbstractButton*> buttons;
    for (const QJsonValue& value : options) {
        const QJsonObject option = value.toObject();
        const QString optionId = option.value(QStringLiteral("optionId")).toString();
        const QString name = option.value(QStringLiteral("name")).toString(optionId);
        optionIds.append(optionId);
        buttons.append(box.addButton(name, QMessageBox::ActionRole));
    }

    box.exec();

    const int index = buttons.indexOf(box.clickedButton());
    if (index >= 0 && m_client) {
        m_client->respondPermission(requestId, optionIds.at(index));
    }
}

} // namespace loom
