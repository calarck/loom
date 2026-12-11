// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QHash>
#include <QIcon>
#include <QStringList>
#include <QStyle>

#include <functional>

namespace loom {

/**
 * Single lookup point for workbench icons.
 *
 * Resolution order: plugin-provided icon, bundled resource icon, then a
 * Qt standard pixmap fallback. Widgets ask for semantic names ("save",
 * "split-right") instead of hard-coding a QStyle enum at each call site.
 */
class IconRegistry
{
public:
    static IconRegistry& instance();

    void setPluginIconResolver(std::function<QIcon(const QString&)> resolver);

    QIcon icon(const QString& name) const;
    QIcon icon(const QString& name, QStyle::StandardPixmap fallback) const;

    /** Extension-aware document icon for a file path (cached per type). */
    QIcon fileIcon(const QString& path) const;

    QStringList names() const;

private:
    IconRegistry() = default;

    std::function<QIcon(const QString&)> m_pluginResolver;
    mutable QHash<QString, QIcon> m_fileIconCache;
};

} // namespace loom
