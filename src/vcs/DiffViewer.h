// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QWidget>

class QPlainTextEdit;
class QStackedWidget;
class QToolButton;

namespace loom {

class DiffHighlighter;
class DiffTextEdit;

/// Read-only diff viewer with unified and side-by-side modes. The unified
/// page keeps the raw patch; the side-by-side page aligns removed and added
/// lines into rows with line numbers on both sides.
class DiffViewer : public QWidget
{
    Q_OBJECT

public:
    explicit DiffViewer(QWidget* parent = nullptr);

    void setDiff(const QString& unifiedDiff);
    void clear();
    QString diff() const;
    bool isSideBySide() const;
    void setSideBySide(bool enabled);
    void refreshColors();

private:
    void rebuildSideBySide();

    QPlainTextEdit* m_unified = nullptr;
    DiffTextEdit* m_left = nullptr;
    DiffTextEdit* m_right = nullptr;
    QStackedWidget* m_stack = nullptr;
    QToolButton* m_unifiedButton = nullptr;
    QToolButton* m_sideBySideButton = nullptr;
    DiffHighlighter* m_unifiedHighlighter = nullptr;
    QString m_diff;
    bool m_syncingScroll = false;
};

} // namespace loom
