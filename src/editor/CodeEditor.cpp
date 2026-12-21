// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "editor/CodeEditor.h"

#include "core/LargeFileBuffer.h"
#include "editor/FindReplaceBar.h"
#include "editor/SyntaxLanguage.h"
#include "editor/TreeSitterHighlighter.h"
#include "workbench/Theme.h"

#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QFrame>
#include <QKeyEvent>
#include <QListWidget>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPolygonF>
#include <QResizeEvent>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTextBlock>
#include <QTextBrowser>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace {

class LineNumberArea : public QWidget
{
public:
    explicit LineNumberArea(loom::CodeEditor* editor) : QWidget(editor), m_editor(editor) {}

    QSize sizeHint() const override { return QSize(m_editor->lineNumberAreaWidth(), 0); }

protected:
    void paintEvent(QPaintEvent* event) override { m_editor->lineNumberAreaPaintEvent(event); }

    void mousePressEvent(QMouseEvent* event) override
    {
        const int line = m_editor->blockNumberAt(int(event->position().y()));
        if (line >= 0) {
            m_editor->toggleFoldAt(line);
        }
        QWidget::mousePressEvent(event);
    }

private:
    loom::CodeEditor* m_editor;
};

} // namespace

namespace loom {

CodeEditor::CodeEditor(QWidget* parent) : QPlainTextEdit(parent), m_lineNumberArea(new LineNumberArea(this))
{
    QFont codeFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    codeFont.setPointSize(11);
    setFont(codeFont);

    setTabStopDistance(QFontMetricsF(codeFont).horizontalAdvance(QLatin1Char(' ')) * 4);
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setFrameShape(QFrame::NoFrame);
    setPlaceholderText(tr("Open a file or start typing..."));
    setAccessibleName(tr("Code editor"));

    connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEditor::updateLineNumberAreaWidth);
    connect(this, &QPlainTextEdit::updateRequest, this, &CodeEditor::updateLineNumberArea);
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, &CodeEditor::highlightCurrentLine);

    updateLineNumberAreaWidth(0);
    highlightCurrentLine();

    m_highlighter = new TreeSitterHighlighter(document());

    m_findBar = new FindReplaceBar(this);
    m_findBar->hide();

    connect(this, &QPlainTextEdit::textChanged, this, &CodeEditor::hideCompletion);
    connect(this, &QPlainTextEdit::textChanged, this, &CodeEditor::hideHover);

    m_foldTimer = new QTimer(this);
    m_foldTimer->setSingleShot(true);
    m_foldTimer->setInterval(250);
    connect(m_foldTimer, &QTimer::timeout, this, &CodeEditor::updateFoldRanges);
    connect(this, &QPlainTextEdit::textChanged, this, &CodeEditor::scheduleFoldUpdate);
    updateFoldRanges();
}

CodeEditor::~CodeEditor() = default;

bool CodeEditor::loadVirtualFile(const QString& path, QString* errorMessage)
{
    auto buffer = std::make_unique<LargeFileBuffer>();
    if (!buffer->open(path, errorMessage)) {
        return false;
    }

    m_virtualBuffer = std::move(buffer);
    m_virtualPageLines.clear();
    m_virtualFirstPage = -1;
    m_virtualLastPage = -1;

    const int lineSpacing = qMax(1, fontMetrics().lineSpacing());
    const int viewportHeight = viewport() ? qMax(1, viewport()->height()) : 600;
    const int linesPerScreen = qMax(20, viewportHeight / lineSpacing);
    m_virtualPageLineCount = qMax(80, linesPerScreen * 2);

    setLargeFileMode(true);
    clear();
    appendNextVirtualPage();
    verticalScrollBar()->setValue(0);
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, &CodeEditor::onVirtualScroll, Qt::UniqueConnection);
    document()->setModified(false);
    return true;
}

bool CodeEditor::isVirtualFile() const { return m_virtualBuffer && m_virtualBuffer->isOpen(); }

QString CodeEditor::virtualLineEnding() const
{
    return m_virtualBuffer ? m_virtualBuffer->lineEnding() : QStringLiteral("LF");
}

QPair<int, int> CodeEditor::loadedPageRange() const { return {m_virtualFirstPage, m_virtualLastPage}; }

int CodeEditor::virtualPageLineCount() const { return m_virtualPageLineCount; }

