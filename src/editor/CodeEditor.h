// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "core/EditorTypes.h"

#include <QPlainTextEdit>
#include <QSet>
#include <QStringList>

class QDragEnterEvent;
class QDropEvent;
class QFrame;
class QListWidget;
class QTextBrowser;
class QTimer;

namespace loom {

class FindReplaceBar;
class TreeSitterHighlighter;

class CodeEditor : public QPlainTextEdit
{
    Q_OBJECT

public:
    explicit CodeEditor(QWidget* parent = nullptr);

    int lineNumberAreaWidth() const;
    void lineNumberAreaPaintEvent(QPaintEvent* event);
    void setLanguageForPath(const QString& path);
    void refreshSyntaxTheme();
    void setEditorFont(const QString& family, int pointSize);
    void setTabSize(int spaces);
    void showFindBar();
    void showReplaceBar();
    void setDiagnostics(const QVector<Diagnostic>& diagnostics);
    void setLargeFileMode(bool enabled);
    bool isLargeFileMode() const;
    void showCompletion(const QVector<CompletionItem>& items);
    void showHover(const QString& markdown);
    void hideHover();
    void applyTextEdits(const QVector<TextEdit>& edits);
    void jumpTo(int line, int column);
    void toggleBreakpoint();
    bool hasBreakpoint(int line) const;
    void clearBreakpoints();
    void toggleFoldAt(int line);
    bool isLineVisible(int line) const;
    QVector<QPair<int, int>> foldRanges() const;
    int blockNumberAt(int y) const;
    void addCursor(int position);
    void clearExtraCursors();

signals:
    void breakpointToggled(int line, bool enabled);
    void filesDropped(const QStringList& paths);

protected:
    void resizeEvent(QResizeEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    bool viewportEvent(QEvent* event) override;

private slots:
    void updateLineNumberAreaWidth(int newBlockCount);
    void updateLineNumberArea(const QRect& rect, int dy);
    void highlightCurrentLine();

private:
    void updateExtraSelections();
    void hideCompletion();
    void acceptCompletion();
    void positionCompletionPopup();
    void positionHoverPopup();
    void scheduleFoldUpdate();
    void updateFoldRanges();
    void applyFoldVisibility();
    void applyMultiCursorEdit(QKeyEvent* event);

    QWidget* m_lineNumberArea = nullptr;
    TreeSitterHighlighter* m_highlighter = nullptr;
    FindReplaceBar* m_findBar = nullptr;
    QFrame* m_completionFrame = nullptr;
    QListWidget* m_completionList = nullptr;
    QFrame* m_hoverFrame = nullptr;
    QTextBrowser* m_hoverText = nullptr;
    QVector<CompletionItem> m_completionItems;
    QVector<Diagnostic> m_diagnostics;
    QSet<int> m_breakpoints;
    QVector<QPair<int, int>> m_foldRanges;
    QSet<int> m_collapsedFolds;
    QVector<int> m_extraCursors;
    QTimer* m_foldTimer = nullptr;
    int m_tabSize = 4;
    bool m_largeFileMode = false;
    void positionFindBar();
};

} // namespace loom
