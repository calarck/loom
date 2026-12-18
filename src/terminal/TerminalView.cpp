// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "terminal/TerminalView.h"

#include "core/NodeRuntime.h"
#include "settings/Settings.h"
#include "terminal/PtyProcess.h"
#include "workbench/Theme.h"

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QDir>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QProcessEnvironment>
#include <QStringList>
#include <QTemporaryFile>
#include <QTimer>
#include <QWheelEvent>

#include <algorithm>

namespace {

int vtermModifiers(Qt::KeyboardModifiers modifiers)
{
    int result = VTERM_MOD_NONE;
    if (modifiers & Qt::ShiftModifier) {
        result |= VTERM_MOD_SHIFT;
    }
    if (modifiers & Qt::AltModifier) {
        result |= VTERM_MOD_ALT;
    }
    if (modifiers & Qt::ControlModifier) {
        result |= VTERM_MOD_CTRL;
    }
    return result;
}

} // namespace

namespace loom {

TerminalView::TerminalView(QWidget* parent)
    : QWidget(parent), m_screen(new VtScreen(this)), m_baseFont(QFontDatabase::systemFont(QFontDatabase::FixedFont))
{
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setAttribute(Qt::WA_InputMethodEnabled);
    setAccessibleName(tr("Terminal"));

    m_baseFont.setPointSize(11);
    setFont(m_baseFont);

    connect(m_screen, &VtScreen::damaged, this, [this](const QRect& damage) {
        const int count = m_screen->scrollbackCount();
        if (m_scrollOffset > 0) {
            m_scrollOffset += count - m_lastScrollbackCount;
        }
        m_scrollOffset = qBound(0, m_scrollOffset, count);
        m_lastScrollbackCount = count;

        if (m_scrollOffset == 0) {
            const int cellW = cellWidth();
            const int cellH = cellHeight();
            update(QRect(damage.x() * cellW, damage.y() * cellH, damage.width() * cellW, damage.height() * cellH));
        } else {
            update();
        }
    });
    connect(m_screen, &VtScreen::outputReady, this, [this](const QByteArray& data) {
        if (m_pty) {
            m_pty->write(data);
        }
    });
    connect(m_screen, &VtScreen::bell, this, [] { QApplication::beep(); });
    connect(m_screen, &VtScreen::titleChanged, this, &TerminalView::titleChanged);
    connect(m_screen, &VtScreen::clipboardRequested, this,
            [](const QString& text) { QGuiApplication::clipboard()->setText(text); });

    m_cursorTimer = new QTimer(this);
    m_cursorTimer->setInterval(530);
    connect(m_cursorTimer, &QTimer::timeout, this, [this] {
        m_cursorOn = !m_cursorOn;
        if (hasFocus()) {
            update(cursorRect());
        }
    });
    m_cursorTimer->start();

    updatePalette();
}

TerminalView::~TerminalView()
{
    if (m_pty) {
        m_pty->stop();
    }
}

void TerminalView::startShell(const QString& workingDirectory)
{
    m_workingDirectory = workingDirectory;

    if (m_shellRunning) {
        return;
    }

    if (m_pty) {
        m_pty->stop();
        m_pty->deleteLater();
    }
    m_pty = createPty(this);
    connectPty();

    m_screen->reset();
    m_scrollOffset = 0;
    m_lastScrollbackCount = 0;
    updateGridSize();

    QString program;
    QStringList arguments;
#ifdef Q_OS_WIN
    program = qEnvironmentVariable("COMSPEC", QStringLiteral("cmd.exe"));
#else
    program = qEnvironmentVariable("SHELL", QStringLiteral("/bin/bash"));
    arguments.append(QStringLiteral("-l"));
#endif

    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    QStringList pathEntries =
        environment.value(QStringLiteral("PATH")).split(QDir::listSeparator(), Qt::SkipEmptyParts);
    if (!m_environmentRoot.isEmpty()) {
        QStringList environmentPathEntries;
        if (!m_environmentBinDirectory.isEmpty()) {
            environmentPathEntries.append(m_environmentBinDirectory);
        }
#ifdef Q_OS_WIN
        if (m_environmentKind == QStringLiteral("conda")) {
            environmentPathEntries.append(QDir(m_environmentRoot).filePath(QStringLiteral("Scripts")));
            environmentPathEntries.append(QDir(m_environmentRoot).filePath(QStringLiteral("Library/bin")));
        }
#endif
        for (auto it = environmentPathEntries.crbegin(); it != environmentPathEntries.crend(); ++it) {
            pathEntries.prepend(*it);
        }

        // The shell startup files may run `conda init`, which reactivates the
        // base environment by default and replaces the environment Loom
        // selected. Disable that so the injected project environment wins.
        environment.insert(QStringLiteral("CONDA_AUTO_ACTIVATE_BASE"), QStringLiteral("false"));
        for (const QString& key : environment.keys()) {
            if (key.startsWith(QStringLiteral("CONDA_PREFIX_"))) {
                environment.remove(key);
            }
        }
        environment.remove(QStringLiteral("CONDA_PREFIX"));
        environment.remove(QStringLiteral("CONDA_DEFAULT_ENV"));
        environment.remove(QStringLiteral("CONDA_SHLVL"));
        environment.remove(QStringLiteral("CONDA_PROMPT_MODIFIER"));
        environment.remove(QStringLiteral("VIRTUAL_ENV"));
        environment.remove(QStringLiteral("VIRTUAL_ENV_PROMPT"));

        const QString kind = m_environmentKind.toLower();
        if (kind == QStringLiteral("conda")) {
            const QString name =
                m_environmentName.isEmpty() ? QFileInfo(m_environmentRoot).fileName() : m_environmentName;
            environment.insert(QStringLiteral("CONDA_PREFIX"), m_environmentRoot);
            environment.insert(QStringLiteral("CONDA_DEFAULT_ENV"), name);
            environment.insert(QStringLiteral("CONDA_SHLVL"), QStringLiteral("1"));
            environment.insert(QStringLiteral("CONDA_PROMPT_MODIFIER"), QStringLiteral("(%1) ").arg(name));
            environment.remove(QStringLiteral("PYTHONHOME"));
        } else if (kind == QStringLiteral("pyenv")) {
            if (!m_environmentName.isEmpty()) {
                environment.insert(QStringLiteral("PYENV_VERSION"), m_environmentName);
            }
            environment.remove(QStringLiteral("PYTHONHOME"));
        } else {
            environment.insert(QStringLiteral("VIRTUAL_ENV"), m_environmentRoot);
            environment.remove(QStringLiteral("PYTHONHOME"));
        }

        const QString environmentLabel =
            m_environmentName.isEmpty() ? QFileInfo(m_environmentRoot).fileName() : m_environmentName;
        if (!environmentLabel.isEmpty()) {
            environment.insert(QStringLiteral("LOOM_PROMPT_PREFIX"), QStringLiteral("(%1) ").arg(environmentLabel));
            if (QFileInfo(program).fileName().compare(QStringLiteral("bash"), Qt::CaseInsensitive) == 0) {
                if (m_startupScript) {
                    delete m_startupScript;
                    m_startupScript = nullptr;
                }
                m_startupScript = new QTemporaryFile(QDir::tempPath() + QStringLiteral("/loom-bash-XXXXXX"), this);
                if (m_startupScript->open()) {
                    // Replace the login startup files with an equivalent
                    // wrapper that keeps the project environment marker in the
                    // prompt after the user's own startup scripts have run.
                    static const QByteArray script =
                        QByteArrayLiteral("__loom_saved_ps1=\"${PS1-}\"\n"
                                          "PS1=\n"
                                          "if [ -r /etc/profile ]; then . /etc/profile; fi\n"
                                          "if [ -r \"$HOME/.bash_profile\" ]; then . \"$HOME/.bash_profile\"\n"
                                          "elif [ -r \"$HOME/.bash_login\" ]; then . \"$HOME/.bash_login\"\n"
                                          "elif [ -r \"$HOME/.profile\" ]; then . \"$HOME/.profile\"\n"
                                          "fi\n"
                                          "if [ -z \"${PS1-}\" ]; then PS1=\"${__loom_saved_ps1}\"; fi\n"
                                          "unset __loom_saved_ps1\n"
                                          "__loom_prompt() {\n"
                                          "  case \"$PS1\" in\n"
                                          "    \"${LOOM_PROMPT_PREFIX:-}\"*) ;;\n"
                                          "    *) PS1=\"${LOOM_PROMPT_PREFIX:-}${PS1}\" ;;\n"
                                          "  esac\n"
                                          "}\n"
                                          "if [ -n \"${LOOM_PROMPT_PREFIX:-}\" ]; then\n"
                                          "  if [[ \"$(declare -p PROMPT_COMMAND 2>&1)\" =~ \"declare -a\" ]]; then\n"
                                          "    PROMPT_COMMAND+=(__loom_prompt)\n"
                                          "  else\n"
                                          "    PROMPT_COMMAND=\"${PROMPT_COMMAND:+$PROMPT_COMMAND; }__loom_prompt\"\n"
                                          "  fi\n"
                                          "fi\n");
                    m_startupScript->write(script);
                    m_startupScript->flush();
                    m_startupScript->close();
                    arguments.clear();
                    arguments << QStringLiteral("--rcfile") << m_startupScript->fileName() << QStringLiteral("-i");
                } else {
                    delete m_startupScript;
                    m_startupScript = nullptr;
                }
            }
        }
    }

    const QString node =
        projectNodeExecutable(SettingsService::instance().settings(), QFileInfo(workingDirectory).canonicalFilePath());
    if (!node.isEmpty()) {
        pathEntries.prepend(nodeBinDirectory(node));
    }
    if (!pathEntries.isEmpty()) {
        environment.insert(QStringLiteral("PATH"), pathEntries.join(QDir::listSeparator()));
    }

    QString error;
    if (!m_pty->start(program, arguments, workingDirectory, environment, m_rows, m_cols, &error)) {
        m_screen->feed(QStringLiteral("\r\n[failed to start shell: %1]\r\n").arg(error).toUtf8());
        return;
    }

    m_shellRunning = true;
    setFocus();
}

void TerminalView::setActiveEnvironment(const QString& root, const QString& binDirectory, const QString& kind,
                                        const QString& name)
{
    m_environmentRoot = root;
    m_environmentBinDirectory = binDirectory;
    m_environmentKind = kind;
    m_environmentName = name;
}

void TerminalView::setWorkingDirectory(const QString& workingDirectory)
{
    m_workingDirectory = workingDirectory;
    if (m_shellRunning && m_pty) {
        QString escaped = workingDirectory;
        escaped.replace(QLatin1Char('"'), QStringLiteral("\\\""));
        m_pty->write(QStringLiteral("cd \"%1\"\r").arg(escaped).toUtf8());
    }
}

void TerminalView::stopShell()
{
    if (m_pty) {
        m_pty->stop();
    }
    m_shellRunning = false;
}

bool TerminalView::hasRunningProcess() const { return m_shellRunning && m_pty && m_pty->hasForegroundProcess(); }

void TerminalView::setTerminalFontSize(int pointSize)
{
    m_baseFont.setPointSize(qBound(6, pointSize, 32));
    setFont(m_baseFont);
    updateGridSize();
    update();
}

void TerminalView::copySelection()
{
    if (!m_selectedText.isEmpty()) {
        QGuiApplication::clipboard()->setText(m_selectedText);
    }
}

void TerminalView::pasteClipboard()
{
    const QString text = QGuiApplication::clipboard()->text();
    if (!text.isEmpty()) {
        m_screen->sendPaste(text);
    }
}

void TerminalView::clearScreen()
{
    m_screen->reset();
    m_scrollOffset = 0;
    update();
}

QString TerminalView::screenLine(int row) const
{
    if (row < 0 || row >= m_rows) {
        return {};
    }

    QString text;
    int column = 0;
    while (column < m_cols) {
        const TerminalCell cell = displayCell(row, column);
        if (cell.width == 0) {
            ++column;
            continue;
        }
        text.append(cell.text);
        column += qMax(1, cell.width);
    }

    while (text.endsWith(QLatin1Char(' '))) {
        text.chop(1);
    }
    return text;
}

void TerminalView::connectPty()
{
    connect(m_pty, &IPty::dataReceived, this, [this](const QByteArray& data) { m_screen->feed(data); });
    connect(m_pty, &IPty::exited, this, [this](int exitCode) {
        m_shellRunning = false;
        m_screen->feed(QStringLiteral("\r\n[process exited: %1]\r\n").arg(exitCode).toUtf8());
        emit shellExited(exitCode);
    });
}

void TerminalView::updateGridSize()
{
    const int newColumns = qMax(1, width() / cellWidth());
    const int newRows = qMax(1, height() / cellHeight());

    if (newRows == m_rows && newColumns == m_cols) {
        return;
    }

    m_rows = newRows;
    m_cols = newColumns;
    m_screen->setSize(m_rows, m_cols);

    if (m_pty && m_shellRunning) {
        m_pty->resize(m_rows, m_cols);
    }
    update();
}

void TerminalView::updatePalette()
{
    const ThemeTokens tokens = Theme::tokens(Theme::currentVariant());
    const TerminalColors& colors = tokens.terminal;

    TerminalPalette palette;
    palette.defaultForeground = colors.foreground;
    palette.defaultBackground = colors.background;
    for (int i = 0; i < 16; ++i) {
        palette.ansi[i] = colors.ansi(i);
    }

    m_screen->setPalette(palette);
}

int TerminalView::cellWidth() const
{
    return qMax(1, qRound(QFontMetricsF(m_baseFont).horizontalAdvance(QLatin1Char('M'))));
}

int TerminalView::cellHeight() const { return qMax(1, QFontMetrics(m_baseFont).height()); }

QPoint TerminalView::cellAt(const QPoint& pixel) const
{
    return QPoint(qBound(0, pixel.x() / cellWidth(), m_cols - 1), qBound(0, pixel.y() / cellHeight(), m_rows - 1));
}

TerminalCell TerminalView::displayCell(int row, int column) const
{
    if (m_scrollOffset == 0) {
        return m_screen->cellAt(row, column);
    }

    const int top = qMax(0, m_screen->scrollbackCount() - m_scrollOffset);
    const int combined = top + row;
    if (combined < m_screen->scrollbackCount()) {
        return m_screen->scrollbackCellAt(combined, column);
    }

    const int screenRow = combined - m_screen->scrollbackCount();
    if (screenRow >= 0 && screenRow < m_screen->rows()) {
        return m_screen->cellAt(screenRow, column);
    }
    return {};
}

void TerminalView::scrollBy(int lines)
{
    if (m_screen->isAlternateScreen()) {
        const int key = lines > 0 ? VTERM_KEY_UP : VTERM_KEY_DOWN;
        for (int i = 0; i < qAbs(lines); ++i) {
            m_screen->sendKey(key, VTERM_MOD_NONE);
        }
        return;
    }

    m_scrollOffset = qBound(0, m_scrollOffset + lines, m_screen->scrollbackCount());
    update();
}

void TerminalView::paintEvent(QPaintEvent* event)
{
    QPainter painter(this);
    const TerminalPalette& palette = m_screen->palette();
    painter.fillRect(event->rect(), palette.defaultBackground);

    const int cellW = cellWidth();
    const int cellH = cellHeight();
    const int ascent = QFontMetrics(m_baseFont).ascent();

    const QRect clip = event->rect();
    const int firstRow = qMax(0, clip.top() / cellH);
    const int lastRow = qMin(m_rows - 1, clip.bottom() / cellH);
    const int firstColumn = qMax(0, clip.left() / cellW);
    const int lastColumn = qMin(m_cols - 1, clip.right() / cellW);

    for (int row = firstRow; row <= lastRow; ++row) {
        drawRow(painter, row, firstColumn, lastColumn, cellW, cellH, ascent);
    }

    if (m_selectionStart.x() >= 0 && m_selectionEnd.x() >= 0) {
        QColor selection = this->palette().color(QPalette::Highlight);
        selection.setAlpha(90);
        painter.setPen(Qt::NoPen);
        painter.setBrush(selection);

        const QPoint a = m_selectionStart.y() < m_selectionEnd.y() || (m_selectionStart.y() == m_selectionEnd.y() &&
                                                                       m_selectionStart.x() <= m_selectionEnd.x())
                             ? m_selectionStart
                             : m_selectionEnd;
        const QPoint b = a == m_selectionStart ? m_selectionEnd : m_selectionStart;

        for (int row = a.y(); row <= b.y(); ++row) {
            const int from = row == a.y() ? a.x() : 0;
            const int to = row == b.y() ? b.x() : m_cols - 1;
            painter.fillRect(from * cellW, row * cellH, (to - from + 1) * cellW, cellH, selection);
        }
    }

    if (m_scrollOffset == 0 && m_screen->cursorVisible() && hasFocus() && m_cursorOn) {
        QRect area = cursorRect();
        if (m_screen->cursorShape() == VTERM_PROP_CURSORSHAPE_UNDERLINE) {
            area.setTop(area.bottom() - 2);
        } else if (m_screen->cursorShape() == VTERM_PROP_CURSORSHAPE_BAR_LEFT) {
            area.setWidth(2);
        }

        QColor accent = this->palette().color(QPalette::Highlight);
        QColor fill = accent;
        fill.setAlpha(110);
        painter.fillRect(area, fill);
        painter.setPen(accent);
        painter.drawRect(area.adjusted(0, 0, -1, -1));
    }
}

QRect TerminalView::cursorRect() const
{
    const QPoint position = m_screen->cursorPosition();
    return QRect(position.x() * cellWidth(), position.y() * cellHeight(), cellWidth(), cellHeight());
}

void TerminalView::drawRow(QPainter& painter, int row, int firstColumn, int lastColumn, int cellW, int cellH,
                           int ascent)
{
    const QColor defaultBackground = m_screen->palette().defaultBackground;
    const int columns = lastColumn + 1;

    int column = firstColumn;
    while (column < columns) {
        const TerminalCell cell = displayCell(row, column);
        const QColor background = cell.background;
        const int start = column;
        int span = 0;
        while (column < columns) {
            const TerminalCell current = displayCell(row, column);
            if (current.background != background) {
                break;
            }
            const int step = qMax(1, current.width);
            column += step;
            span += step;
        }
        if (background != defaultBackground) {
            painter.fillRect(start * cellW, row * cellH, span * cellW, cellH, background);
        }
    }

    column = firstColumn;
    while (column < columns) {
        const TerminalCell cell = displayCell(row, column);
        if (cell.width == 0) {
            ++column;
            continue;
        }

        if (cell.width >= 2) {
            QFont font = m_baseFont;
            font.setBold(cell.bold);
            font.setItalic(cell.italic);
            painter.setFont(font);
            painter.setPen(cell.foreground);
            painter.drawText(QRectF(column * cellW, row * cellH, 2 * cellW, cellH), Qt::AlignLeft | Qt::AlignVCenter,
                             cell.text);
            column += qMin(2, columns - column);
            continue;
        }

        const QColor foreground = cell.foreground;
        const bool bold = cell.bold;
        const bool italic = cell.italic;
        const bool underline = cell.underline;
        const bool strike = cell.strike;
        const int start = column;
        int cells = 0;
        QString text;

        while (column < columns) {
            const TerminalCell current = displayCell(row, column);
            if (current.width != 1 || current.foreground != foreground || current.bold != bold ||
                current.italic != italic || current.underline != underline || current.strike != strike) {
                break;
            }
            text.append(current.text);
            ++column;
            ++cells;
        }

        if (cells == 0) {
            ++column;
            continue;
        }

        QFont font = m_baseFont;
        font.setBold(bold);
        font.setItalic(italic);
        painter.setFont(font);
        painter.setPen(foreground);

        const int baseline = row * cellH + ascent;
        painter.drawText(QPointF(start * cellW, baseline), text);

        if (underline) {
            painter.drawLine(QPointF(start * cellW, baseline + 1), QPointF((start + cells) * cellW, baseline + 1));
        }
        if (strike) {
            const int y = row * cellH + cellH / 2;
            painter.drawLine(QPointF(start * cellW, y), QPointF((start + cells) * cellW, y));
        }
    }
}

void TerminalView::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    updateGridSize();
}