void CodeEditor::appendNextVirtualPage()
{
    if (!m_virtualBuffer || m_virtualPageLineCount <= 0) {
        return;
    }

    const int next = m_virtualLastPage + 1;
    if (next >= m_virtualBuffer->pageCount(m_virtualPageLineCount)) {
        return;
    }

    const QStringList lines = m_virtualBuffer->readLines(next * m_virtualPageLineCount, m_virtualPageLineCount);
    if (lines.isEmpty()) {
        return;
    }

    QTextCursor cursor(document());
    cursor.movePosition(QTextCursor::End);
    if (!document()->isEmpty()) {
        cursor.insertText(QStringLiteral("\n"));
    }
    cursor.insertText(lines.join(QLatin1Char('\n')));

    m_virtualPageLines.insert(next, lines.size());
    if (m_virtualFirstPage < 0) {
        m_virtualFirstPage = next;
    }
    m_virtualLastPage = next;

    while (m_virtualLastPage - m_virtualFirstPage + 1 > 3) {
        const int count = m_virtualPageLines.value(m_virtualFirstPage);
        const int oldValue = verticalScrollBar()->value();
        {
            const QSignalBlocker blocker(verticalScrollBar());
            QTextCursor remove(document());
            remove.movePosition(QTextCursor::Start);
            remove.movePosition(QTextCursor::NextBlock, QTextCursor::KeepAnchor, count);
            remove.removeSelectedText();
            verticalScrollBar()->setValue(qMax(0, oldValue - count));
        }
        m_virtualPageLines.remove(m_virtualFirstPage);
        ++m_virtualFirstPage;
    }

    document()->setModified(false);
}

void CodeEditor::prependPreviousVirtualPage()
{
    if (!m_virtualBuffer || m_virtualPageLineCount <= 0 || m_virtualFirstPage <= 0) {
        return;
    }

    const int previous = m_virtualFirstPage - 1;
    const QStringList lines = m_virtualBuffer->readLines(previous * m_virtualPageLineCount, m_virtualPageLineCount);
    if (lines.isEmpty()) {
        return;
    }

    const int oldValue = verticalScrollBar()->value();
    QTextCursor cursor(document());
    cursor.movePosition(QTextCursor::Start);
    cursor.insertText(lines.join(QLatin1Char('\n')) + QLatin1Char('\n'));

    m_virtualPageLines.insert(previous, lines.size());
    m_virtualFirstPage = previous;

    while (m_virtualLastPage - m_virtualFirstPage + 1 > 3) {
        const int count = m_virtualPageLines.value(m_virtualLastPage);
        const int startBlock = document()->blockCount() - count;
        int position = document()->findBlockByNumber(startBlock).position();
        if (position > 0) {
            --position;
        }
        {
            const QSignalBlocker blocker(verticalScrollBar());
            QTextCursor remove(document());
            remove.setPosition(position);
            remove.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
            remove.removeSelectedText();
        }
        m_virtualPageLines.remove(m_virtualLastPage);
        --m_virtualLastPage;
    }

    {
        const QSignalBlocker blocker(verticalScrollBar());
        verticalScrollBar()->setValue(qMin(verticalScrollBar()->maximum(), oldValue + lines.size()));
    }

    document()->setModified(false);
}

void CodeEditor::onVirtualScroll(int)
{
    if (!m_virtualBuffer || m_virtualAdjustingScroll) {
        return;
    }

    const int maximum = verticalScrollBar()->maximum();
    if (maximum <= 0) {
        return;
    }

    const int value = verticalScrollBar()->value();
    if (value >= maximum * 3 / 4) {
        appendNextVirtualPage();
    } else if (value <= maximum / 4) {
        prependPreviousVirtualPage();
    }
}

void CodeEditor::setLanguageForPath(const QString& path)
{
    if (m_highlighter) {
        m_highlighter->setLanguage(SyntaxRegistry::instance().languageForPath(path));
    }
}

void CodeEditor::refreshSyntaxTheme()
{
    if (m_highlighter) {
        m_highlighter->refreshTheme();
    }
    if (m_lineNumberArea) {
        m_lineNumberArea->update();
    }
}

void CodeEditor::setEditorFont(const QString& family, int pointSize)
{
    QFont codeFont = font();
    if (!family.isEmpty()) {
        codeFont.setFamily(family);
    }
    if (pointSize > 0) {
        codeFont.setPointSize(pointSize);
    }
    setFont(codeFont);
    setTabSize(m_tabSize);
    updateLineNumberAreaWidth(0);
    if (m_lineNumberArea) {
        m_lineNumberArea->update();
    }
}

void CodeEditor::setTabSize(int spaces)
{
    m_tabSize = qBound(1, spaces, 16);
    setTabStopDistance(QFontMetricsF(font()).horizontalAdvance(QLatin1Char(' ')) * m_tabSize);
}

void CodeEditor::showFindBar()
{
    if (!m_findBar) {
        return;
    }
    m_findBar->showFind();
    positionFindBar();
}

