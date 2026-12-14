// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/DiffViewer.h"

#include "core/DiffParser.h"
#include "vcs/DiffHighlighter.h"
#include "workbench/IconRegistry.h"
#include "workbench/Theme.h"
#include "workbench/components/Ui.h"

#include <QFontDatabase>
#include <QHBoxLayout>
#include <QPainter>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSize>
#include <QSplitter>
#include <QStackedWidget>
#include <QTextBlock>
#include <QTextEdit>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace loom {

namespace {

QFont diffFont()
{
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPointSizeF(std::max(9.0, font.pointSizeF()));
    return font;
}

QColor rowBackground(const DiffSideBySideRow& row, bool right, const ThemeTokens& tokens)
{
    switch (row.kind) {
    case DiffRowKind::Removed:
        return right ? QColor() : tokens.diffDeleted;
    case DiffRowKind::Added:
        return right ? tokens.diffAdded : QColor();
    case DiffRowKind::Modified:
        return right ? tokens.diffAdded : tokens.diffDeleted;
    default:
        return {};
    }
}

void applySelections(QPlainTextEdit* edit, const QVector<DiffSideBySideRow>& rows, bool right,
                     const ThemeTokens& tokens)
{
    QList<QTextEdit::ExtraSelection> selections;
    QTextDocument* document = edit->document();
    for (int i = 0; i < rows.size(); ++i) {
        const DiffSideBySideRow& row = rows.at(i);
        const QColor background = rowBackground(row, right, tokens);
        const bool header = row.kind == DiffRowKind::FileHeader || row.kind == DiffRowKind::HunkHeader;
        if (!background.isValid() && !header) {
            continue;
        }

        QTextEdit::ExtraSelection selection;
        selection.cursor = QTextCursor(document->findBlockByNumber(i));
        selection.format.setProperty(QTextFormat::FullWidthSelection, true);
        if (background.isValid()) {
            selection.format.setBackground(background);
        }
        if (header) {
            selection.format.setForeground(tokens.textMuted);
        }
        selections.append(selection);
    }
    edit->setExtraSelections(selections);
}

} // namespace

class DiffLineNumberArea;

/// Read-only text pane with a line-number gutter that can show the original
/// file line numbers instead of the row index.
class DiffTextEdit : public QPlainTextEdit
{
public:
    explicit DiffTextEdit(QWidget* parent = nullptr);

    void setLineNumbers(const QVector<int>& numbers);
    int lineNumberAreaWidth() const;
    void lineNumberAreaPaintEvent(QPaintEvent* event);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void updateLineNumberAreaWidth();

    DiffLineNumberArea* m_area = nullptr;
    QVector<int> m_numbers;
};

class DiffLineNumberArea : public QWidget
{
public:
    explicit DiffLineNumberArea(DiffTextEdit* editor) : QWidget(editor), m_editor(editor) {}

    QSize sizeHint() const override { return QSize(m_editor->lineNumberAreaWidth(), 0); }

protected:
    void paintEvent(QPaintEvent* event) override { m_editor->lineNumberAreaPaintEvent(event); }

private:
    DiffTextEdit* m_editor;
};

DiffTextEdit::DiffTextEdit(QWidget* parent) : QPlainTextEdit(parent), m_area(new DiffLineNumberArea(this))
{
    setReadOnly(true);
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setFont(diffFont());

    connect(this, &QPlainTextEdit::blockCountChanged, this, [this](int) { updateLineNumberAreaWidth(); });
    connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect& rect, int dy) {
        if (dy != 0) {
            m_area->scroll(0, dy);
        } else {
            m_area->update(0, rect.y(), m_area->width(), rect.height());
        }
        if (rect.contains(viewport()->rect())) {
            updateLineNumberAreaWidth();
        }
    });
    updateLineNumberAreaWidth();
}

void DiffTextEdit::setLineNumbers(const QVector<int>& numbers)
{
    m_numbers = numbers;
    updateLineNumberAreaWidth();
    m_area->update();
}

int DiffTextEdit::lineNumberAreaWidth() const
{
    int maximum = 1;
    for (int number : m_numbers) {
        maximum = std::max(maximum, number);
    }
    int digits = 1;
    while (maximum >= 10) {
        maximum /= 10;
        ++digits;
    }
    return 8 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
}

void DiffTextEdit::lineNumberAreaPaintEvent(QPaintEvent* event)
{
    const ThemeTokens tokens = Theme::tokens(Theme::currentVariant());
    QPainter painter(m_area);
    painter.fillRect(event->rect(), tokens.editorGutter);

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            const int number = m_numbers.value(blockNumber, 0);
            if (number > 0) {
                painter.setPen(tokens.textGutter);
                painter.drawText(0, top, m_area->width() - 4, fontMetrics().height(), Qt::AlignRight,
                                 QString::number(number));
            }
        }
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNumber;
    }
}

void DiffTextEdit::resizeEvent(QResizeEvent* event)
{
    QPlainTextEdit::resizeEvent(event);
    const QRect contents = contentsRect();
    m_area->setGeometry(QRect(contents.left(), contents.top(), lineNumberAreaWidth(), contents.height()));
}

