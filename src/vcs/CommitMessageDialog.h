// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "acp/AcpClient.h"

#include <QDialog>
#include <QVector>

class QComboBox;
class QDialogButtonBox;
class QLabel;
class QPlainTextEdit;

namespace loom {

struct Settings;

/// Instruction sent to the agent before the diff. The diff is appended
/// automatically, so the prompt itself only describes what to write.
QString defaultCommitMessagePrompt();

/// Agent choices available for commit messages, including the custom agent
/// configured in the settings.
QVector<AcpAgentConfig> commitMessageAgentConfigs();

/// Provider and model label for the configured commit message model.
QString commitMessageModelLabel(const Settings& settings);

/// Id of the cheapest effort level the agent offers, or an empty string.
QString lowestThoughtLevelId(const QJsonArray& levels);

/// The instructions followed by the (truncated) diff context.
QString buildCommitMessagePrompt(const QString& instructions, const QString& context);

/// Strips markdown fences and surrounding whitespace from an agent reply.
QString cleanCommitMessage(const QString& text);

/// Configures the ACP agent, model and prompt used for AI commit messages.
class CommitMessageSettingsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit CommitMessageSettingsDialog(const QString& projectRoot, QWidget* parent = nullptr);
    ~CommitMessageSettingsDialog() override;

protected:
    void reject() override;

private:
    void startAgent();
    void stopAgent();
    void updateModelList();
    void save();
    void restoreDefaultPrompt();

    AcpClient* m_client = nullptr;
    QComboBox* m_agents = nullptr;
    QComboBox* m_models = nullptr;
    QPlainTextEdit* m_prompt = nullptr;
    QLabel* m_status = nullptr;
    QDialogButtonBox* m_buttons = nullptr;
    QVector<AcpAgentConfig> m_agentConfigs;
    QString m_projectRoot;
    int m_generation = 0;
};

} // namespace loom
