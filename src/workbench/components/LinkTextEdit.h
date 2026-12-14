// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QPlainTextEdit>

namespace loom {

/// Read-only plain text output with clickable URLs and file locations.
class LinkTextEdit : public QPlainTextEdit
{
    Q_OBJECT

public:
    explicit LinkTextEdit(QWidget* parent = nullptr);

signals:
    void linkActivated(const QString& target);

protected:
    void changeEvent(QEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    QString linkTargetAt(const QPoint& position) const;
    void updateHover(const QPoint& position);
    void clearHover();

    class LinkHighlighter;

    LinkHighlighter* m_highlighter = nullptr;
    QString m_hoverTarget;
    QPoint m_pressPosition;
    QString m_pressedTarget;
};

} // namespace loom
