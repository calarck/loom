// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "update/UpdateChecker.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QVersionNumber>

namespace loom {

UpdateChecker::UpdateChecker(QObject* parent) : QObject(parent), m_network(new QNetworkAccessManager(this)) {}

bool UpdateChecker::isNewerVersion(const QString& current, const QString& latest)
{
    const QVersionNumber currentVersion = QVersionNumber::fromString(current);
    const QVersionNumber latestVersion = QVersionNumber::fromString(latest);
    if (currentVersion.isNull() || latestVersion.isNull()) {
        return latest > current;
    }
    return QVersionNumber::compare(latestVersion, currentVersion) > 0;
}

void UpdateChecker::check(const QUrl& manifestUrl)
{
    if (!manifestUrl.isValid() || manifestUrl.isEmpty()) {
        emit checked(false, {}, tr("No update server is configured."));
        return;
    }

    QNetworkRequest request(manifestUrl);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Loom-UpdateChecker"));
    QNetworkReply* reply = m_network->get(request);

    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        const QByteArray payload = reply->readAll();
        const QNetworkReply::NetworkError error = reply->error();
        reply->deleteLater();

        if (error != QNetworkReply::NoError) {
            emit checked(false, {}, reply->errorString());
            return;
        }

        const QJsonObject object = QJsonDocument::fromJson(payload).object();
        UpdateInfo info;
        info.version = object.value(QStringLiteral("version")).toString();
        info.url = object.value(QStringLiteral("url")).toString();
        info.notes = object.value(QStringLiteral("notes")).toString();
        if (info.version.isEmpty()) {
            emit checked(false, {}, tr("Update manifest has no version."));
            return;
        }

        emit checked(true, info, {});
    });
}

} // namespace loom
