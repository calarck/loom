// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QObject>
#include <QUrl>

class QNetworkAccessManager;

namespace loom {

struct UpdateInfo
{
    QString version;
    QString url;
    QString notes;
};

class UpdateChecker : public QObject
{
    Q_OBJECT

public:
    explicit UpdateChecker(QObject* parent = nullptr);

    static bool isNewerVersion(const QString& current, const QString& latest);
    void check(const QUrl& manifestUrl);

signals:
    void checked(bool success, const UpdateInfo& info, const QString& error);

private:
    QNetworkAccessManager* m_network = nullptr;
};

} // namespace loom