void CodeEditor::showReplaceBar()
{
    if (!m_findBar) {
        return;
    }
    m_findBar->showReplace();
    positionFindBar();
}

void CodeEditor::positionFindBar()
{
    if (!m_findBar || !m_findBar->isVisible()) {
        return;
    }

    const int available = width() - lineNumberAreaWidth() - 40;
    const int barWidth = qBound(320, available, 560);
    m_findBar->resize(barWidth, m_findBar->sizeHint().height());
    m_findBar->move(qMax(lineNumberAreaWidth() + 12, width() - barWidth - 20), 8);
    m_findBar->raise();
}

int CodeEditor::lineNumberAreaWidth() const
{
    int digits = 1;
    int max = qMax(1, blockCount());
    while (max >= 10) {
        max /= 10;
        ++digits;
    }

    return 21 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
}

void CodeEditor::lineNumberAreaPaintEvent(QPaintEvent* event)
{
    QPainter painter(m_lineNumberArea);
    painter.fillRect(event->rect(), palette().color(QPalette::Mid));

    constexpr int kVcsStripLeft = 1;
    constexpr int kVcsStripWidth = 3;
    constexpr int kIconLeft = 7;
    constexpr int kIconWidth = 9;
    constexpr int kNumberLeft = 17;
    constexpr int kRightMargin = 4;
    const bool showGitMarkers = !m_virtualBuffer && !m_gitLineKinds.isEmpty();
    QColor addedColor;
    QColor modifiedColor;
    QColor deletedColor;
    if (showGitMarkers) {
        const ThemeTokens tokens = Theme::tokens(Theme::currentVariant());
        addedColor = tokens.diffGutterAdded;
        modifiedColor = tokens.diffGutterModified;
        deletedColor = tokens.diffGutterDeleted;
    }
    const auto paintDeletedMarker = [&painter, &deletedColor](qreal middle) {
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(Qt::NoPen);
        painter.setBrush(deletedColor);
        const QPolygonF triangle{QPointF(1.0, middle - 4.0), QPointF(6.0, middle), QPointF(1.0, middle + 4.0)};
        painter.drawPolygon(triangle);
        painter.restore();
    };

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            const int blockHeight = qMax(1, bottom - top);
            if (showGitMarkers) {
                const auto marker = m_gitLineKinds.constFind(blockNumber);
                if (marker != m_gitLineKinds.cend()) {
                    if (*marker == LineChangeKind::Added) {
                        painter.fillRect(QRect(kVcsStripLeft, top, kVcsStripWidth, blockHeight), addedColor);
                    } else if (*marker == LineChangeKind::Modified) {
                        painter.fillRect(QRect(kVcsStripLeft, top, kVcsStripWidth, blockHeight), modifiedColor);
                    } else if (*marker == LineChangeKind::Deleted) {
                        paintDeletedMarker(top + blockHeight / 2.0);
                    }
                }
            }

            const int lineOffset = m_virtualBuffer ? m_virtualFirstPage * m_virtualPageLineCount : 0;
            const QString number = QString::number(blockNumber + lineOffset + 1);
            painter.setPen(palette().color(QPalette::PlaceholderText));
            painter.drawText(kNumberLeft, top, m_lineNumberArea->width() - kNumberLeft - kRightMargin,
                             fontMetrics().height(), Qt::AlignRight, number);

            if (m_breakpoints.contains(blockNumber + 1)) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor(QStringLiteral("#e51400")));
                painter.drawEllipse(QPointF(kIconLeft + kIconWidth / 2.0, top + fontMetrics().height() / 2.0), 3.5,
                                    3.5);
            }

            bool foldable = false;
            for (const auto& range : m_foldRanges) {
                if (range.first == blockNumber) {
                    foldable = true;
                    break;
                }
            }
            if (foldable) {
                painter.setPen(palette().color(QPalette::Text));
                painter.setBrush(Qt::NoBrush);
                painter.drawText(kIconLeft, top, kIconWidth, fontMetrics().height(), Qt::AlignLeft,
                                 m_collapsedFolds.contains(blockNumber) ? QStringLiteral("+") : QStringLiteral("-"));
            }
        }

        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNumber;
    }

    if (showGitMarkers && !block.isValid() && top <= event->rect().bottom()) {
        const auto marker = m_gitLineKinds.constFind(blockCount());
        if (marker != m_gitLineKinds.cend() && *marker == LineChangeKind::Deleted) {
            paintDeletedMarker(top + fontMetrics().height() / 2.0);
        }
    }
}

