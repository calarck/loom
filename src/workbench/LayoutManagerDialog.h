// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QDialog>
#include <QStringList>

class QListWidget;

namespace loom {

class LayoutManagerDialog : public QDialog
{
    Q_OBJECT

public:
    explicit LayoutManagerDialog(const QStringList& layouts, const QString& active, QWidget* parent = nullptr);

    void setLayouts(const QStringList& layouts, const QString& active);

signals:
    void saveRequested(const QString& name);
    void restoreRequested(const QString& name);
    void renameRequested(const QString& from, const QString& to);
    void deleteRequested(const QString& name);

private:
    QString selectedLayout() const;

    QListWidget* m_list = nullptr;
};

} // namespace loom
