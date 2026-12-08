// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "search/SearchService.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest/QtTest>

using namespace loom;

class TestSearchService : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void literalSearch();
    void caseSensitiveSearch();
    void regexSearch();
    void fileList();

private:
    QTemporaryDir m_dir;
};

void TestSearchService::init()
{
    QVERIFY(m_dir.isValid());

    const auto write = [this](const QString& relative, const QByteArray& content) {
        const QString path = m_dir.filePath(relative);
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            return false;
        }
        return file.write(content) == content.size();
    };

    QVERIFY(write(QStringLiteral("a.txt"), "Hello world\nhello again\n"));
    QVERIFY(write(QStringLiteral("b.py"), "def hello():\n    pass\n"));
    QVERIFY(write(QStringLiteral("node_modules/x.txt"), "hello\n"));
    QVERIFY(write(QStringLiteral("binary.bin"), QByteArray("hello\0world", 11)));
}

void TestSearchService::literalSearch()
{
    SearchService service;
    service.setRoot(m_dir.path());

    QVector<SearchMatch> matches;
    bool finished = false;
    connect(&service, &SearchService::searchFinished, this,
            [&](const QVector<SearchMatch>& value, bool, const QString&) {
                matches = value;
                finished = true;
            });

    SearchOptions options;
    options.query = QStringLiteral("hello");
    service.search(options);

    QTRY_VERIFY_WITH_TIMEOUT(finished, 5000);
    QCOMPARE(matches.size(), 3);
    for (const SearchMatch& match : matches) {
        QVERIFY(!match.path.contains(QStringLiteral("node_modules")));
        QVERIFY(!match.path.endsWith(QStringLiteral("binary.bin")));
    }
}

void TestSearchService::caseSensitiveSearch()
{
    SearchService service;
    service.setRoot(m_dir.path());

    QVector<SearchMatch> matches;
    bool finished = false;
    connect(&service, &SearchService::searchFinished, this,
            [&](const QVector<SearchMatch>& value, bool, const QString&) {
                matches = value;
                finished = true;
            });

    SearchOptions options;
    options.query = QStringLiteral("Hello");
    options.caseSensitive = true;
    service.search(options);

    QTRY_VERIFY_WITH_TIMEOUT(finished, 5000);
    QCOMPARE(matches.size(), 1);
}

void TestSearchService::regexSearch()
{
    SearchService service;
    service.setRoot(m_dir.path());

    QVector<SearchMatch> matches;
    bool finished = false;
    connect(&service, &SearchService::searchFinished, this,
            [&](const QVector<SearchMatch>& value, bool, const QString& error) {
                QVERIFY(error.isEmpty());
                matches = value;
                finished = true;
            });

    SearchOptions options;
    options.query = QStringLiteral("h.llo");
    options.useRegex = true;
    service.search(options);

    QTRY_VERIFY_WITH_TIMEOUT(finished, 5000);
    QCOMPARE(matches.size(), 3);
}

void TestSearchService::fileList()
{
    SearchService service;
    QStringList files;
    connect(&service, &SearchService::fileListReady, this, [&files](const QStringList& value) { files = value; });

    service.setRoot(m_dir.path());
    QTRY_VERIFY_WITH_TIMEOUT(!files.isEmpty(), 5000);

    bool hasSource = false;
    bool hasIgnored = false;
    for (const QString& file : files) {
        if (file.endsWith(QStringLiteral("a.txt"))) {
            hasSource = true;
        }
        if (file.contains(QStringLiteral("node_modules"))) {
            hasIgnored = true;
        }
    }
    QVERIFY(hasSource);
    QVERIFY(!hasIgnored);
    QVERIFY(service.hasIndex());

    QVector<SearchMatch> matches;
    bool finished = false;
    connect(&service, &SearchService::searchFinished, this,
            [&](const QVector<SearchMatch>& value, bool, const QString&) {
                matches = value;
                finished = true;
            });

    SearchOptions options;
    options.query = QStringLiteral("hello");
    service.search(options);
    QTRY_VERIFY_WITH_TIMEOUT(finished, 5000);
    QCOMPARE(matches.size(), 3);
}

QTEST_GUILESS_MAIN(TestSearchService)

#include "test_search_service.moc"
