// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "dap/DapClient.h"

#include <QHash>
#include <QSet>
#include <QWidget>

class QLabel;
class QListWidget;
class QPlainTextEdit;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace loom {

class DebugPanel : public QWidget
{
    Q_OBJECT

public:
    explicit DebugPanel(QWidget* parent = nullptr);

    void setProjectRoot(const QString& root);
    void setBreakpoint(const QString& path, int line, bool enabled);
    void startDebugging(const QString& path);
    void stopDebugging();

private:
    void onInitialized();
    void onStopped(int threadId, const QString& reason);
    void onStackReady(const QVector<StackFrame>& frames);
    void onScopesReady(int frameId, const QVector<Variable>& scopes);
    void onVariablesReady(int variablesReference, const QVector<Variable>& variables);
    void addVariableItem(QTreeWidgetItem* parent, const Variable& variable);
    QTreeWidgetItem* findItemByReference(int reference) const;
    void appendConsole(const QString& text);
    void updateControls();

    DapClient* m_client = nullptr;
    QString m_projectRoot;
    QString m_currentFile;
    QString m_pythonInterpreter;
    QHash<QString, QSet<int>> m_breakpoints;

    QListWidget* m_stack = nullptr;
    QTreeWidget* m_variables = nullptr;
    QPlainTextEdit* m_console = nullptr;
    QLabel* m_status = nullptr;

    QToolButton* m_startButton = nullptr;
    QToolButton* m_stopButton = nullptr;
    QToolButton* m_continueButton = nullptr;
    QToolButton* m_nextButton = nullptr;
    QToolButton* m_stepInButton = nullptr;
    QToolButton* m_stepOutButton = nullptr;

    int m_threadId = 0;
    bool m_sessionActive = false;
};

} // namespace loom
