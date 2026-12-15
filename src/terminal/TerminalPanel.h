// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QWidget>

class QLabel;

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

private:
    TerminalView* m_view = nullptr;
    QLabel* m_titleLabel = nullptr;
    QString m_workingDirectory;
};

} // namespace loom