void CodeEditor::resizeEvent(QResizeEvent* event)
{
    QPlainTextEdit::resizeEvent(event);

    const QRect area = contentsRect();
    m_lineNumberArea->setGeometry(QRect(area.left(), area.top(), lineNumberAreaWidth(), area.height()));
    positionFindBar();
    positionCompletionPopup();
}

void CodeEditor::updateLineNumberAreaWidth(int newBlockCount)
{
    Q_UNUSED(newBlockCount);
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

void CodeEditor::updateLineNumberArea(const QRect& rect, int dy)
{
    if (dy != 0) {
        m_lineNumberArea->scroll(0, dy);
    } else {
        m_lineNumberArea->update(0, rect.y(), m_lineNumberArea->width(), rect.height());
    }

    if (rect.contains(viewport()->rect())) {
        updateLineNumberAreaWidth(0);
    }
}

void CodeEditor::highlightCurrentLine() { updateExtraSelections(); }

void CodeEditor::setDiagnostics(const QVector<Diagnostic>& diagnostics)
{
    m_diagnostics = diagnostics;
    updateExtraSelections();
}

void CodeEditor::setGitLineChanges(const QVector<LineChange>& changes)
{
    if (m_gitLineChanges == changes) {
        return;
    }

    m_gitLineChanges = changes;
    m_gitLineKinds.clear();
    for (const LineChange& change : changes) {
        m_gitLineKinds.insert(change.line, change.kind);
    }
    if (m_lineNumberArea) {
        m_lineNumberArea->update();
    }
}

QVector<LineChange> CodeEditor::gitLineChanges() const { return m_gitLineChanges; }

void CodeEditor::setLargeFileMode(bool enabled)
{
    m_largeFileMode = enabled;
    setReadOnly(enabled);
    document()->setUndoRedoEnabled(!enabled);
    if (enabled && m_highlighter) {
        m_highlighter->setLanguage(nullptr);
    }
}

bool CodeEditor::isLargeFileMode() const { return m_largeFileMode; }

void CodeEditor::updateExtraSelections()
{
    QList<QTextEdit::ExtraSelection> selections;

    if (!isReadOnly()) {
        QTextEdit::ExtraSelection currentLine;
        currentLine.format.setBackground(palette().color(QPalette::AlternateBase));
        currentLine.format.setProperty(QTextFormat::FullWidthSelection, true);
        currentLine.cursor = textCursor();
        currentLine.cursor.clearSelection();
        selections.append(currentLine);
    }

    const auto severityColor = [](DiagnosticSeverity severity) {
        switch (severity) {
        case DiagnosticSeverity::Error:
            return QColor(QStringLiteral("#f14c4c"));
        case DiagnosticSeverity::Warning:
            return QColor(QStringLiteral("#cca700"));
        case DiagnosticSeverity::Information:
            return QColor(QStringLiteral("#3794ff"));
        case DiagnosticSeverity::Hint:
            return QColor(QStringLiteral("#8c8f95"));
        }
        return QColor(QStringLiteral("#f14c4c"));
    };

    int count = 0;
    for (const Diagnostic& diagnostic : m_diagnostics) {
        if (++count > 500) {
            break;
        }

        const QTextBlock startBlock = document()->findBlockByNumber(qMax(0, diagnostic.startLine));
        const QTextBlock endBlock = document()->findBlockByNumber(qMax(diagnostic.startLine, diagnostic.endLine));
        if (!startBlock.isValid()) {
            continue;
        }

        const int start = startBlock.position() + qMin(diagnostic.startColumn, qMax(0, startBlock.length() - 1));
        int end = start + 1;
        if (endBlock.isValid()) {
            end = endBlock.position() + qMin(diagnostic.endColumn, qMax(0, endBlock.length() - 1));
        }
        end = qBound(start + 1, end, document()->characterCount() - 1);

        QTextCursor cursor(document());
        cursor.setPosition(start);
        cursor.setPosition(end, QTextCursor::KeepAnchor);

        QTextEdit::ExtraSelection selection;
        selection.cursor = cursor;
        selection.format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
        selection.format.setUnderlineColor(severityColor(diagnostic.severity));
        selections.append(selection);
    }

    for (int position : m_extraCursors) {
        QTextCursor cursor(document());
        cursor.setPosition(qBound(0, position, document()->characterCount() - 1));
        cursor.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);

        QTextEdit::ExtraSelection selection;
        selection.cursor = cursor;
        selection.format.setBackground(palette().color(QPalette::Highlight));
        selection.format.setForeground(palette().color(QPalette::HighlightedText));
        selections.append(selection);
    }

    setExtraSelections(selections);
}

