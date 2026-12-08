// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QPoint>
#include <QToolButton>

namespace loom {

class StripeButton : public QToolButton
{
    Q_OBJECT

public:
    explicit StripeButton(QString toolWindowId, QWidget* parent = nullptr);

    QString toolWindowId() const;

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    QString m_toolWindowId;
    QPoint m_pressPosition;
    bool m_dragging = false;
    bool m_suppressClick = false;
};

} // namespace loom
