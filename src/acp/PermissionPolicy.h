// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace loom {

/// How AcpPanel answers ACP `session/request_permission` requests.
///
/// The policy is scoped to one conversation: a new task or another saved task
/// starts again at Ask.
enum class PermissionPolicy
{
    Ask,
    AllowAll,
    DenyAll,
};

struct PermissionDecision
{
    /// True when the request can be answered without showing a dialog.
    bool reply = false;
    QString optionId;
};

/// Returns the optionId of the first option whose ACP `kind` is wanted.
/// Kinds are tried in order, so callers list their preferred fallbacks.
inline QString permissionOptionId(const QJsonArray& options, const QStringList& kinds)
{
    for (const QString& kind : kinds) {
        for (const QJsonValue& value : options) {
            const QJsonObject option = value.toObject();
            if (option.value(QStringLiteral("kind")).toString() == kind) {
                return option.value(QStringLiteral("optionId")).toString();
            }
        }
    }
    return {};
}

/// Decides whether a permission request is answered by the current policy.
///
/// AllowAll always prefers `allow_once`: Loom remembers the decision itself so
/// the agent does not turn it into a permanent rule. If no matching option
/// exists the request falls back to the dialog instead of being dropped.
inline PermissionDecision decidePermission(PermissionPolicy policy, const QJsonArray& options)
{
    if (policy == PermissionPolicy::AllowAll) {
        const QString id = permissionOptionId(options, {QStringLiteral("allow_once"), QStringLiteral("allow_always")});
        if (!id.isEmpty()) {
            return {true, id};
        }
    } else if (policy == PermissionPolicy::DenyAll) {
        const QString id =
            permissionOptionId(options, {QStringLiteral("reject_once"), QStringLiteral("reject_always")});
        if (!id.isEmpty()) {
            return {true, id};
        }
    }
    return {};
}

} // namespace loom
