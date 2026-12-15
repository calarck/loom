// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "terminal/TerminalPanel.h"

#include "terminal/TerminalView.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QVBoxLayout>

namespace loom {

TerminalPanel::TerminalPanel(QWidget* parent) : QWidget(parent)
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(4);

    auto* toolbar = new QHBoxLayout;
    toolbar->setContentsMargins(0, 0, 0, 0);
    toolbar->setSpacing(4);

    m_titleLabel = new QLabel(tr("Terminal"), this);
    m_titleLabel->setObjectName(QStringLiteral("PanelHint"));
    toolbar->addWidget(m_titleLabel, 1);

    auto* restartButton = new QToolButton(this);
    restartButton->setText(tr("Restart"));
    toolbar->addWidget(restartButton);

    auto* stopButton = new QToolButton(this);
    stopButton->setText(tr("Stop"));
    stopButton->setToolTip(tr("Send Ctrl+C to the running command"));
    toolbar->addWidget(stopButton);

    auto* clearButton = new QToolButton(this);
    clearButton->setText(tr("Clear"));
    toolbar->addWidget(clearButton);

    root->addLayout(toolbar);

    m_view = new TerminalView(this);
    root->addWidget(m_view, 1);

    connect(restartButton, &QToolButton::clicked, this, [this] {
        m_view->stopShell();
        m_view->startShell(m_workingDirectory);
    });
    connect(stopButton, &QToolButton::clicked, m_view, &TerminalView::sendInterrupt);
    connect(clearButton, &QToolButton::clicked, m_view, &TerminalView::clearScreen);
    connect(m_view, &TerminalView::titleChanged, this,
            [this](const QString& title) { m_titleLabel->setText(title.isEmpty() ? tr("Terminal") : title); });
    connect(m_view, &TerminalView::shellExited, this,
            [this](int exitCode) { m_titleLabel->setText(tr("Terminal (exited %1)").arg(exitCode)); });
}

TerminalPanel::~TerminalPanel() = default;

void TerminalPanel::setWorkingDirectory(const QString& directory)
{
    m_workingDirectory = directory;
    m_view->setWorkingDirectory(directory);
}

void TerminalPanel::startShell() { m_view->startShell(m_workingDirectory); }

void TerminalPanel::setTerminalFontSize(int pointSize) { m_view->setTerminalFontSize(pointSize); }

void TerminalPanel::stopShell() { m_view->stopShell(); }

bool TerminalPanel::hasRunningProcess() const { return m_view->hasRunningProcess(); }

} // namespace loom
