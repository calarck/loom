// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "dap/DebugPanel.h"

#include "core/NodeRuntime.h"
#include "run/RunService.h"
#include "workbench/components/Ui.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QSplitter>
#include <QStandardPaths>
#include <QTextCursor>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

#include <functional>

namespace loom {

namespace {
constexpr int kReferenceRole = Qt::UserRole;
constexpr int kLoadedRole = Qt::UserRole + 1;

QString nodeAdapterPath()
{
    QFile resource(QStringLiteral(":/tools/node-dap-adapter.js"));
    if (!resource.open(QIODevice::ReadOnly)) {
        return {};
    }

    const QByteArray contents = resource.readAll();
    const QString directory = QStandardPaths::writableLocation(QStandardPaths::TempLocation) + QStringLiteral("/loom");
    if (!QDir().mkpath(directory)) {
        return {};
    }

    const QString hash =
        QString::fromLatin1(QCryptographicHash::hash(contents, QCryptographicHash::Sha256).toHex().left(12));
    const QString path = directory + QStringLiteral("/node-dap-adapter-%1.js").arg(hash);

    QFile output(path);
    if (!output.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return {};
    }
    output.write(contents);
    return path;
}

} // namespace

DebugPanel::DebugPanel(QWidget* parent) : QWidget(parent)
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(4);

    auto* controls = new QHBoxLayout;
    controls->setContentsMargins(0, 0, 0, 0);
    controls->setSpacing(4);

    m_startButton = new QToolButton(this);
    m_startButton->setText(tr("Start"));
    controls->addWidget(m_startButton);

    m_stopButton = new QToolButton(this);
    m_stopButton->setText(tr("Stop"));
    controls->addWidget(m_stopButton);

    m_continueButton = new QToolButton(this);
    m_continueButton->setText(tr("Continue"));
    controls->addWidget(m_continueButton);

    m_nextButton = new QToolButton(this);
    m_nextButton->setText(tr("Step Over"));
    controls->addWidget(m_nextButton);

    m_stepInButton = new QToolButton(this);
    m_stepInButton->setText(tr("Step Into"));
    controls->addWidget(m_stepInButton);

    m_stepOutButton = new QToolButton(this);
    m_stepOutButton->setText(tr("Step Out"));
    controls->addWidget(m_stepOutButton);

    m_status = new QLabel(tr("Debug: idle"), this);
    m_status->setObjectName(QStringLiteral("PanelHint"));
    controls->addWidget(m_status);
    controls->addStretch(1);

    root->addLayout(controls);

    auto* vertical = new QSplitter(Qt::Vertical, this);

    auto* top = new QSplitter(Qt::Horizontal, vertical);
    m_stack = ui::list(top);
    m_stack->setMinimumWidth(220);
    m_variables = ui::tree({tr("Name"), tr("Value"), tr("Type")}, top);
    m_variables->header()->setStretchLastSection(false);
    m_variables->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_variables->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_variables->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    top->addWidget(m_stack);
    top->addWidget(m_variables);
    top->setStretchFactor(0, 1);
    top->setStretchFactor(1, 2);

    m_console = new QPlainTextEdit(vertical);
    m_console->setReadOnly(true);
    m_console->setMaximumBlockCount(3000);
    m_console->setLineWrapMode(QPlainTextEdit::NoWrap);

    vertical->addWidget(top);
    vertical->addWidget(m_console);
    vertical->setStretchFactor(0, 3);
    vertical->setStretchFactor(1, 1);
    root->addWidget(vertical, 1);

