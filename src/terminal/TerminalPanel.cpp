// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "terminal/TerminalPanel.h"

#include <QFontDatabase>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextCursor>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

QColor color256(int value)
{
    static const QColor basic[] = {
        QColor(QStringLiteral("#000000")), QColor(QStringLiteral("#cd3131")), QColor(QStringLiteral("#0dbc79")),
        QColor(QStringLiteral("#e5e510")), QColor(QStringLiteral("#2472c8")), QColor(QStringLiteral("#bc3fbc")),
        QColor(QStringLiteral("#11a8cd")), QColor(QStringLiteral("#e5e5e5")),
    };
    static const QColor bright[] = {
        QColor(QStringLiteral("#666666")), QColor(QStringLiteral("#f14c4c")), QColor(QStringLiteral("#23d18b")),
        QColor(QStringLiteral("#f5f543")), QColor(QStringLiteral("#3b8eea")), QColor(QStringLiteral("#d670d6")),
        QColor(QStringLiteral("#29b8db")), QColor(QStringLiteral("#ffffff")),
    };

    if (value < 8) {
        return basic[value];
    }
    if (value < 16) {
        return bright[value - 8];
    }
    if (value < 232) {
        const int index = value - 16;
        const auto level = [](int component) { return component == 0 ? 0 : 55 + component * 40; };
        return QColor(level(index / 36), level((index % 36) / 6), level(index % 6));
    }

    const int grey = 8 + (value - 232) * 10;
    return QColor(grey, grey, grey);
}

} // namespace

namespace loom {

TerminalPanel::TerminalPanel(QWidget* parent) : QWidget(parent), m_process(new QProcess(this))
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    m_output = new QPlainTextEdit(this);
    m_output->setReadOnly(true);
    m_output->setMaximumBlockCount(5000);
    m_output->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_output->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    layout->addWidget(m_output, 1);

    auto* inputRow = new QHBoxLayout;
    inputRow->setContentsMargins(0, 0, 0, 0);
    inputRow->setSpacing(4);

    m_input = new QLineEdit(this);
    m_input->setPlaceholderText(tr("Command"));
    m_input->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_input->installEventFilter(this);
    inputRow->addWidget(m_input, 1);

    auto* interruptButton = new QToolButton(this);
    interruptButton->setText(tr("Interrupt"));
    inputRow->addWidget(interruptButton);

    auto* restartButton = new QToolButton(this);
    restartButton->setText(tr("Restart"));
    inputRow->addWidget(restartButton);

    layout->addLayout(inputRow);

    connect(m_process, &QProcess::readyReadStandardOutput, this, &TerminalPanel::readOutput);
    connect(m_process, &QProcess::readyReadStandardError, this, &TerminalPanel::readOutput);
    connect(m_process, &QProcess::finished, this, [this](int, QProcess::ExitStatus) { processFinished(); });
    connect(m_input, &QLineEdit::returnPressed, this, &TerminalPanel::sendCommand);
    connect(interruptButton, &QToolButton::clicked, this, &TerminalPanel::interrupt);
    connect(restartButton, &QToolButton::clicked, this, [this] {
        if (m_process->state() == QProcess::NotRunning) {
            startShell();
        }
    });

    m_format.setForeground(palette().color(QPalette::Text));
}

TerminalPanel::~TerminalPanel()
{
    if (m_process->state() != QProcess::NotRunning) {
        m_process->write("exit\n");
        m_process->closeWriteChannel();
        if (!m_process->waitForFinished(1000)) {
            m_process->terminate();
            if (!m_process->waitForFinished(500)) {
                m_process->kill();
                m_process->waitForFinished(500);
            }
        }
    }
}

void TerminalPanel::setWorkingDirectory(const QString& directory)
{
    m_workingDirectory = directory;
    if (m_process->state() == QProcess::Running && !directory.isEmpty()) {
        m_process->write(QStringLiteral("cd \"%1\"\n").arg(directory).toUtf8());
    }
}

void TerminalPanel::startShell()
{
    if (m_process->state() != QProcess::NotRunning) {
        return;
    }

    m_output->clear();
    m_format = QTextCharFormat();
    m_format.setForeground(palette().color(QPalette::Text));

    const QString shell = qEnvironmentVariable("SHELL", QStringLiteral("/bin/bash"));

#ifdef Q_OS_WIN
    m_process->setProgram(QStringLiteral("cmd.exe"));
    m_process->setArguments({});
#else
    const QString script = QStandardPaths::findExecutable(QStringLiteral("script"));
    if (!script.isEmpty()) {
        m_process->setProgram(script);
#ifdef Q_OS_MACOS
        m_process->setArguments({QStringLiteral("-q"), QStringLiteral("/dev/null"), shell, QStringLiteral("-i")});
#else
        m_process->setArguments({QStringLiteral("-qfc"), shell + QStringLiteral(" -i"), QStringLiteral("/dev/null")});
#endif
    } else {
        m_process->setProgram(shell);
        m_process->setArguments({QStringLiteral("-i")});
    }
#endif

    m_process->setProcessChannelMode(QProcess::MergedChannels);
    if (!m_workingDirectory.isEmpty()) {
        m_process->setWorkingDirectory(m_workingDirectory);
    }
    m_process->start();
    m_input->setEnabled(true);
    m_input->setFocus();
}

void TerminalPanel::stopShell()
{
    if (m_process->state() == QProcess::NotRunning) {
        return;
    }
    m_process->terminate();
    if (!m_process->waitForFinished(500)) {
        m_process->kill();
    }
}

