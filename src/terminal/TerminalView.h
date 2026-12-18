// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "terminal/VtScreen.h"

#include <QFont>
#include <QPoint>
#include <QString>
#include <QWidget>

class QTimer;
class QTemporaryFile;

namespace loom {

class IPty;

class TerminalView : public QWidget
{
    Q_OBJECT

public:
    explicit TerminalView(QWidget* parent = nullptr);
    ~TerminalView() override;

    void startShell(const QString& workingDirectory);
    /// Prepend a Python (or similar) environment to PATH and export its
    /// activation variables for subsequently started shells.
    void setActiveEnvironment(const QString& root, const QString& binDirectory, const QString& kind,
                              const QString& name = {});
    void setWorkingDirectory(const QString& workingDirectory);
    void stopShell();
    bool hasRunningProcess() const;
    void sendInterrupt();
    void setTerminalFontSize(int pointSize);
    void copySelection();
    void pasteClipboard();
    void clearScreen();
    QString screenLine(int row) const;

signals:
    void titleChanged(const QString& title);
    void shellExited(int exitCode);

protected:
    bool event(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void inputMethodEvent(QInputMethodEvent* event) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void connectPty();
    void updateGridSize();
    void updatePalette();
    int cellWidth() const;
    int cellHeight() const;
    QPoint cellAt(const QPoint& pixel) const;
    TerminalCell displayCell(int row, int column) const;
    void scrollBy(int lines);
    void sendKeyEvent(QKeyEvent* event);
    void sendMouseEvent(QMouseEvent* event, bool pressed);
    void drawRow(QPainter& painter, int row, int firstColumn, int lastColumn, int cellW, int cellH, int ascent);
    QRect cursorRect() const;
    QString selectedText() const;

    VtScreen* m_screen = nullptr;
    IPty* m_pty = nullptr;
    QTimer* m_cursorTimer = nullptr;
    QTemporaryFile* m_startupScript = nullptr;
    QFont m_baseFont;
    QString m_workingDirectory;
    QString m_environmentRoot;
    QString m_environmentBinDirectory;
    QString m_environmentKind;
    QString m_environmentName;
    QString m_selectedText;
    QPoint m_selectionStart{-1, -1};
    QPoint m_selectionEnd{-1, -1};
    int m_rows = 24;
    int m_cols = 80;
    int m_scrollOffset = 0;
    int m_lastScrollbackCount = 0;
    bool m_shellRunning = false;
    bool m_selecting = false;
    bool m_cursorOn = true;
};

} // namespace loom
