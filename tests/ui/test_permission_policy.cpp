// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "acp/PermissionPolicy.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QtTest/QtTest>

using namespace loom;

namespace {

QJsonArray makeOptions(const QStringList& kinds)
{
    QJsonArray options;
    for (const QString& kind : kinds) {
        options.append(QJsonObject{
            {QStringLiteral("optionId"), kind},
            {QStringLiteral("kind"), kind},
            {QStringLiteral("name"), kind},
        });
    }
    return options;
}

const QJsonArray kFullOptions = makeOptions({QStringLiteral("allow_once"), QStringLiteral("allow_always"),
                                             QStringLiteral("reject_once"), QStringLiteral("reject_always")});

} // namespace

class TestPermissionPolicy : public QObject
{
    Q_OBJECT

private slots:
    void findsOptionByKind();
    void prefersAllowOnceWhenAllowing();
    void allowAllPolicyRepliesWithoutAsking();
    void denyAllPolicyRejectsWithoutAsking();
    void askPolicyWaitsForTheUser();
    void missingOptionFallsBackToTheDialog();
};

void TestPermissionPolicy::findsOptionByKind()
{
    QCOMPARE(permissionOptionId(kFullOptions, {QStringLiteral("reject_once")}), QStringLiteral("reject_once"));
    QCOMPARE(permissionOptionId(kFullOptions, {QStringLiteral("missing"), QStringLiteral("allow_always")}),
             QStringLiteral("allow_always"));
    QVERIFY(permissionOptionId({}, {QStringLiteral("allow_once")}).isEmpty());
}

void TestPermissionPolicy::prefersAllowOnceWhenAllowing()
{
    // allow_once keeps the agent from saving a permanent rule; Loom remembers
    // the conversation-scoped decision itself.
    const PermissionDecision decision = decidePermission(PermissionPolicy::AllowAll, kFullOptions);
    QVERIFY(decision.reply);
    QCOMPARE(decision.optionId, QStringLiteral("allow_once"));

    const QJsonArray alwaysOnly = makeOptions({QStringLiteral("allow_always"), QStringLiteral("reject_once")});
    QCOMPARE(decidePermission(PermissionPolicy::AllowAll, alwaysOnly).optionId, QStringLiteral("allow_always"));
}

void TestPermissionPolicy::allowAllPolicyRepliesWithoutAsking()
{
    QVERIFY(decidePermission(PermissionPolicy::AllowAll, kFullOptions).reply);
}

void TestPermissionPolicy::denyAllPolicyRejectsWithoutAsking()
{
    const PermissionDecision decision = decidePermission(PermissionPolicy::DenyAll, kFullOptions);
    QVERIFY(decision.reply);
    QCOMPARE(decision.optionId, QStringLiteral("reject_once"));
}

void TestPermissionPolicy::askPolicyWaitsForTheUser()
{
    QVERIFY(!decidePermission(PermissionPolicy::Ask, kFullOptions).reply);
}

void TestPermissionPolicy::missingOptionFallsBackToTheDialog()
{
    const QJsonArray rejectOnly = makeOptions({QStringLiteral("reject_once")});
    QVERIFY(!decidePermission(PermissionPolicy::AllowAll, rejectOnly).reply);
}

QTEST_GUILESS_MAIN(TestPermissionPolicy)
#include "test_permission_policy.moc"
