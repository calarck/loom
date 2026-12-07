// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "editor/CodeEditor.h"

#include "editor/FindReplaceBar.h"
#include "editor/SyntaxLanguage.h"
#include "editor/TreeSitterHighlighter.h"

#include <QFontDatabase>
#include <QFontMetricsF>
#include <QPaintEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QTextBlock>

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

    connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEditor::updateLineNumberAreaWidth);
    connect(this, &QPlainTextEdit::updateRequest, this, &CodeEditor::updateLineNumberArea);
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, &CodeEditor::highlightCurrentLine);

    updateLineNumberAreaWidth(0);
    highlightCurrentLine();

    m_highlighter = new TreeSitterHighlighter(document());

    m_findBar = new FindReplaceBar(this);
    m_findBar->hide();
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

void CodeEditor::highlightCurrentLine()
{
    if (isReadOnly()) {
        setExtraSelections({});
        return;
    }

    QTextEdit::ExtraSelection selection;
    selection.format.setBackground(palette().color(QPalette::AlternateBase));
    selection.format.setProperty(QTextFormat::FullWidthSelection, true);
    selection.cursor = textCursor();
    selection.cursor.clearSelection();

    // v0: the current-line layer owns extra selections. A layered selection
    // model (search hits, diagnostics, diff) replaces this in M1.
    setExtraSelections({selection});
}

} // namespace loom