    connect(m_startButton, &QToolButton::clicked, this, [this] {
        if (!m_currentFile.isEmpty()) {
            startDebugging(m_currentFile);
        }
    });
    connect(m_stopButton, &QToolButton::clicked, this, &DebugPanel::stopDebugging);
    connect(m_continueButton, &QToolButton::clicked, this, [this] {
        if (m_client && m_threadId > 0) {
            m_client->continueExecution(m_threadId);
        }
    });
    connect(m_nextButton, &QToolButton::clicked, this, [this] {
        if (m_client && m_threadId > 0) {
            m_client->next(m_threadId);
        }
    });
    connect(m_stepInButton, &QToolButton::clicked, this, [this] {
        if (m_client && m_threadId > 0) {
            m_client->stepIn(m_threadId);
        }
    });
    connect(m_stepOutButton, &QToolButton::clicked, this, [this] {
        if (m_client && m_threadId > 0) {
            m_client->stepOut(m_threadId);
        }
    });
    connect(m_stack, &QListWidget::currentRowChanged, this, [this](int row) {
        if (!m_client || row < 0) {
            return;
        }
        QListWidgetItem* item = m_stack->item(row);
        if (item) {
            m_client->requestScopes(item->data(Qt::UserRole).toInt());
        }
    });
    connect(m_variables, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem* item) {
        if (!m_client || !item || item->data(0, kLoadedRole).toBool()) {
            return;
        }
        const int reference = item->data(0, kReferenceRole).toInt();
        if (reference > 0) {
            item->setData(0, kLoadedRole, true);
            m_client->requestVariables(reference);
        }
    });

    updateControls();
}

void DebugPanel::setProjectRoot(const QString& root) { m_projectRoot = root; }

void DebugPanel::setBreakpoint(const QString& path, int line, bool enabled)
{
    if (path.isEmpty()) {
        return;
    }

    QSet<int>& lines = m_breakpoints[path];
    if (enabled) {
        lines.insert(line);
    } else {
        lines.remove(line);
    }

    if (m_client && m_sessionActive) {
        m_client->setBreakpoints(path, QVector<int>(lines.cbegin(), lines.cend()));
    }
}

void DebugPanel::startDebugging(const QString& path)
{
    if (m_sessionActive || path.isEmpty()) {
        return;
    }

    QString adapterProgram;
    QStringList adapterArguments;
    QString nodeRuntime;
    m_pythonInterpreter.clear();

    if (path.endsWith(QStringLiteral(".py"))) {
        adapterProgram = QStringLiteral("python3");
        adapterArguments = {QStringLiteral("-m"), QStringLiteral("debugpy.adapter")};
        m_pythonInterpreter = pythonInterpreterForProject(m_projectRoot);
        if (m_pythonInterpreter.isEmpty()) {
            m_pythonInterpreter = QStringLiteral("python3");
        }
    } else if (path.endsWith(QStringLiteral(".js")) || path.endsWith(QStringLiteral(".mjs")) ||
               path.endsWith(QStringLiteral(".cjs"))) {
        const QString adapter = nodeAdapterPath();
        if (adapter.isEmpty()) {
            appendConsole(tr("[could not extract the Node debug adapter]\n"));
            return;
        }
        nodeRuntime = nodeExecutableForProject(m_projectRoot);
        adapterProgram = nodeRuntime.isEmpty() ? QStringLiteral("node") : nodeRuntime;
        adapterArguments = {adapter};
    } else {
        appendConsole(tr("[no debug adapter for this file type]\n"));
        return;
    }

    m_currentFile = path;
    m_client = new DapClient(this);

    connect(m_client, &DapClient::initialized, this, &DebugPanel::onInitialized);
    connect(m_client, &DapClient::stopped, this, &DebugPanel::onStopped);
    connect(m_client, &DapClient::stackReady, this, &DebugPanel::onStackReady);
    connect(m_client, &DapClient::scopesReady, this, &DebugPanel::onScopesReady);
    connect(m_client, &DapClient::variablesReady, this, &DebugPanel::onVariablesReady);
    connect(m_client, &DapClient::outputReady, this, &DebugPanel::appendConsole);
    connect(m_client, &DapClient::logMessage, this,
            [this](const QString& message) { appendConsole(QStringLiteral("[log] ") + message + QLatin1Char('\n')); });
    connect(m_client, &DapClient::stateChanged, this, [this](const QString& state) {
        m_status->setText(tr("Debug: %1").arg(state));
        updateControls();
    });
    connect(m_client, &DapClient::terminated, this, [this] {
        appendConsole(tr("[debug session terminated]\n"));
        m_sessionActive = false;
        updateControls();
    });

    if (!nodeRuntime.isEmpty()) {
        m_client->setExtraSearchPaths({nodeBinDirectory(nodeRuntime)});
    }

    QString error;
    if (!m_client->start(adapterProgram, adapterArguments, m_projectRoot, &error)) {
        appendConsole(tr("[failed to start debugger: %1]\n").arg(error));
        return;
    }

    m_sessionActive = true;
    appendConsole(tr("[debugging %1]\n").arg(QFileInfo(path).fileName()));
    updateControls();
}