void CodeEditor::applyTextEdits(const QVector<TextEdit>& edits)
{
    QVector<TextEdit> sorted = edits;
    std::sort(sorted.begin(), sorted.end(), [](const TextEdit& left, const TextEdit& right) {
        if (left.startLine != right.startLine) {
            return left.startLine > right.startLine;
        }
        return left.startColumn > right.startColumn;
    });

    QTextCursor group(document());
    group.beginEditBlock();

    QTextCursor firstEdit;
    for (const TextEdit& edit : sorted) {
        const QTextBlock startBlock = document()->findBlockByNumber(qMax(0, edit.startLine));
        const QTextBlock endBlock = document()->findBlockByNumber(qMax(edit.startLine, edit.endLine));
        if (!startBlock.isValid() || !endBlock.isValid()) {
            continue;
        }

        const int start = startBlock.position() + qMin(edit.startColumn, qMax(0, startBlock.length() - 1));
        const int end = endBlock.position() + qMin(edit.endColumn, qMax(0, endBlock.length() - 1));

        QTextCursor cursor(document());
        cursor.setPosition(start);
        cursor.setPosition(qMax(start, end), QTextCursor::KeepAnchor);
        cursor.insertText(edit.newText);

        if (firstEdit.isNull()) {
            firstEdit = cursor;
        }
    }

    group.endEditBlock();

    if (!firstEdit.isNull()) {
        setTextCursor(firstEdit);
        ensureCursorVisible();
    }
}

void CodeEditor::jumpTo(int line, int column)
{
    const QTextBlock block = document()->findBlockByNumber(qMax(0, line));
    if (!block.isValid()) {
        return;
    }

    QTextCursor cursor(block);
    cursor.movePosition(QTextCursor::Right, QTextCursor::MoveAnchor, qMin(column, qMax(0, block.length() - 1)));
    setTextCursor(cursor);
    centerCursor();
    setFocus();
}

void CodeEditor::toggleBreakpoint()
{
    const int line = textCursor().blockNumber() + 1;
    const bool enabled = !m_breakpoints.contains(line);
    if (enabled) {
        m_breakpoints.insert(line);
    } else {
        m_breakpoints.remove(line);
    }

    m_lineNumberArea->update();
    emit breakpointToggled(line, enabled);
}

bool CodeEditor::hasBreakpoint(int line) const { return m_breakpoints.contains(line); }

void CodeEditor::clearBreakpoints()
{
    m_breakpoints.clear();
    m_lineNumberArea->update();
}

void CodeEditor::toggleFoldAt(int line)
{
    bool foldable = false;
    for (const auto& range : m_foldRanges) {
        if (range.first == line) {
            foldable = true;
            break;
        }
    }
    if (!foldable) {
        return;
    }

    if (m_collapsedFolds.contains(line)) {
        m_collapsedFolds.remove(line);
    } else {
        m_collapsedFolds.insert(line);
    }
    applyFoldVisibility();
}

bool CodeEditor::isLineVisible(int line) const
{
    const QTextBlock block = document()->findBlockByNumber(line);
    return block.isValid() && block.isVisible();
}

QVector<QPair<int, int>> CodeEditor::foldRanges() const { return m_foldRanges; }

int CodeEditor::blockNumberAt(int y) const
{
    QTextBlock block = firstVisibleBlock();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    while (block.isValid()) {
        const int bottom = top + qRound(blockBoundingRect(block).height());
        if (y >= top && y < bottom) {
            return block.blockNumber();
        }
        top = bottom;
        block = block.next();
    }
    return -1;
}

void CodeEditor::scheduleFoldUpdate()
{
    if (m_foldTimer) {
        m_foldTimer->start();
    }
}

void CodeEditor::updateFoldRanges()
{
    const QStringList lines = toPlainText().split(QLatin1Char('\n'));
    QHash<int, int> starts;

    QVector<int> braces;
    for (int line = 0; line < lines.size(); ++line) {
        const QString& text = lines.at(line);
        for (const QChar character : text) {
            if (character == QLatin1Char('{')) {
                braces.append(line);
            } else if (character == QLatin1Char('}') && !braces.isEmpty()) {
                const int start = braces.takeLast();
                if (line > start) {
                    starts[start] = qMax(starts.value(start, line), line);
                }
            }
        }

        const QString trimmed = text.trimmed();
        if (trimmed.endsWith(QLatin1Char(':')) && !trimmed.startsWith(QLatin1Char('#'))) {
            const int indent = text.size() - trimmed.size();
            int end = line;
            for (int next = line + 1; next < lines.size(); ++next) {
                const QString& candidate = lines.at(next);
                if (candidate.trimmed().isEmpty()) {
                    continue;
                }
                const int nextIndent = candidate.size() - candidate.trimmed().size();
                if (nextIndent <= indent) {
                    break;
                }
                end = next;
            }
            if (end > line) {
                starts[line] = qMax(starts.value(line, end), end);
            }
        }
    }

    m_foldRanges.clear();
    QList<int> keys = starts.keys();
    std::sort(keys.begin(), keys.end());
    for (int key : keys) {
        m_foldRanges.append({key, starts.value(key)});
    }

    for (auto it = m_collapsedFolds.begin(); it != m_collapsedFolds.end();) {
        if (!starts.contains(*it)) {
            it = m_collapsedFolds.erase(it);
        } else {
            ++it;
        }
    }

    applyFoldVisibility();
}

