// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "acp/AcpClient.h"

#include <QDialog>
#include <QVector>

class QComboBox;
class QDialogButtonBox;
class QJsonArray;
class QJsonObject;
class QJsonValue;
class QLabel;
class QPushButton;

namespace loom {

/// Lets the user pick an ACP agent and model, then asks the agent to write a
/// commit message for the given diff context.
class CommitMessageDialog : public QDialog
{
    Q_OBJECT

public:
    CommitMessageDialog(const QString& projectRoot, const QString& context, QWidget* parent = nullptr);
    ~CommitMessageDialog() override;

    QString message() const;

protected:
    void reject() override;

private:
    void startAgent();
    void stopAgent();
    void generate();
    void updateModelList();
    void handlePermission(const QJsonValue& requestId, const QJsonObject& toolCall, const QJsonArray& options);
    QString prompt() const;
    static QString cleanMessage(const QString& text);

    AcpClient* m_client = nullptr;
    QComboBox* m_agents = nullptr;
    QComboBox* m_models = nullptr;
    QLabel* m_status = nullptr;
    QPushButton* m_generateButton = nullptr;
    QDialogButtonBox* m_buttons = nullptr;
    QVector<AcpAgentConfig> m_agentConfigs;
    QString m_projectRoot;
    QString m_context;
    QString m_buffer;
    QString m_message;
    int m_generation = 0;
};

} // namespace loom
