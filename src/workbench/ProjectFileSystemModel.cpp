// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/ProjectFileSystemModel.h"

#include "workbench/IconRegistry.h"

namespace loom {

ProjectFileSystemModel::ProjectFileSystemModel(QObject* parent) : QFileSystemModel(parent) {}

QVariant ProjectFileSystemModel::data(const QModelIndex& index, int role) const
{
    if (role == Qt::DecorationRole && index.isValid()) {
        if (isDir(index)) {
            const QIcon icon = IconRegistry::instance().icon(QStringLiteral("folder"));
            if (!icon.isNull()) {
                return icon;
            }
        } else {
            const QIcon icon = IconRegistry::instance().fileIcon(filePath(index));
            if (!icon.isNull()) {
                return icon;
            }
        }
    }
    return QFileSystemModel::data(index, role);
}

} // namespace loom