void CodeEditor::applyFoldVisibility()
{
    bool changed = false;

    QTextBlock block = document()->firstBlock();
    while (block.isValid()) {
        if (!block.isVisible()) {
            block.setVisible(true);
            block.setLineCount(1);
            changed = true;
        }
        block = block.next();
    }

    for (int start : m_collapsedFolds) {
        int end = -1;
        for (const auto& range : m_foldRanges) {
            if (range.first == start) {
                end = range.second;
                break;
            }
        }
        if (end < 0) {
            continue;
        }

        QTextBlock current = document()->findBlockByNumber(start + 1);
        while (current.isValid() && current.blockNumber() <= end) {
            if (current.isVisible()) {
                current.setVisible(false);
                current.setLineCount(0);
                changed = true;
            }
            current = current.next();
        }
    }

    if (changed) {
        document()->markContentsDirty(0, document()->characterCount());
        updateLineNumberAreaWidth(0);
        viewport()->update();
        if (m_lineNumberArea) {
            m_lineNumberArea->update();
        }
    }
}

void CodeEditor::showCompletion(const QVector<CompletionItem>& items)
{
    if (items.isEmpty()) {
        hideCompletion();
        return;
    }

    if (!m_completionFrame) {
        m_completionFrame = new QFrame(this);
        m_completionFrame->setObjectName(QStringLiteral("CompletionPopup"));
        m_completionFrame->setFrameShape(QFrame::NoFrame);

        auto* layout = new QVBoxLayout(m_completionFrame);
        layout->setContentsMargins(0, 0, 0, 0);

        m_completionList = new QListWidget(m_completionFrame);
        m_completionList->setFocusPolicy(Qt::NoFocus);
        m_completionList->setUniformItemSizes(true);
        layout->addWidget(m_completionList);

        connect(m_completionList, &QListWidget::itemActivated, this, [this](QListWidgetItem*) { acceptCompletion(); });
        connect(m_completionList, &QListWidget::itemClicked, this, [this](QListWidgetItem*) { acceptCompletion(); });
    }

    m_completionItems = items;
    m_completionList->clear();
    for (int i = 0; i < items.size(); ++i) {
        const CompletionItem& item = items.at(i);
        QString text = item.label;
        if (!item.detail.isEmpty()) {
            text += QStringLiteral("    ") + item.detail;
        }
        auto* listItem = new QListWidgetItem(text, m_completionList);
        listItem->setData(Qt::UserRole, i);
        if (!item.documentation.isEmpty()) {
            listItem->setToolTip(item.documentation);
        }
    }
    m_completionList->setCurrentRow(0);
    positionCompletionPopup();
    m_completionFrame->show();
    m_completionFrame->raise();
}

void CodeEditor::hideCompletion()
{
    if (m_completionFrame) {
        m_completionFrame->hide();
    }
}

void CodeEditor::acceptCompletion()
{
    if (!m_completionFrame || !m_completionFrame->isVisible() || !m_completionList) {
        return;
    }

    QListWidgetItem* current = m_completionList->currentItem();
    if (!current) {
        hideCompletion();
        return;
    }

    const int index = current->data(Qt::UserRole).toInt();
    if (index < 0 || index >= m_completionItems.size()) {
        hideCompletion();
        return;
    }

    const CompletionItem item = m_completionItems.at(index);
    hideCompletion();

    QTextCursor cursor = textCursor();
    if (item.replaceStartLine >= 0 && item.replaceEndLine >= 0) {
        const QTextBlock startBlock = document()->findBlockByNumber(item.replaceStartLine);
        const QTextBlock endBlock = document()->findBlockByNumber(item.replaceEndLine);
        if (startBlock.isValid() && endBlock.isValid()) {
            const int start = startBlock.position() + item.replaceStartColumn;
            const int end = endBlock.position() + item.replaceEndColumn;
            cursor.setPosition(start);
            cursor.setPosition(end, QTextCursor::KeepAnchor);
        }
    }
    cursor.insertText(item.insertText);
    setTextCursor(cursor);
}