bool TerminalView::event(QEvent* event)
{
    // Control keys belong to the shell (Ctrl+C interrupts, Ctrl+D ends input,
    // ...). Accepting the shortcut override keeps application-wide shortcuts
    // such as Edit > Copy from swallowing them.
    if (event->type() == QEvent::ShortcutOverride) {
        auto* key = static_cast<QKeyEvent*>(event);
        if (key->modifiers() & Qt::ControlModifier) {
            key->accept();
            return true;
        }
    }
    return QWidget::event(event);
}

void TerminalView::sendInterrupt()
{
    if (m_pty) {
        m_pty->write(QByteArrayLiteral("\x03"));
    }
}

void TerminalView::keyPressEvent(QKeyEvent* event)
{
    const Qt::KeyboardModifiers qtModifiers = event->modifiers();
    const int modifiers = vtermModifiers(qtModifiers);

    if ((qtModifiers & Qt::ControlModifier) && (qtModifiers & Qt::ShiftModifier)) {
        if (event->key() == Qt::Key_C) {
            copySelection();
            return;
        }
        if (event->key() == Qt::Key_V) {
            pasteClipboard();
            return;
        }
    }

    if (event->key() == Qt::Key_Escape && !m_selectedText.isEmpty()) {
        m_selectionStart = QPoint(-1, -1);
        m_selectionEnd = QPoint(-1, -1);
        m_selectedText.clear();
        update();
        return;
    }

    switch (event->key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
        m_screen->sendKey(VTERM_KEY_ENTER, modifiers);
        return;
    case Qt::Key_Backspace:
        m_screen->sendKey(VTERM_KEY_BACKSPACE, modifiers);
        return;
    case Qt::Key_Tab:
        m_screen->sendKey(VTERM_KEY_TAB, modifiers);
        return;
    case Qt::Key_Escape:
        m_screen->sendKey(VTERM_KEY_ESCAPE, modifiers);
        return;
    case Qt::Key_Up:
        m_screen->sendKey(VTERM_KEY_UP, modifiers);
        return;
    case Qt::Key_Down:
        m_screen->sendKey(VTERM_KEY_DOWN, modifiers);
        return;
    case Qt::Key_Left:
        m_screen->sendKey(VTERM_KEY_LEFT, modifiers);
        return;
    case Qt::Key_Right:
        m_screen->sendKey(VTERM_KEY_RIGHT, modifiers);
        return;
    case Qt::Key_Home:
        m_screen->sendKey(VTERM_KEY_HOME, modifiers);
        return;
    case Qt::Key_End:
        m_screen->sendKey(VTERM_KEY_END, modifiers);
        return;
    case Qt::Key_Insert:
        m_screen->sendKey(VTERM_KEY_INS, modifiers);
        return;
    case Qt::Key_Delete:
        m_screen->sendKey(VTERM_KEY_DEL, modifiers);
        return;
    case Qt::Key_PageUp:
        m_screen->sendKey(VTERM_KEY_PAGEUP, modifiers);
        return;
    case Qt::Key_PageDown:
        m_screen->sendKey(VTERM_KEY_PAGEDOWN, modifiers);
        return;
    case Qt::Key_Space:
        if (qtModifiers & Qt::ControlModifier) {
            m_screen->sendText(QStringLiteral(" "), VTERM_MOD_CTRL);
            return;
        }
        break;
    default:
        if (event->key() >= Qt::Key_F1 && event->key() <= Qt::Key_F12) {
            m_screen->sendKey(VTERM_KEY_FUNCTION(event->key() - Qt::Key_F1 + 1), modifiers);
            return;
        }
        break;
    }

    if (!event->text().isEmpty()) {
        int textModifiers = modifiers;
        if ((qtModifiers & Qt::ControlModifier) && event->text().size() == 1 && event->text().at(0).unicode() < 0x20) {
            textModifiers &= ~VTERM_MOD_CTRL;
        }
        m_screen->sendText(event->text(), textModifiers);
        return;
    }

    QWidget::keyPressEvent(event);
}

