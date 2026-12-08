// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "vterm.h"

#include <QByteArray>
#include <QColor>
#include <QObject>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QVector>

namespace loom {

struct TerminalPalette
{
    QColor defaultForeground;
    QColor defaultBackground;
    QColor ansi[16];
};

struct TerminalCell
{
    QString text;
    int width = 1;
    QColor foreground;
    QColor background;
    bool bold = false;
    bool italic = false;
    bool underline = false;
    bool strike = false;
    bool blink = false;
};

class VtScreen : public QObject
{
    Q_OBJECT

public:
    explicit VtScreen(QObject* parent = nullptr);
    ~VtScreen() override;

    void setPalette(const TerminalPalette& palette);
    const TerminalPalette& palette() const;

    void setSize(int rows, int cols);
    int rows() const;
    int cols() const;

    void feed(const QByteArray& data);
    void reset();

    TerminalCell cellAt(int row, int column) const;
    QPoint cursorPosition() const;
    bool cursorVisible() const;
    int cursorShape() const;
    QString title() const;
    bool isAlternateScreen() const;
    int mouseMode() const;

    int scrollbackCount() const;
    TerminalCell scrollbackCellAt(int line, int column) const;
    void clearScrollback();

    void sendKey(int key, int modifiers);
    void sendText(const QString& text, int modifiers = 0);
    void sendPaste(const QString& text);
    void sendMouseMove(int row, int column, int modifiers);
    void sendMouseButton(int button, bool pressed, int modifiers);

signals:
    void damaged(const QRect& rect);
    void titleChanged(const QString& title);
    void bell();
    void outputReady(const QByteArray& data);
    void clipboardRequested(const QString& text);

private:
    static int onDamage(VTermRect rect, void* user);
    static int onMoveCursor(VTermPos position, VTermPos oldPosition, int visible, void* user);
    static int onSetTermProp(VTermProp property, VTermValue* value, void* user);
    static int onBell(void* user);
    static int onResize(int rows, int cols, void* user);
    static int onPushLine(int cols, const VTermScreenCell* cells, void* user);
    static int onPopLine(int cols, VTermScreenCell* cells, void* user);
    static int onClearScrollback(void* user);
    static void onOutput(const char* data, size_t length, void* user);
    static int onSelectionSet(VTermSelectionMask mask, VTermStringFragment fragment, void* user);

    TerminalCell convertCell(const VTermScreenCell& cell) const;
    QColor resolveColor(const VTermColor& color, bool foreground, bool bold) const;
    static QColor xtermColor(int index);

    VTerm* m_vt = nullptr;
    VTermScreen* m_screen = nullptr;
    VTermState* m_state = nullptr;
    VTermScreenCallbacks m_callbacks{};
    VTermSelectionCallbacks m_selectionCallbacks{};
    TerminalPalette m_palette;
    QVector<QVector<VTermScreenCell>> m_scrollback;
    QByteArray m_selectionBuffer;
    QString m_title;
    QString m_titleFragment;
    QString m_clipboardFragment;
    QPoint m_cursorPosition;
    QRect m_damageRect;
    int m_rows = 24;
    int m_cols = 80;
    int m_cursorShape = VTERM_PROP_CURSORSHAPE_BLOCK;
    int m_mouseMode = VTERM_PROP_MOUSE_NONE;
    bool m_cursorVisible = true;
    bool m_altScreen = false;

    static constexpr int kMaxScrollback = 5000;
};

} // namespace loom
