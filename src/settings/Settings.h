// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>

namespace loom {

struct Settings
{
    QString theme = QStringLiteral("dark");
    QString language = QStringLiteral("en");
    QString keymap = QStringLiteral("idea");
    QHash<QString, QString> keyOverrides;
    QString editorFontFamily;
    int editorFontSize = 11;
    int tabSize = 4;
    int terminalFontSize = 11;
    QStringList recentProjects;
    QStringList enabledPlugins;
};

class SettingsService : public QObject
{
    Q_OBJECT

public:
    static SettingsService& instance();

    const Settings& settings() const;
    void setSettings(const Settings& settings);

    void load();
    void save();
    QString configPath() const;
    void setConfigPathForTests(const QString& path);

signals:
    void changed();

private:
    SettingsService() = default;

    Settings m_settings;
    QString m_configPathOverride;
};

} // namespace loom