void DiffTextEdit::updateLineNumberAreaWidth() { setViewportMargins(lineNumberAreaWidth(), 0, 0, 0); }

DiffViewer::DiffViewer(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* toolbar = new QHBoxLayout;
    toolbar->setContentsMargins(2, 2, 2, 2);
    toolbar->setSpacing(2);

    // One toggle switches between unified and side-by-side; side-by-side is
    // the default.
    m_sideBySideButton = ui::toolButton({}, this);
    m_sideBySideButton->setObjectName(QStringLiteral("diffSideBySideButton"));
    m_sideBySideButton->setIcon(IconRegistry::instance().icon(QStringLiteral("split-right")));
    m_sideBySideButton->setIconSize(QSize(16, 16));
    m_sideBySideButton->setCheckable(true);
    m_sideBySideButton->setChecked(true);
    m_sideBySideButton->setToolTip(tr("Side by Side"));
    m_sideBySideButton->setAccessibleName(tr("Side by Side"));
    toolbar->addWidget(m_sideBySideButton);
    toolbar->addStretch(1);
    layout->addLayout(toolbar);

    m_stack = new QStackedWidget(this);

    m_unified = new QPlainTextEdit(m_stack);
    m_unified->setObjectName(QStringLiteral("diffUnifiedPane"));
    m_unified->setReadOnly(true);
    m_unified->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_unified->setFont(diffFont());
    m_unifiedHighlighter = new DiffHighlighter(m_unified->document());

    auto* sideSplitter = new QSplitter(Qt::Horizontal, m_stack);
    m_left = new DiffTextEdit(sideSplitter);
    m_left->setObjectName(QStringLiteral("diffLeftPane"));
    m_right = new DiffTextEdit(sideSplitter);
    m_right->setObjectName(QStringLiteral("diffRightPane"));
    sideSplitter->addWidget(m_left);
    sideSplitter->addWidget(m_right);

    m_stack->addWidget(m_unified);
    m_stack->addWidget(sideSplitter);
    layout->addWidget(m_stack, 1);

    const auto syncScroll = [this](QScrollBar* from, QScrollBar* to) {
        connect(from, &QScrollBar::valueChanged, this, [this, to](int value) {
            if (m_syncingScroll) {
                return;
            }
            m_syncingScroll = true;
            to->setValue(value);
            m_syncingScroll = false;
        });
    };
    syncScroll(m_left->verticalScrollBar(), m_right->verticalScrollBar());
    syncScroll(m_right->verticalScrollBar(), m_left->verticalScrollBar());

    connect(m_sideBySideButton, &QToolButton::toggled, this, &DiffViewer::setSideBySide);
    setSideBySide(true);
}

void DiffViewer::setDiff(const QString& unifiedDiff)
{
    m_diff = unifiedDiff;
    m_unified->setPlainText(unifiedDiff);
    rebuildSideBySide();
}

void DiffViewer::clear()
{
    m_diff.clear();
    m_unified->clear();
    rebuildSideBySide();
}

QString DiffViewer::diff() const { return m_diff; }

bool DiffViewer::isSideBySide() const { return m_stack->currentIndex() == 1; }

void DiffViewer::setSideBySide(bool enabled)
{
    m_stack->setCurrentIndex(enabled ? 1 : 0);
    if (m_sideBySideButton && m_sideBySideButton->isChecked() != enabled) {
        const QSignalBlocker blocker(m_sideBySideButton);
        m_sideBySideButton->setChecked(enabled);
    }
}

void DiffViewer::rebuildSideBySide()
{
    const QVector<DiffSideBySideRow> rows = buildSideBySideRows(m_diff);

    QStringList leftLines;
    QStringList rightLines;
    QVector<int> leftNumbers;
    QVector<int> rightNumbers;
    for (const DiffSideBySideRow& row : rows) {
        leftLines.append(row.leftText);
        rightLines.append(row.rightText);
        leftNumbers.append(row.leftLine);
        rightNumbers.append(row.rightLine);
    }

    m_left->setPlainText(leftLines.join(QLatin1Char('\n')));
    m_right->setPlainText(rightLines.join(QLatin1Char('\n')));
    m_left->setLineNumbers(leftNumbers);
    m_right->setLineNumbers(rightNumbers);

    const ThemeTokens tokens = Theme::tokens(Theme::currentVariant());
    applySelections(m_left, rows, false, tokens);
    applySelections(m_right, rows, true, tokens);
}

void DiffViewer::refreshColors()
{
    if (m_unifiedHighlighter) {
        m_unifiedHighlighter->refreshColors();
        m_unifiedHighlighter->rehighlight();
    }

    const QVector<DiffSideBySideRow> rows = buildSideBySideRows(m_diff);
    const ThemeTokens tokens = Theme::tokens(Theme::currentVariant());
    applySelections(m_left, rows, false, tokens);
    applySelections(m_right, rows, true, tokens);
    m_left->viewport()->update();
    m_right->viewport()->update();
}

} // namespace loom
