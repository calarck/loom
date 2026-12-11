// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QFileSystemModel>

namespace loom {

/** Project tree model that supplies extension-aware document icons. */
class ProjectFileSystemModel : public QFileSystemModel
{
    Q_OBJECT

public:
    explicit ProjectFileSystemModel(QObject* parent = nullptr);

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
};

} // namespace loom
