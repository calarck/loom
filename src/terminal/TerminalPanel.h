// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QWidget>

class QLabel;
class QTabWidget;

namespace loom {

class TerminalView;

class TerminalPanel : public QWidget
{
    Q_OBJECT

public:
    explicit TerminalPanel(QWidget* parent = nullptr);
    ~TerminalPanel() override;

    void setWorkingDirectory(const QString& directory);
    void setTerminalFontSize(int pointSize);
    void startShell();
    void stopShell();
    bool hasRunningProcess() const;

    TerminalView* addConsole();
    TerminalView* newConsole();
    TerminalView* currentConsole() const;
    TerminalView* consoleAt(int index) const;
    int consoleCount() const;

private:
    TerminalView* createConsole(bool startShell);
    void applyProjectEnvironment(TerminalView* view);
    void updateTabBarVisibility();
    void updateActiveTitle();
    void closeConsole(int index);

    QTabWidget* m_tabs = nullptr;
    QLabel* m_titleLabel = nullptr;
    QString m_workingDirectory;
    int m_terminalFontSize = 0;
    int m_nextConsoleNumber = 0;
};

} // namespace loom
