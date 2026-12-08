// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "search/SearchService.h"

#include "core/PathFilter.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QtConcurrent/QtConcurrentRun>

namespace {

constexpr qint64 kMaxSearchFileSize = 2 * 1024 * 1024;

bool wordCharacter(QChar character) { return character.isLetterOrNumber() || character == QLatin1Char('_'); }

} // namespace

namespace loom {

SearchService::SearchService(QObject* parent)
    : QObject(parent), m_searchWatcher(new QFutureWatcher<SearchResult>(this)),
      m_fileWatcher(new QFutureWatcher<QStringList>(this))
{
    connect(m_searchWatcher, &QFutureWatcherBase::finished, this, [this] {
        const SearchResult result = m_searchWatcher->result();
        if (m_hasPending) {
            startPendingSearch();
        } else {
            emit searchFinished(result.matches, result.truncated, result.error);
        }
    });
    connect(m_fileWatcher, &QFutureWatcherBase::finished, this, [this] {
        m_files = m_fileWatcher->result();
        emit fileListReady(m_files);
    });
}

void SearchService::setRoot(const QString& root)
{
    m_root = root;
    m_files.clear();
    refreshFileList();
}

QString SearchService::root() const { return m_root; }

void SearchService::refreshFileList()
{
    if (m_root.isEmpty() || m_fileWatcher->isRunning()) {
        return;
    }

    const QString root = m_root;
    m_fileWatcher->setFuture(QtConcurrent::run([root] { return listFiles(root); }));
}

QStringList SearchService::cachedFiles() const { return m_files; }

void SearchService::search(const SearchOptions& options)
{
    if (m_root.isEmpty() || options.query.isEmpty()) {
        return;
    }

    m_pendingOptions = options;
    m_hasPending = true;

    if (m_searchWatcher->isRunning()) {
        if (m_cancelFlag) {
            m_cancelFlag->store(true);
        }
        return;
    }

    startPendingSearch();
}

void SearchService::cancel()
{
    if (m_cancelFlag) {
        m_cancelFlag->store(true);
    }
    m_hasPending = false;
}

bool SearchService::isSearching() const { return m_searchWatcher->isRunning(); }

void SearchService::startPendingSearch()
{
    if (!m_hasPending) {
        return;
    }

    m_hasPending = false;
    const SearchOptions options = m_pendingOptions;
    const QString root = m_root;
    m_cancelFlag = std::make_shared<std::atomic_bool>(false);
    const auto cancelled = m_cancelFlag;

    m_searchWatcher->setFuture(
        QtConcurrent::run([root, options, cancelled] { return searchFiles(root, options, cancelled); }));
}

QStringList SearchService::listFiles(const QString& root)
{
    QStringList files;
    QDirIterator iterator(root, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        const QString path = iterator.next();
        const QString relative = QDir(root).relativeFilePath(path);
        if (!isIgnoredPath(relative)) {
            files.append(path);
        }
    }
    return files;
}

SearchService::SearchResult SearchService::searchFiles(const QString& root, const SearchOptions& options,
                                                       const std::shared_ptr<std::atomic_bool>& cancelled)
{
    SearchResult result;

    QRegularExpression regex;
    if (options.useRegex) {
        QString pattern = options.query;
        if (options.wholeWord) {
            pattern = QStringLiteral("\\b(?:%1)\\b").arg(pattern);
        }
        regex = QRegularExpression(pattern, options.caseSensitive ? QRegularExpression::NoPatternOption
                                                                  : QRegularExpression::CaseInsensitiveOption);
        if (!regex.isValid()) {
            result.error = regex.errorString();
            return result;
        }
    }

    const QStringList files = listFiles(root);
    for (const QString& filePath : files) {
        if (cancelled->load()) {
            break;
        }

        QFile file(filePath);
        if (!file.open(QIODevice::ReadOnly) || file.size() > kMaxSearchFileSize) {
            continue;
        }
        const QByteArray data = file.readAll();
        if (data.contains('\0')) {
            continue;
        }

        const QStringList lines = QString::fromUtf8(data).split(QLatin1Char('\n'));
        for (int lineIndex = 0; lineIndex < lines.size(); ++lineIndex) {
            const QString& line = lines.at(lineIndex);

            if (options.useRegex) {
                auto matches = regex.globalMatch(line);
                while (matches.hasNext()) {
                    const QRegularExpressionMatch match = matches.next();
                    if (!match.hasMatch() || match.capturedLength() == 0) {
                        continue;
                    }
                    result.matches.append(SearchMatch{filePath, lineIndex, int(match.capturedStart()),
                                                      int(match.capturedLength()), line});
                    if (result.matches.size() >= options.maxResults) {
                        result.truncated = true;
                        return result;
                    }
                }
                continue;
            }

            int from = 0;
            while (from <= line.size()) {
                const int index =
                    line.indexOf(options.query, from, options.caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive);
                if (index < 0) {
                    break;
                }

                const bool leftOk = index == 0 || !wordCharacter(line.at(index - 1));
                const int after = index + options.query.size();
                const bool rightOk = after >= line.size() || !wordCharacter(line.at(after));
                if (!options.wholeWord || (leftOk && rightOk)) {
                    result.matches.append(SearchMatch{filePath, lineIndex, index, int(options.query.size()), line});
                    if (result.matches.size() >= options.maxResults) {
                        result.truncated = true;
                        return result;
                    }
                }
                from = index + qMax(1, options.query.size());
            }
        }
    }

    return result;
}

} // namespace loom