bool TerminalPanel::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_input && event->type() == QEvent::KeyPress) {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Up) {
            if (!m_history.isEmpty()) {
                m_historyIndex = qMax(0, m_historyIndex - 1);
                m_input->setText(m_history.at(m_historyIndex));
            }
            return true;
        }
        if (keyEvent->key() == Qt::Key_Down) {
            if (m_historyIndex < m_history.size() - 1) {
                ++m_historyIndex;
                m_input->setText(m_history.at(m_historyIndex));
            } else {
                m_historyIndex = m_history.size();
                m_input->clear();
            }
            return true;
        }
        if (keyEvent->key() == Qt::Key_C && (keyEvent->modifiers() & Qt::ControlModifier) &&
            !m_input->hasSelectedText()) {
            interrupt();
            return true;
        }
    }

    return QWidget::eventFilter(watched, event);
}

void TerminalPanel::readOutput()
{
    const QByteArray data = m_process->readAllStandardOutput();
    if (data.isEmpty()) {
        return;
    }

    const QString text = m_decoder.decode(data);
    if (!text.isEmpty()) {
        appendAnsi(text);
    }
}

void TerminalPanel::processFinished()
{
    appendAnsi(tr("\n[process exited]\n"));
    m_input->setEnabled(false);
}

void TerminalPanel::sendCommand()
{
    const QString command = m_input->text();
    if (command.isEmpty()) {
        return;
    }

    m_history.append(command);
    m_historyIndex = m_history.size();

    appendAnsi(QStringLiteral("$ %1\n").arg(command));
    m_process->write((command + QLatin1Char('\n')).toUtf8());
    m_input->clear();
}

void TerminalPanel::interrupt()
{
    if (m_process->state() == QProcess::Running) {
        m_process->write(QByteArray(1, '\x03'));
        appendAnsi(QStringLiteral("^C\n"));
    }
}

void TerminalPanel::appendAnsi(const QString& text)
{
    QTextCursor cursor(m_output->document());
    cursor.movePosition(QTextCursor::End);

    QString run;
    const auto flush = [&] {
        if (run.isEmpty()) {
            return;
        }
        cursor.insertText(run, m_format);
        run.clear();
    };

    for (int i = 0; i < text.size(); ++i) {
        const QChar character = text.at(i);

        if (character == QChar(0x1b)) {
            flush();
            if (i + 1 >= text.size()) {
                break;
            }

            const QChar kind = text.at(++i);
            if (kind == QLatin1Char('[')) {
                QString parameters;
                QChar final;
                for (++i; i < text.size(); ++i) {
                    const QChar current = text.at(i);
                    if (current.unicode() >= 0x40 && current.unicode() <= 0x7e) {
                        final = current;
                        break;
                    }
                    parameters.append(current);
                }

                if (final == QLatin1Char('m')) {
                    applySgr(parameters);
                } else if (final == QLatin1Char('K')) {
                    QTextCursor erase = cursor;
                    erase.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
                    erase.removeSelectedText();
                }
                continue;
            }

            if (kind == QLatin1Char(']')) {
                while (i + 1 < text.size() && text.at(i) != QChar(0x07)) {
                    ++i;
                }
                continue;
            }

            continue;
        }

        if (character == QLatin1Char('\r')) {
            if (i + 1 < text.size() && text.at(i + 1) == QLatin1Char('\n')) {
                continue;
            }
            flush();
            cursor.insertBlock();
            continue;
        }

        if (character == QLatin1Char('\b')) {
            flush();
            if (!cursor.atBlockStart()) {
                cursor.deletePreviousChar();
            }
            continue;
        }

        if (character == QLatin1Char('\n')) {
            flush();
            cursor.insertBlock();
            continue;
        }

        run.append(character);
    }

    flush();
    m_output->setTextCursor(cursor);
    m_output->ensureCursorVisible();
}

void TerminalPanel::applySgr(const QString& parameters)
{
    const QStringList parts = parameters.isEmpty() ? QStringList{QStringLiteral("0")}
                                                   : parameters.split(QLatin1Char(';'), Qt::KeepEmptyParts);

    for (int i = 0; i < parts.size(); ++i) {
        const int code = parts.at(i).isEmpty() ? 0 : parts.at(i).toInt();

        if (code == 0) {
            m_format = QTextCharFormat();
            m_format.setForeground(palette().color(QPalette::Text));
        } else if (code == 1) {
            m_format.setFontWeight(QFont::Bold);
        } else if (code == 22) {
            m_format.setFontWeight(QFont::Normal);
        } else if (code >= 30 && code <= 37) {
            m_format.setForeground(color256(code - 30));
        } else if (code == 39) {
            m_format.setForeground(palette().color(QPalette::Text));
        } else if (code >= 90 && code <= 97) {
            m_format.setForeground(color256(code - 90 + 8));
        } else if (code == 38 && i + 1 < parts.size()) {
            if (parts.at(i + 1) == QStringLiteral("5") && i + 2 < parts.size()) {
                m_format.setForeground(color256(parts.at(i + 2).toInt()));
                i += 2;
            } else if (parts.at(i + 1) == QStringLiteral("2") && i + 4 < parts.size()) {
                m_format.setForeground(
                    QColor(parts.at(i + 2).toInt(), parts.at(i + 3).toInt(), parts.at(i + 4).toInt()));
                i += 4;
            }
        }
    }
}

} // namespace loom
