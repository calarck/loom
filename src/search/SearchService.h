// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QStringList>
#include <QVector>

#include <atomic>
#include <memory>

namespace loom {

struct SearchOptions
{
    QString query;
    bool useRegex = false;
    bool caseSensitive = false;
    bool wholeWord = false;
    int maxResults = 1000;
};

struct SearchMatch
{
    QString path;
    int line = 0;
    int column = 0;
    int length = 0;
    QString text;
};

class SearchService : public QObject
{
    Q_OBJECT

public:
    explicit SearchService(QObject* parent = nullptr);

    void setRoot(const QString& root);
    QString root() const;

    void refreshFileList();
    QStringList cachedFiles() const;

    void search(const SearchOptions& options);
    void cancel();
    bool isSearching() const;

signals:
    void fileListReady(const QStringList& files);
    void searchFinished(const QVector<SearchMatch>& matches, bool truncated, const QString& error);

private:
    struct SearchResult
    {
        QVector<SearchMatch> matches;
        bool truncated = false;
        QString error;
    };

    static QStringList listFiles(const QString& root);
    static SearchResult searchFiles(const QString& root, const SearchOptions& options,
                                    const std::shared_ptr<std::atomic_bool>& cancelled);

    void startPendingSearch();

    QFutureWatcher<SearchResult>* m_searchWatcher = nullptr;
    QFutureWatcher<QStringList>* m_fileWatcher = nullptr;
    QString m_root;
    QStringList m_files;
    SearchOptions m_pendingOptions;
    std::shared_ptr<std::atomic_bool> m_cancelFlag;
    bool m_hasPending = false;
};

} // namespace loom
