// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "editor/CodeEditor.h"

#include "editor/FindReplaceBar.h"
#include "editor/SyntaxLanguage.h"
#include "editor/TreeSitterHighlighter.h"

#include <QFontDatabase>
#include <QFontMetricsF>
#include <QFrame>
#include <QKeyEvent>
#include <QListWidget>
#include <QPaintEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QTextBlock>
#include <QTextBrowser>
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

    return 12 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
}

void CodeEditor::lineNumberAreaPaintEvent(QPaintEvent* event)
{
    QPainter painter(m_lineNumberArea);
    painter.fillRect(event->rect(), palette().color(QPalette::Mid));

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            const QString number = QString::number(blockNumber + 1);
            painter.setPen(palette().color(QPalette::PlaceholderText));
            painter.drawText(0, top, m_lineNumberArea->width() - 6, fontMetrics().height(), Qt::AlignRight, number);

            if (m_breakpoints.contains(blockNumber + 1)) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor(QStringLiteral("#e51400")));
                painter.drawEllipse(QPointF(6, top + fontMetrics().height() / 2.0), 4, 4);
            }
        }

        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNumber;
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

void CodeEditor::setLargeFileMode(bool enabled)
{
    m_largeFileMode = enabled;
    setReadOnly(enabled);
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

    QPlainTextEdit::keyPressEvent(event);
}

} // namespace loom
