// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "core/ConflictParser.h"

#include <QDialog>
#include <QVector>

class QTableWidget;

namespace loom {

class ConflictResolutionDialog : public QDialog
{
    Q_OBJECT

public:
    ConflictResolutionDialog(const QString& path, const ConflictDocument& document, QWidget* parent = nullptr);

    QVector<int> choices() const;

private:
    ConflictDocument m_document;
    QTableWidget* m_table = nullptr;
};

} // namespace loom