void CodeEditor::positionCompletionPopup()
{
    if (!m_completionFrame || !m_completionFrame->isVisible() || !m_completionList) {
        return;
    }

    const QRect caret = cursorRect();
    const QPoint anchor = viewport()->mapTo(this, caret.bottomLeft());
    const int popupWidth = qBound(280, width() / 2, 480);
    const int rowHeight = qMax(20, m_completionList->sizeHintForRow(0));
    const int rows = qBound(1, int(m_completionItems.size()), 12);
    const int popupHeight = rows * rowHeight + 4;

    const int x = qBound(8, anchor.x(), qMax(8, width() - popupWidth - 8));
    int y = anchor.y() + 4;
    if (y + popupHeight > height() - 8) {
        y = qMax(8, anchor.y() - popupHeight - 4);
    }

    m_completionFrame->setGeometry(x, y, popupWidth, popupHeight);
}

void CodeEditor::showHover(const QString& markdown)
{
    if (markdown.trimmed().isEmpty()) {
        hideHover();
        return;
    }

    if (!m_hoverFrame) {
        m_hoverFrame = new QFrame(this);
        m_hoverFrame->setObjectName(QStringLiteral("HoverPopup"));

        auto* layout = new QVBoxLayout(m_hoverFrame);
        layout->setContentsMargins(6, 6, 6, 6);

        m_hoverText = new QTextBrowser(m_hoverFrame);
        m_hoverText->setOpenExternalLinks(true);
        m_hoverText->setFrameShape(QFrame::NoFrame);
        layout->addWidget(m_hoverText);
    }

    m_hoverText->setMarkdown(markdown);
    positionHoverPopup();
    m_hoverFrame->show();
    m_hoverFrame->raise();
}

void CodeEditor::hideHover()
{
    if (m_hoverFrame) {
        m_hoverFrame->hide();
    }
}

void CodeEditor::positionHoverPopup()
{
    if (!m_hoverFrame || !m_hoverText) {
        return;
    }

    const int popupWidth = qMin(520, qMax(320, width() - 40));
    m_hoverText->document()->setTextWidth(popupWidth - 12);
    m_hoverFrame->setFixedWidth(popupWidth);
    m_hoverFrame->adjustSize();

    const int popupHeight = qMin(320, m_hoverFrame->sizeHint().height());
    m_hoverFrame->resize(popupWidth, popupHeight);

    const QRect caret = cursorRect();
    const QPoint anchor = viewport()->mapTo(this, caret.topRight());
    const int x = qBound(8, anchor.x() + 8, qMax(8, width() - popupWidth - 8));
    int y = anchor.y() + 18;
    if (y + popupHeight > height() - 8) {
        y = qMax(8, anchor.y() - popupHeight - 8);
    }
    m_hoverFrame->move(x, y);
}

void CodeEditor::keyPressEvent(QKeyEvent* event)
{
    hideHover();

    if (m_completionFrame && m_completionFrame->isVisible()) {
        if (event->key() == Qt::Key_Escape) {
            hideCompletion();
            return;
        }
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter || event->key() == Qt::Key_Tab) {
            acceptCompletion();
            return;
        }
        if (event->key() == Qt::Key_Up || event->key() == Qt::Key_Down) {
            const int row = qBound(0, m_completionList->currentRow() + (event->key() == Qt::Key_Down ? 1 : -1),
                                   m_completionList->count() - 1);
            m_completionList->setCurrentRow(row);
            return;
        }
    }

    if (!m_extraCursors.isEmpty()) {
        if (event->key() == Qt::Key_Escape) {
            clearExtraCursors();
            return;
        }

        const bool isEdit = event->key() == Qt::Key_Backspace || event->key() == Qt::Key_Delete ||
                            event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter ||
                            (!event->text().isEmpty() && event->text().at(0).isPrint());
        if (isEdit) {
            applyMultiCursorEdit(event);
            return;
        }

        clearExtraCursors();
    }

    QPlainTextEdit::keyPressEvent(event);
}

void CodeEditor::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && (event->modifiers() & Qt::ControlModifier) &&
        (event->modifiers() & Qt::AltModifier)) {
        setFocus(Qt::MouseFocusReason);
        setTextCursor(cursorForPosition(event->position().toPoint()));
        emit referencesRequested();
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton && (event->modifiers() & Qt::ControlModifier)) {
        setFocus(Qt::MouseFocusReason);
        setTextCursor(cursorForPosition(event->position().toPoint()));
        emit definitionRequested();
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton && (event->modifiers() & Qt::AltModifier)) {
        addCursor(cursorForPosition(event->position().toPoint()).position());
        event->accept();
        return;
    }

    if (!m_extraCursors.isEmpty()) {
        clearExtraCursors();
    }

    QPlainTextEdit::mousePressEvent(event);
}

