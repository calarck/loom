// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "terminal/TerminalPanel.h"

#include "editor/EditorTabBar.h"
#include "run/RunService.h"
#include "terminal/TerminalView.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QTabWidget>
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

    auto* newButton = new QToolButton(this);
    newButton->setObjectName(QStringLiteral("newTerminalButton"));
    newButton->setText(tr("New Terminal"));
    newButton->setToolTip(tr("Open a new terminal in the project folder"));
    toolbar->addWidget(newButton);

    auto* restartButton = new QToolButton(this);
    restartButton->setObjectName(QStringLiteral("restartTerminalButton"));
    restartButton->setText(tr("Restart"));
    toolbar->addWidget(restartButton);

    auto* stopButton = new QToolButton(this);
    stopButton->setObjectName(QStringLiteral("stopTerminalButton"));
    stopButton->setText(tr("Stop"));
    stopButton->setToolTip(tr("Send Ctrl+C to the running command"));
    toolbar->addWidget(stopButton);

    auto* clearButton = new QToolButton(this);
    clearButton->setObjectName(QStringLiteral("clearTerminalButton"));
    clearButton->setText(tr("Clear"));
    toolbar->addWidget(clearButton);

    root->addLayout(toolbar);

    m_tabs = new WheelSafeTabWidget(this);
    m_tabs->setObjectName(QStringLiteral("terminalTabs"));
    m_tabs->setDocumentMode(true);
    m_tabs->setUsesScrollButtons(true);
    m_tabs->setTabBarAutoHide(true);
    root->addWidget(m_tabs, 1);

    connect(newButton, &QToolButton::clicked, this, [this] { addConsole(); });
    connect(restartButton, &QToolButton::clicked, this, [this] {
        TerminalView* view = currentConsole();
        if (!view) {
            return;
        }
        applyProjectEnvironment(view);
        view->stopShell();
        view->startShell(m_workingDirectory);
    });
    connect(stopButton, &QToolButton::clicked, this, [this] {
        if (TerminalView* view = currentConsole()) {
            view->sendInterrupt();
        }
    });
    connect(clearButton, &QToolButton::clicked, this, [this] {
        if (TerminalView* view = currentConsole()) {
            view->clearScreen();
        }
    });
    connect(m_tabs, &QTabWidget::currentChanged, this, [this](int) {
        updateActiveTitle();
        if (TerminalView* view = currentConsole()) {
            view->setFocus();
        }
    });
    connect(m_tabs, &QTabWidget::tabCloseRequested, this, &TerminalPanel::closeConsole);

    createConsole(false);
}

TerminalPanel::~TerminalPanel() = default;

TerminalView* TerminalPanel::createConsole(bool startShell)
{
    auto* view = new TerminalView(m_tabs);
    if (m_terminalFontSize > 0) {
        view->setTerminalFontSize(m_terminalFontSize);
    }
    view->setProperty("loomConsoleTitle", tr("Terminal"));

    connect(view, &TerminalView::titleChanged, this, [this, view](const QString& title) {
        const QString normalized = title.trimmed().isEmpty() ? tr("Terminal") : title.trimmed();
        view->setProperty("loomConsoleTitle", normalized);
        const int index = m_tabs->indexOf(view);
        if (index >= 0) {
            m_tabs->setTabToolTip(index, normalized);
        }
        if (view == currentConsole()) {
            m_titleLabel->setText(normalized);
        }
    });
    connect(view, &TerminalView::shellExited, this, [this, view](int exitCode) {
        const QString title = tr("Terminal (exited %1)").arg(exitCode);
        view->setProperty("loomConsoleTitle", title);
        if (view == currentConsole()) {
            m_titleLabel->setText(title);
        }
    });

    const QString tabTitle = tr("Terminal %1").arg(++m_nextConsoleNumber);
    const int index = m_tabs->addTab(view, tabTitle);
    m_tabs->setTabToolTip(index, tr("Terminal"));
    m_tabs->setCurrentIndex(index);
    updateTabBarVisibility();

    if (startShell) {
        applyProjectEnvironment(view);
        view->startShell(m_workingDirectory);
        view->setFocus();
    }
    return view;
}

TerminalView* TerminalPanel::addConsole() { return createConsole(true); }

TerminalView* TerminalPanel::newConsole() { return addConsole(); }

TerminalView* TerminalPanel::currentConsole() const { return qobject_cast<TerminalView*>(m_tabs->currentWidget()); }

TerminalView* TerminalPanel::consoleAt(int index) const
{
    if (index < 0 || index >= m_tabs->count()) {
        return nullptr;
    }
    return qobject_cast<TerminalView*>(m_tabs->widget(index));
}

int TerminalPanel::consoleCount() const { return m_tabs->count(); }

void TerminalPanel::applyProjectEnvironment(TerminalView* view)
{
    if (!view) {
        return;
    }
    const PythonEnvironmentInfo environment = pythonEnvironmentForProject(m_workingDirectory);
    view->setActiveEnvironment(environment.root, environment.binDirectory, environment.kind, environment.name);
}

void TerminalPanel::updateTabBarVisibility()
{
    const bool multiple = m_tabs->count() > 1;
    m_tabs->setTabsClosable(multiple);
}

void TerminalPanel::updateActiveTitle()
{
    TerminalView* view = currentConsole();
    if (!view) {
        m_titleLabel->setText(tr("Terminal"));
        return;
    }
    const QString title = view->property("loomConsoleTitle").toString();
    m_titleLabel->setText(title.isEmpty() ? tr("Terminal") : title);
}

void TerminalPanel::closeConsole(int index)
{
    if (m_tabs->count() <= 1) {
        return;
    }
    TerminalView* view = consoleAt(index);
    if (!view) {
        return;
    }
    view->stopShell();
    m_tabs->removeTab(index);
    view->deleteLater();
    updateTabBarVisibility();
    updateActiveTitle();
}

void TerminalPanel::setWorkingDirectory(const QString& directory)
{
    m_workingDirectory = directory;
    for (int i = 0; i < consoleCount(); ++i) {
        if (TerminalView* view = consoleAt(i)) {
            view->setWorkingDirectory(directory);
        }
    }
}

void TerminalPanel::startShell()
{
    for (int i = 0; i < consoleCount(); ++i) {
        if (TerminalView* view = consoleAt(i)) {
            applyProjectEnvironment(view);
            view->startShell(m_workingDirectory);
        }
    }
}

void TerminalPanel::setTerminalFontSize(int pointSize)
{
    m_terminalFontSize = pointSize;
    for (int i = 0; i < consoleCount(); ++i) {
        if (TerminalView* view = consoleAt(i)) {
            view->setTerminalFontSize(pointSize);
        }
    }
}

void TerminalPanel::stopShell()
{
    for (int i = 0; i < consoleCount(); ++i) {
        if (TerminalView* view = consoleAt(i)) {
            view->stopShell();
        }
    }
}

bool TerminalPanel::hasRunningProcess() const
{
    for (int i = 0; i < consoleCount(); ++i) {
        if (TerminalView* view = consoleAt(i); view && view->hasRunningProcess()) {
            return true;
        }
    }
    return false;
}

} // namespace loom
