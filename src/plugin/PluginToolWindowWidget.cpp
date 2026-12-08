// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "plugin/PluginToolWindowWidget.h"

#include "plugin/PluginManager.h"

#include <QHBoxLayout>
#include <QPlainTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace loom {

PluginToolWindowWidget::PluginToolWindowWidget(PluginManager* manager, QString commandId, QWidget* parent)
    : QWidget(parent), m_manager(manager), m_commandId(std::move(commandId))
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(4);

    auto* controls = new QHBoxLayout;
    controls->setContentsMargins(0, 0, 0, 0);

    auto* refreshButton = new QToolButton(this);
    refreshButton->setText(tr("Refresh"));
    controls->addWidget(refreshButton);
    controls->addStretch(1);

    root->addLayout(controls);

    m_output = new QPlainTextEdit(this);
    m_output->setReadOnly(true);
    m_output->setLineWrapMode(QPlainTextEdit::NoWrap);
    root->addWidget(m_output, 1);

    connect(refreshButton, &QToolButton::clicked, this, &PluginToolWindowWidget::refresh);
    QTimer::singleShot(0, this, &PluginToolWindowWidget::refresh);
}

void PluginToolWindowWidget::refresh()
{
    if (!m_manager) {
        return;
    }

    m_output->setPlainText(tr("Running %1...").arg(m_commandId));
    m_manager->executeCommand(m_commandId, [this](bool success, const QString& text) {
        m_output->setPlainText(success ? text : tr("Plugin error: %1").arg(text));
    });
}

} // namespace loom
