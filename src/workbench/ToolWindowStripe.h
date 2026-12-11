// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QFrame>
#include <QPoint>
#include <QString>

class QVBoxLayout;

namespace loom {

class ToolWindowStripe : public QFrame
{
    Q_OBJECT

public:
    explicit ToolWindowStripe(const QString& side, QWidget* parent = nullptr);

    QVBoxLayout* buttonLayout() const;
    void dropToolWindow(const QString& toolWindowId, const QPoint& position, const QString& source = {});

signals:
    void toolWindowDropped(const QString& id, const QString& anchor, const QString& source);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    QString anchorAt(const QPoint& position) const;

    QString m_side;
    QVBoxLayout* m_layout = nullptr;
};

} // namespace loom
