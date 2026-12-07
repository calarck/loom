// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QProcess>
#include <QStringDecoder>
#include <QTextCharFormat>
#include <QWidget>

class QLineEdit;
class QPlainTextEdit;

namespace loom {

class TerminalPanel : public QWidget
{
    Q_OBJECT

public:
    explicit TerminalPanel(QWidget* parent = nullptr);
    ~TerminalPanel() override;

    void setWorkingDirectory(const QString& directory);
    void startShell();
    void stopShell();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void readOutput();
    void processFinished();
    void sendCommand();
    void interrupt();
    void appendAnsi(const QString& text);
    void applySgr(const QString& parameters);

    QProcess* m_process = nullptr;
    QPlainTextEdit* m_output = nullptr;
    QLineEdit* m_input = nullptr;
    QString m_workingDirectory;
    QStringList m_history;
    int m_historyIndex = 0;
    QTextCharFormat m_format;
    QStringDecoder m_decoder{QStringDecoder::Utf8};
};

} // namespace loom