void TerminalView::inputMethodEvent(QInputMethodEvent* event)
{
    if (!event->commitString().isEmpty()) {
        m_screen->sendText(event->commitString());
    }
    event->accept();
}

QVariant TerminalView::inputMethodQuery(Qt::InputMethodQuery query) const
{
    if (query == Qt::ImCursorRectangle) {
        const QPoint position = m_screen->cursorPosition();
        return QRect(position.x() * cellWidth(), position.y() * cellHeight(), cellWidth(), cellHeight());
    }
    return QWidget::inputMethodQuery(query);
}

void TerminalView::mousePressEvent(QMouseEvent* event)
{
    setFocus();

    if (event->button() == Qt::LeftButton && m_screen->mouseMode() != VTERM_PROP_MOUSE_NONE) {
        sendMouseEvent(event, true);
        return;
    }

    if (event->button() == Qt::LeftButton) {
        m_selectionStart = cellAt(event->position().toPoint());
        m_selectionEnd = m_selectionStart;
        m_selectedText.clear();
        m_selecting = true;
        update();
        return;
    }

    if (event->button() == Qt::MiddleButton) {
        pasteClipboard();
    }
}

void TerminalView::mouseMoveEvent(QMouseEvent* event)
{
    if (m_selecting) {
        m_selectionEnd = cellAt(event->position().toPoint());
        update();
        return;
    }

    if (m_screen->mouseMode() == VTERM_PROP_MOUSE_MOVE) {
        const QPoint cell = cellAt(event->position().toPoint());
        m_screen->sendMouseMove(cell.y(), cell.x(), vtermModifiers(event->modifiers()));
    }
}