void DebugPanel::stopDebugging()
{
    if (m_client) {
        m_client->disconnect();
    }
    m_sessionActive = false;
    updateControls();
}

void DebugPanel::onInitialized()
{
    if (!m_client) {
        return;
    }

    for (auto it = m_breakpoints.cbegin(); it != m_breakpoints.cend(); ++it) {
        m_client->setBreakpoints(it.key(), QVector<int>(it.value().cbegin(), it.value().cend()));
    }

    const QFileInfo info(m_currentFile);
    m_client->launch(m_currentFile, {}, info.absolutePath(), m_pythonInterpreter);
}

void DebugPanel::onStopped(int threadId, const QString& reason)
{
    m_threadId = threadId;
    appendConsole(tr("[stopped: %1]\n").arg(reason));
    if (m_client) {
        m_client->requestState(threadId);
    }
}

void DebugPanel::onStackReady(const QVector<StackFrame>& frames)
{
    m_stack->clear();
    for (const StackFrame& frame : frames) {
        auto* item = new QListWidgetItem(
            QStringLiteral("%1  %2:%3").arg(frame.name).arg(QFileInfo(frame.path).fileName()).arg(frame.line), m_stack);
        item->setData(Qt::UserRole, frame.id);
    }

    if (!frames.isEmpty()) {
        m_stack->setCurrentRow(0);
    }
}

void DebugPanel::onScopesReady(int frameId, const QVector<Variable>& scopes)
{
    Q_UNUSED(frameId);
    m_variables->clear();

    for (const Variable& scope : scopes) {
        auto* item = new QTreeWidgetItem(m_variables);
        item->setText(0, scope.name);
        item->setText(2, scope.type);
        item->setData(0, kReferenceRole, scope.variablesReference);
        item->setData(0, kLoadedRole, false);
        if (scope.variablesReference > 0) {
            new QTreeWidgetItem(item);
        }
    }

    for (int i = 0; i < m_variables->topLevelItemCount(); ++i) {
        m_variables->topLevelItem(i)->setExpanded(true);
    }
}

void DebugPanel::onVariablesReady(int variablesReference, const QVector<Variable>& variables)
{
    QTreeWidgetItem* target = findItemByReference(variablesReference);
    if (!target) {
        return;
    }

    target->takeChildren();
    for (const Variable& variable : variables) {
        addVariableItem(target, variable);
    }
}

void DebugPanel::addVariableItem(QTreeWidgetItem* parent, const Variable& variable)
{
    auto* item = new QTreeWidgetItem(parent);
    item->setText(0, variable.name);
    item->setText(1, variable.value);
    item->setText(2, variable.type);
    item->setData(0, kReferenceRole, variable.variablesReference);
    item->setData(0, kLoadedRole, false);
    if (variable.variablesReference > 0) {
        new QTreeWidgetItem(item);
    }
}

QTreeWidgetItem* DebugPanel::findItemByReference(int reference) const
{
    const std::function<QTreeWidgetItem*(QTreeWidgetItem*)> visit = [&](QTreeWidgetItem* item) -> QTreeWidgetItem* {
        if (item->data(0, kReferenceRole).toInt() == reference) {
            return item;
        }
        for (int i = 0; i < item->childCount(); ++i) {
            if (QTreeWidgetItem* found = visit(item->child(i))) {
                return found;
            }
        }
        return nullptr;
    };

    for (int i = 0; i < m_variables->topLevelItemCount(); ++i) {
        if (QTreeWidgetItem* found = visit(m_variables->topLevelItem(i))) {
            return found;
        }
    }
    return nullptr;
}

void DebugPanel::appendConsole(const QString& text)
{
    m_console->moveCursor(QTextCursor::End);
    m_console->insertPlainText(text);
    m_console->ensureCursorVisible();
}

void DebugPanel::updateControls()
{
    const bool running = m_sessionActive;
    m_stopButton->setEnabled(running);
    m_continueButton->setEnabled(running);
    m_nextButton->setEnabled(running);
    m_stepInButton->setEnabled(running);
    m_stepOutButton->setEnabled(running);
    m_startButton->setEnabled(!running);
}

} // namespace loom