void CodeEditor::contextMenuEvent(QContextMenuEvent* event)
{
    QMenu* menu = createStandardContextMenu();
    menu->addSeparator();
    QAction* runAction = menu->addAction(tr("Run"));
    QAction* debugAction = menu->addAction(tr("Debug"));
    QAction* addSelectionAction = menu->addAction(tr("Add Selection to AI Context"));
    addSelectionAction->setEnabled(textCursor().hasSelection());

    QAction* chosen = menu->exec(event->globalPos());
    const bool run = chosen == runAction;
    const bool debug = chosen == debugAction;
    const bool addSelection = chosen == addSelectionAction;
    const QTextCursor cursor = textCursor();
    const int startLine = document()->findBlock(cursor.selectionStart()).blockNumber();
    const int endLine = document()->findBlock(cursor.selectionEnd()).blockNumber();
    const QString selected = cursor.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    delete menu;

    if (run) {
        emit runRequested();
    } else if (debug) {
        emit debugRequested();
    } else if (addSelection) {
        emit addSelectionToContextRequested(selected, startLine, endLine);
    }
}

void CodeEditor::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
        return;
    }
    QPlainTextEdit::dragEnterEvent(event);
}

void CodeEditor::dropEvent(QDropEvent* event)
{
    if (event->mimeData()->hasUrls()) {
        QStringList paths;
        for (const QUrl& url : event->mimeData()->urls()) {
            if (url.isLocalFile()) {
                paths.append(url.toLocalFile());
            }
        }
        if (!paths.isEmpty()) {
            emit filesDropped(paths);
            event->acceptProposedAction();
            return;
        }
    }
    QPlainTextEdit::dropEvent(event);
}

bool CodeEditor::viewportEvent(QEvent* event)
{
    if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove || event->type() == QEvent::Drop) {
        auto* dropEvent = static_cast<QDropEvent*>(event);
        if (dropEvent->mimeData()->hasUrls()) {
            if (event->type() == QEvent::Drop) {
                QStringList paths;
                for (const QUrl& url : dropEvent->mimeData()->urls()) {
                    if (url.isLocalFile()) {
                        paths.append(url.toLocalFile());
                    }
                }
                if (!paths.isEmpty()) {
                    emit filesDropped(paths);
                }
            }
            dropEvent->acceptProposedAction();
            return true;
        }
    }

    return QPlainTextEdit::viewportEvent(event);
}

void CodeEditor::addCursor(int position)
{
    const int clamped = qBound(0, position, document()->characterCount() - 1);
    if (clamped == textCursor().position() || m_extraCursors.contains(clamped)) {
        return;
    }

    m_extraCursors.append(clamped);
    updateExtraSelections();
}

void CodeEditor::clearExtraCursors()
{
    if (m_extraCursors.isEmpty()) {
        return;
    }
    m_extraCursors.clear();
    updateExtraSelections();
}

void CodeEditor::applyMultiCursorEdit(QKeyEvent* event)
{
    struct Entry
    {
        bool main = false;
        QTextCursor cursor;
    };

    QVector<Entry> entries;
    entries.append(Entry{true, textCursor()});
    for (int position : m_extraCursors) {
        QTextCursor cursor(document());
        cursor.setPosition(qBound(0, position, document()->characterCount() - 1));
        entries.append(Entry{false, cursor});
    }

    std::sort(entries.begin(), entries.end(),
              [](const Entry& left, const Entry& right) { return left.cursor.position() > right.cursor.position(); });

    const QString text =
        (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) ? QStringLiteral("\n") : event->text();

    for (Entry& entry : entries) {
        if (event->key() == Qt::Key_Backspace) {
            entry.cursor.deletePreviousChar();
        } else if (event->key() == Qt::Key_Delete) {
            entry.cursor.deleteChar();
        } else {
            entry.cursor.insertText(text);
        }
    }

    int mainPosition = -1;
    m_extraCursors.clear();
    for (const Entry& entry : entries) {
        if (entry.main) {
            mainPosition = entry.cursor.position();
        } else {
            m_extraCursors.append(entry.cursor.position());
        }
    }

    if (mainPosition >= 0) {
        QTextCursor cursor(document());
        cursor.setPosition(mainPosition);
        setTextCursor(cursor);
    }
    updateExtraSelections();
}

} // namespace loom