void TerminalView::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && m_screen->mouseMode() != VTERM_PROP_MOUSE_NONE) {
        sendMouseEvent(event, false);
        return;
    }

    if (m_selecting) {
        m_selecting = false;
        m_selectedText = selectedText();
        update();
    }
}

void TerminalView::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (m_screen->mouseMode() != VTERM_PROP_MOUSE_NONE) {
        return;
    }

    const QPoint cell = cellAt(event->position().toPoint());
    const QString line = screenLine(cell.y());
    int start = qMin(cell.x(), line.size());
    int end = start;

    const auto isWord = [](QChar character) { return character.isLetterOrNumber() || character == QLatin1Char('_'); };
    while (start > 0 && isWord(line.at(start - 1))) {
        --start;
    }
    while (end < line.size() && isWord(line.at(end))) {
        ++end;
    }

    m_selectionStart = QPoint(start, cell.y());
    m_selectionEnd = QPoint(qMax(start, end - 1), cell.y());
    m_selectedText = selectedText();
    update();
}

void TerminalView::wheelEvent(QWheelEvent* event)
{
    if (m_screen->mouseMode() != VTERM_PROP_MOUSE_NONE) {
        const int button = event->angleDelta().y() > 0 ? 64 : 65;
        const QPoint cell = cellAt(event->position().toPoint());
        const int modifiers = vtermModifiers(event->modifiers());
        m_screen->sendMouseMove(cell.y(), cell.x(), modifiers);
        m_screen->sendMouseButton(button, true, modifiers);
        m_screen->sendMouseButton(button, false, modifiers);
    } else {
        scrollBy(event->angleDelta().y() > 0 ? 3 : -3);
    }
    event->accept();
}

