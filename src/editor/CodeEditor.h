// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QPlainTextEdit>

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
    void showFindBar();
    void showReplaceBar();

protected:
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void updateLineNumberAreaWidth(int newBlockCount);
    void updateLineNumberArea(const QRect& rect, int dy);
    void highlightCurrentLine();

private:
    QWidget* m_lineNumberArea = nullptr;
    TreeSitterHighlighter* m_highlighter = nullptr;
    FindReplaceBar* m_findBar = nullptr;
    void positionFindBar();
};

} // namespace loom
