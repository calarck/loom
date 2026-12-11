// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QColor>
#include <QHash>
#include <QString>

namespace loom {

/** A theme imported from an IntelliJ editor scheme (.icls/.xml) or JSON scheme. */
struct ImportedTheme
{
    QString name;
    QString parentScheme;
    QString format;
    QHash<QString, QColor> overrides;

    bool isEmpty() const { return overrides.isEmpty(); }
};

class ThemeImporter
{
public:
    static ImportedTheme fromFile(const QString& path, QString* error = nullptr);
    static ImportedTheme fromData(const QByteArray& data, const QString& formatHint = {}, QString* error = nullptr);
};

} // namespace loom