void TerminalView::focusInEvent(QFocusEvent* event)
{
    QWidget::focusInEvent(event);
    m_cursorOn = true;
    update();
}

void TerminalView::focusOutEvent(QFocusEvent* event)
{
    QWidget::focusOutEvent(event);
    update();
}

void TerminalView::contextMenuEvent(QContextMenuEvent* event)
{
    QMenu menu(this);
    QAction* copy = menu.addAction(tr("Copy"));
    copy->setEnabled(!m_selectedText.isEmpty());
    QAction* paste = menu.addAction(tr("Paste"));
    menu.addSeparator();
    QAction* clear = menu.addAction(tr("Clear"));

    QAction* chosen = menu.exec(event->globalPos());
    if (chosen == copy) {
        copySelection();
    } else if (chosen == paste) {
        pasteClipboard();
    } else if (chosen == clear) {
        clearScreen();
    }
}

void TerminalView::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange) {
        updatePalette();
        update();
    }
}

void TerminalView::sendMouseEvent(QMouseEvent* event, bool pressed)
{
    const QPoint cell = cellAt(event->position().toPoint());
    const int modifiers = vtermModifiers(event->modifiers());
    m_screen->sendMouseMove(cell.y(), cell.x(), modifiers);

    int button = -1;
    if (event->button() == Qt::LeftButton) {
        button = 0;
    } else if (event->button() == Qt::MiddleButton) {
        button = 1;
    } else if (event->button() == Qt::RightButton) {
        button = 2;
    }

    if (button >= 0) {
        m_screen->sendMouseButton(button, pressed, modifiers);
    }
}

QString TerminalView::selectedText() const
{
    if (m_selectionStart.x() < 0 || m_selectionEnd.x() < 0) {
        return {};
    }

    QPoint a = m_selectionStart;
    QPoint b = m_selectionEnd;
    if (a.y() > b.y() || (a.y() == b.y() && a.x() > b.x())) {
        std::swap(a, b);
    }

    QStringList lines;
    for (int row = a.y(); row <= b.y() && row < m_rows; ++row) {
        const int from = row == a.y() ? a.x() : 0;
        const int to = row == b.y() ? b.x() : m_cols - 1;
        QString line;
        int column = from;
        while (column <= to) {
            const TerminalCell cell = displayCell(row, column);
            if (cell.width == 0) {
                ++column;
                continue;
            }
            line.append(cell.text);
            column += qMax(1, cell.width);
        }
        while (line.endsWith(QLatin1Char(' '))) {
            line.chop(1);
        }
        lines.append(line);
    }

    return lines.join(QLatin1Char('\n'));
}

} // namespace loom
