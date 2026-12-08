// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "terminal/VtScreen.h"

#include <algorithm>

namespace loom {

VtScreen::VtScreen(QObject* parent) : QObject(parent), m_vt(vterm_new(24, 80)), m_selectionBuffer(65536, '\0')
{
    vterm_set_utf8(m_vt, 1);
    m_screen = vterm_obtain_screen(m_vt);
    m_state = vterm_obtain_state(m_vt);

    VTermScreenCallbacks callbacks{};
    callbacks.damage = &VtScreen::onDamage;
    callbacks.movecursor = &VtScreen::onMoveCursor;
    callbacks.settermprop = &VtScreen::onSetTermProp;
    callbacks.bell = &VtScreen::onBell;
    callbacks.resize = &VtScreen::onResize;
    callbacks.sb_pushline = &VtScreen::onPushLine;
    callbacks.sb_popline = &VtScreen::onPopLine;
    callbacks.sb_clear = &VtScreen::onClearScrollback;
    m_callbacks = callbacks;
    vterm_screen_set_callbacks(m_screen, &m_callbacks, this);

    vterm_output_set_callback(m_vt, &VtScreen::onOutput, this);
    vterm_screen_enable_altscreen(m_screen, 1);
    vterm_screen_set_damage_merge(m_screen, VTERM_DAMAGE_SCROLL);

    VTermSelectionCallbacks selection{};
    selection.set = &VtScreen::onSelectionSet;
    selection.query = nullptr;
    m_selectionCallbacks = selection;
    vterm_state_set_selection_callbacks(m_state, &m_selectionCallbacks, this, m_selectionBuffer.data(),
                                        size_t(m_selectionBuffer.size()));

    m_palette.defaultForeground = QColor(QStringLiteral("#d1d3d9"));
    m_palette.defaultBackground = QColor(QStringLiteral("#191a1c"));
    const char* colors[16] = {
        "#000000", "#cd3131", "#0dbc79", "#e5e510", "#2472c8", "#bc3fbc", "#11a8cd", "#e5e5e5",
        "#666666", "#f14c4c", "#23d18b", "#f5f543", "#3b8eea", "#d670d6", "#29b8db", "#ffffff",
    };
    for (int i = 0; i < 16; ++i) {
        m_palette.ansi[i] = QColor(QString::fromLatin1(colors[i]));
    }

    vterm_screen_reset(m_screen, 1);
    setPalette(m_palette);

    VTermPos position{};
    vterm_state_get_cursorpos(m_state, &position);
    m_cursorPosition = QPoint(position.col, position.row);
}

VtScreen::~VtScreen() { vterm_free(m_vt); }

void VtScreen::setPalette(const TerminalPalette& palette)
{
    m_palette = palette;

    VTermColor foreground;
    VTermColor background;
    vterm_color_rgb(&foreground, uint8_t(m_palette.defaultForeground.red()),
                    uint8_t(m_palette.defaultForeground.green()), uint8_t(m_palette.defaultForeground.blue()));
    vterm_color_rgb(&background, uint8_t(m_palette.defaultBackground.red()),
                    uint8_t(m_palette.defaultBackground.green()), uint8_t(m_palette.defaultBackground.blue()));
    vterm_screen_set_default_colors(m_screen, &foreground, &background);

    m_damageRect = QRect(0, 0, m_cols, m_rows);
    emit damaged(m_damageRect);
    m_damageRect = QRect();
}

const TerminalPalette& VtScreen::palette() const { return m_palette; }

void VtScreen::setSize(int rows, int cols)
{
    rows = qBound(1, rows, 1000);
    cols = qBound(1, cols, 2000);
    if (rows == m_rows && cols == m_cols) {
        return;
    }

    m_rows = rows;
    m_cols = cols;
    vterm_set_size(m_vt, rows, cols);
    vterm_screen_flush_damage(m_screen);

    m_damageRect = QRect(0, 0, m_cols, m_rows);
    emit damaged(m_damageRect);
    m_damageRect = QRect();
}

int VtScreen::rows() const { return m_rows; }

int VtScreen::cols() const { return m_cols; }

void VtScreen::feed(const QByteArray& data)
{
    if (data.isEmpty()) {
        return;
    }

    vterm_input_write(m_vt, data.constData(), size_t(data.size()));
    vterm_screen_flush_damage(m_screen);

    if (!m_damageRect.isEmpty()) {
        const QRect rect = m_damageRect;
        m_damageRect = QRect();
        emit damaged(rect);
    }
}

void VtScreen::reset()
{
    vterm_screen_reset(m_screen, 1);
    m_scrollback.clear();
    m_damageRect = QRect(0, 0, m_cols, m_rows);
    emit damaged(m_damageRect);
    m_damageRect = QRect();
}

TerminalCell VtScreen::cellAt(int row, int column) const
{
    if (row < 0 || row >= m_rows || column < 0 || column >= m_cols) {
        return {};
    }

    VTermScreenCell cell{};
    if (!vterm_screen_get_cell(m_screen, VTermPos{row, column}, &cell)) {
        return {};
    }
    return convertCell(cell);
}

QPoint VtScreen::cursorPosition() const { return m_cursorPosition; }

bool VtScreen::cursorVisible() const { return m_cursorVisible; }

int VtScreen::cursorShape() const { return m_cursorShape; }

QString VtScreen::title() const { return m_title; }

bool VtScreen::isAlternateScreen() const { return m_altScreen; }

int VtScreen::mouseMode() const { return m_mouseMode; }

int VtScreen::scrollbackCount() const { return m_scrollback.size(); }

TerminalCell VtScreen::scrollbackCellAt(int line, int column) const
{
    if (line < 0 || line >= m_scrollback.size()) {
        return {};
    }
    const auto& cells = m_scrollback.at(line);
    if (column < 0 || column >= cells.size()) {
        return {};
    }
    return convertCell(cells.at(column));
}

void VtScreen::clearScrollback() { m_scrollback.clear(); }

void VtScreen::sendKey(int key, int modifiers) { vterm_keyboard_key(m_vt, VTermKey(key), VTermModifier(modifiers)); }

void VtScreen::sendText(const QString& text, int modifiers)
{
    const auto codepoints = text.toUcs4();
    for (uint codepoint : codepoints) {
        vterm_keyboard_unichar(m_vt, codepoint, VTermModifier(modifiers));
    }
}

void VtScreen::sendPaste(const QString& text)
{
    vterm_keyboard_start_paste(m_vt);
    const auto codepoints = text.toUcs4();
    for (uint codepoint : codepoints) {
        vterm_keyboard_unichar(m_vt, codepoint, VTERM_MOD_NONE);
    }
    vterm_keyboard_end_paste(m_vt);
}

void VtScreen::sendMouseMove(int row, int column, int modifiers)
{
    vterm_mouse_move(m_vt, row, column, VTermModifier(modifiers));
}

void VtScreen::sendMouseButton(int button, bool pressed, int modifiers)
{
    vterm_mouse_button(m_vt, button, pressed, VTermModifier(modifiers));
}

int VtScreen::onDamage(VTermRect rect, void* user)
{
    auto* self = static_cast<VtScreen*>(user);
    self->m_damageRect = self->m_damageRect.united(
        QRect(rect.start_col, rect.start_row, rect.end_col - rect.start_col, rect.end_row - rect.start_row));
    return 1;
}

int VtScreen::onMoveCursor(VTermPos position, VTermPos oldPosition, int visible, void* user)
{
    auto* self = static_cast<VtScreen*>(user);
    self->m_cursorPosition = QPoint(position.col, position.row);
    self->m_cursorVisible = visible != 0;
    self->m_damageRect = self->m_damageRect.united(QRect(oldPosition.col, oldPosition.row, 1, 1))
                             .united(QRect(position.col, position.row, 1, 1));
    return 1;
}

int VtScreen::onSetTermProp(VTermProp property, VTermValue* value, void* user)
{
    auto* self = static_cast<VtScreen*>(user);

    switch (property) {
    case VTERM_PROP_CURSORVISIBLE:
        self->m_cursorVisible = value->boolean != 0;
        break;
    case VTERM_PROP_CURSORSHAPE:
        self->m_cursorShape = value->number;
        break;
    case VTERM_PROP_ALTSCREEN:
        self->m_altScreen = value->boolean != 0;
        break;
    case VTERM_PROP_MOUSE:
        self->m_mouseMode = value->number;
        break;
    case VTERM_PROP_TITLE: {
        if (value->string.initial) {
            self->m_titleFragment.clear();
        }
        if (value->string.str && value->string.len > 0) {
            self->m_titleFragment.append(QString::fromUtf8(value->string.str, int(value->string.len)));
        }
        if (value->string.final) {
            self->m_title = self->m_titleFragment;
            emit self->titleChanged(self->m_title);
        }
        break;
    }
    default:
        break;
    }

    if (property == VTERM_PROP_CURSORVISIBLE || property == VTERM_PROP_CURSORSHAPE ||
        property == VTERM_PROP_CURSORBLINK) {
        self->m_damageRect =
            self->m_damageRect.united(QRect(self->m_cursorPosition.x(), self->m_cursorPosition.y(), 1, 1));
    } else {
        self->m_damageRect = self->m_damageRect.united(QRect(0, 0, self->m_cols, self->m_rows));
    }
    return 1;
}

int VtScreen::onBell(void* user)
{
    emit static_cast<VtScreen*>(user)->bell();
    return 1;
}

int VtScreen::onResize(int rows, int cols, void* user)
{
    Q_UNUSED(rows);
    Q_UNUSED(cols);
    Q_UNUSED(user);
    return 1;
}

int VtScreen::onPushLine(int cols, const VTermScreenCell* cells, void* user)
{
    auto* self = static_cast<VtScreen*>(user);

    QVector<VTermScreenCell> line;
    line.reserve(cols);
    for (int i = 0; i < cols; ++i) {
        line.append(cells[i]);
    }
    self->m_scrollback.append(std::move(line));
    if (self->m_scrollback.size() > kMaxScrollback) {
        self->m_scrollback.removeFirst();
    }
    return 1;
}

int VtScreen::onPopLine(int cols, VTermScreenCell* cells, void* user)
{
    auto* self = static_cast<VtScreen*>(user);
    if (self->m_scrollback.isEmpty()) {
        return 0;
    }

    const QVector<VTermScreenCell> line = self->m_scrollback.takeLast();
    for (int i = 0; i < cols; ++i) {
        cells[i] = i < line.size() ? line.at(i) : VTermScreenCell{};
    }
    return 1;
}

int VtScreen::onClearScrollback(void* user)
{
    static_cast<VtScreen*>(user)->m_scrollback.clear();
    return 1;
}

void VtScreen::onOutput(const char* data, size_t length, void* user)
{
    emit static_cast<VtScreen*>(user)->outputReady(QByteArray(data, int(length)));
}

int VtScreen::onSelectionSet(VTermSelectionMask mask, VTermStringFragment fragment, void* user)
{
    Q_UNUSED(mask);
    auto* self = static_cast<VtScreen*>(user);

    if (fragment.initial) {
        self->m_clipboardFragment.clear();
    }
    if (fragment.str && fragment.len > 0) {
        self->m_clipboardFragment.append(QString::fromUtf8(fragment.str, int(fragment.len)));
    }
    if (fragment.final) {
        emit self->clipboardRequested(self->m_clipboardFragment);
        self->m_clipboardFragment.clear();
    }
    return 1;
}

TerminalCell VtScreen::convertCell(const VTermScreenCell& cell) const
{
    TerminalCell result;

    char32_t chars[VTERM_MAX_CHARS_PER_CELL];
    int length = 0;
    while (length < VTERM_MAX_CHARS_PER_CELL && cell.chars[length] != 0) {
        chars[length] = char32_t(cell.chars[length]);
        ++length;
    }
    if (length > 0) {
        result.text = QString::fromUcs4(chars, length);
    }

    result.width = cell.width;
    if (result.width > 0 && result.text.isEmpty()) {
        result.text = QStringLiteral(" ");
    }

    QColor foreground = resolveColor(cell.fg, true, cell.attrs.bold != 0);
    QColor background = resolveColor(cell.bg, false, false);
    if (cell.attrs.reverse) {
        std::swap(foreground, background);
    }
    if (cell.attrs.conceal) {
        foreground = background;
    }

    result.foreground = foreground;
    result.background = background;
    result.bold = cell.attrs.bold != 0;
    result.italic = cell.attrs.italic != 0;
    result.underline = cell.attrs.underline != 0;
    result.strike = cell.attrs.strike != 0;
    result.blink = cell.attrs.blink != 0;
    return result;
}

QColor VtScreen::resolveColor(const VTermColor& color, bool foreground, bool bold) const
{
    if (foreground && VTERM_COLOR_IS_DEFAULT_FG(&color)) {
        return m_palette.defaultForeground;
    }
    if (!foreground && VTERM_COLOR_IS_DEFAULT_BG(&color)) {
        return m_palette.defaultBackground;
    }

    if (VTERM_COLOR_IS_INDEXED(&color)) {
        const int index = color.indexed.idx;
        if (index < 16) {
            const bool highBright = foreground && bold && index < 8;
            return m_palette.ansi[highBright ? index + 8 : index];
        }
        return xtermColor(index);
    }

    return QColor(color.rgb.red, color.rgb.green, color.rgb.blue);
}

QColor VtScreen::xtermColor(int index)
{
    if (index < 16) {
        return QColor(Qt::black);
    }
    if (index < 232) {
        const int value = index - 16;
        const auto level = [](int component) { return component == 0 ? 0 : 55 + component * 40; };
        return QColor(level(value / 36), level((value % 36) / 6), level(value % 6));
    }

    const int grey = 8 + (index - 232) * 10;
    return QColor(grey, grey, grey);
}

} // namespace loom
