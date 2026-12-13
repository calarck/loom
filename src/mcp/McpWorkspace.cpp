// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "mcp/McpWorkspace.h"

#include "core/PathFilter.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStringList>

#include <functional>

namespace {

constexpr int kMaxReadBytes = 2 * 1024 * 1024;
constexpr int kMaxResults = 200;

QString relativePath(const QString& root, const QString& path) { return QDir(root).relativeFilePath(path); }

bool binaryData(const QByteArray& data) { return data.contains('\0'); }

} // namespace

namespace loom {

McpWorkspace::McpWorkspace(QString root) : m_root(std::move(root)) {}

void McpWorkspace::setRoot(const QString& root) { m_root = root; }

QString McpWorkspace::root() const { return m_root; }

QJsonArray McpWorkspace::toolDefinitions() const
{
    const auto property = [](const QString& type, const QString& description) {
        return QJsonObject{{QStringLiteral("type"), type}, {QStringLiteral("description"), description}};
    };

    QJsonArray tools;
    const auto add = [&tools](const QString& name, const QString& description, const QJsonObject& properties,
                              const QJsonArray& required) {
        QJsonObject schema{
            {QStringLiteral("type"), QStringLiteral("object")},
            {QStringLiteral("properties"), properties},
        };
        if (!required.isEmpty()) {
            schema.insert(QStringLiteral("required"), required);
        }
        tools.append(QJsonObject{
            {QStringLiteral("name"), name},
            {QStringLiteral("description"), description},
            {QStringLiteral("inputSchema"), schema},
        });
    };

    add(QStringLiteral("get_workspace_roots"), QStringLiteral("Return the workspace root path."), {}, {});
    add(QStringLiteral("read_file"), QStringLiteral("Read a UTF-8 text file inside the workspace."),
        QJsonObject{
            {QStringLiteral("path"), property(QStringLiteral("string"), QStringLiteral("File path"))},
            {QStringLiteral("line"), property(QStringLiteral("integer"), QStringLiteral("First line, 1-based"))},
            {QStringLiteral("limit"), property(QStringLiteral("integer"), QStringLiteral("Maximum lines"))},
        },
        QJsonArray{QStringLiteral("path")});
    add(QStringLiteral("list_directory_tree"), QStringLiteral("List files and directories under the workspace."),
        QJsonObject{
            {QStringLiteral("path"), property(QStringLiteral("string"), QStringLiteral("Directory path"))},
            {QStringLiteral("depth"), property(QStringLiteral("integer"), QStringLiteral("Maximum depth"))},
        },
        {});
    add(QStringLiteral("search_text"), QStringLiteral("Search files for a literal string."),
        QJsonObject{
            {QStringLiteral("query"), property(QStringLiteral("string"), QStringLiteral("Literal text"))},
            {QStringLiteral("path"), property(QStringLiteral("string"), QStringLiteral("Directory to search"))},
            {QStringLiteral("maxResults"), property(QStringLiteral("integer"), QStringLiteral("Result limit"))},
        },
        QJsonArray{QStringLiteral("query")});
    add(QStringLiteral("search_regex"), QStringLiteral("Search files with a regular expression."),
        QJsonObject{
            {QStringLiteral("query"), property(QStringLiteral("string"), QStringLiteral("Regular expression"))},
            {QStringLiteral("path"), property(QStringLiteral("string"), QStringLiteral("Directory to search"))},
            {QStringLiteral("maxResults"), property(QStringLiteral("integer"), QStringLiteral("Result limit"))},
        },
        QJsonArray{QStringLiteral("query")});
    add(QStringLiteral("search_file"), QStringLiteral("Find files by name."),
        QJsonObject{
            {QStringLiteral("query"), property(QStringLiteral("string"), QStringLiteral("Name fragment"))},
            {QStringLiteral("maxResults"), property(QStringLiteral("integer"), QStringLiteral("Result limit"))},
        },
        QJsonArray{QStringLiteral("query")});
    add(QStringLiteral("create_new_file"), QStringLiteral("Create a new text file inside the workspace."),
        QJsonObject{
            {QStringLiteral("path"), property(QStringLiteral("string"), QStringLiteral("File path"))},
            {QStringLiteral("content"), property(QStringLiteral("string"), QStringLiteral("File content"))},
        },
        QJsonArray{QStringLiteral("path"), QStringLiteral("content")});
    add(QStringLiteral("git_status"), QStringLiteral("Return git status for the workspace."), {}, {});
    add(QStringLiteral("git_diff"), QStringLiteral("Return a git diff, optionally for one path."),
        QJsonObject{
            {QStringLiteral("path"), property(QStringLiteral("string"), QStringLiteral("File path"))},
            {QStringLiteral("staged"), property(QStringLiteral("boolean"), QStringLiteral("Show staged diff"))},
        },
        {});

    return tools;
}

QJsonObject McpWorkspace::callTool(const QString& name, const QJsonObject& arguments, bool* isError) const
{
    *isError = false;
    QString text;

    if (name == QStringLiteral("get_workspace_roots")) {
        text = m_root;
    } else if (name == QStringLiteral("read_file")) {
        const QString path = resolvePath(arguments.value(QStringLiteral("path")).toString());
        if (path.isEmpty()) {
            text = QStringLiteral("Path is outside the workspace");
            *isError = true;
        } else {
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly)) {
                text = QStringLiteral("Cannot open file: %1").arg(path);
                *isError = true;
            } else if (file.size() > kMaxReadBytes) {
                text = QStringLiteral("File is too large: %1").arg(path);
                *isError = true;
            } else {
                const QStringList lines = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
                const int first = qMax(0, arguments.value(QStringLiteral("line")).toInt(1) - 1);
                const int limit = arguments.value(QStringLiteral("limit")).toInt(lines.size());
                text = lines.mid(first, qMax(0, limit)).join(QLatin1Char('\n'));
            }
        }
    } else if (name == QStringLiteral("list_directory_tree")) {
        const QString path = arguments.contains(QStringLiteral("path"))
                                 ? resolvePath(arguments.value(QStringLiteral("path")).toString())
                                 : m_root;
        if (path.isEmpty()) {
            text = QStringLiteral("Path is outside the workspace");
            *isError = true;
        } else {
            const int maxDepth = qBound(1, arguments.value(QStringLiteral("depth")).toInt(4), 12);
            QStringList lines;
            const std::function<void(const QDir&, int)> visit = [&](const QDir& directory, int depth) {
                if (lines.size() >= 2000) {
                    return;
                }
                const QFileInfoList entries = directory.entryInfoList(
                    QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name);
                for (const QFileInfo& entry : entries) {
                    if (lines.size() >= 2000) {
                        return;
                    }
                    const QString relative = relativePath(m_root, entry.absoluteFilePath());
                    if (isIgnoredPath(relative)) {
                        continue;
                    }
                    lines.append(relative + (entry.isDir() ? QStringLiteral("/") : QString()));
                    if (entry.isDir() && depth < maxDepth) {
                        visit(QDir(entry.absoluteFilePath()), depth + 1);
                    }
                }
            };
            visit(QDir(path), 1);
            text = lines.join(QLatin1Char('\n'));
        }
    } else if (name == QStringLiteral("search_text") || name == QStringLiteral("search_regex")) {
        const QString query = arguments.value(QStringLiteral("query")).toString();
        const QString path = arguments.contains(QStringLiteral("path"))
                                 ? resolvePath(arguments.value(QStringLiteral("path")).toString())
                                 : m_root;
        const int maxResults = qBound(1, arguments.value(QStringLiteral("maxResults")).toInt(100), kMaxResults);

        if (query.isEmpty() || path.isEmpty()) {
            text = QStringLiteral("Invalid query or path");
            *isError = true;
        } else {
            QRegularExpression regex;
            if (name == QStringLiteral("search_regex")) {
                regex = QRegularExpression(query);
                if (!regex.isValid()) {
                    text = QStringLiteral("Invalid regular expression: %1").arg(regex.errorString());
                    *isError = true;
                }
            }

            if (text.isEmpty()) {
                QStringList results;
                QDirIterator iterator(path, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
                while (iterator.hasNext() && results.size() < maxResults) {
                    const QString filePath = iterator.next();
                    const QString relative = relativePath(m_root, filePath);
                    if (isIgnoredPath(relative)) {
                        continue;
                    }

                    QFile file(filePath);
                    if (!file.open(QIODevice::ReadOnly) || file.size() > kMaxReadBytes) {
                        continue;
                    }
                    const QByteArray data = file.readAll();
                    if (binaryData(data)) {
                        continue;
                    }

                    const QStringList lines = QString::fromUtf8(data).split(QLatin1Char('\n'));
                    for (int line = 0; line < lines.size() && results.size() < maxResults; ++line) {
                        const bool match = name == QStringLiteral("search_regex")
                                               ? regex.match(lines.at(line)).hasMatch()
                                               : lines.at(line).contains(query);
                        if (match) {
                            results.append(
                                QStringLiteral("%1:%2: %3").arg(relative).arg(line + 1).arg(lines.at(line).trimmed()));
                        }
                    }
                }
                text = results.isEmpty() ? QStringLiteral("No matches") : results.join(QLatin1Char('\n'));
            }
        }
    } else if (name == QStringLiteral("search_file")) {
        const QString query = arguments.value(QStringLiteral("query")).toString().toLower();
        const int maxResults = qBound(1, arguments.value(QStringLiteral("maxResults")).toInt(100), kMaxResults);

        QStringList results;
        if (!query.isEmpty()) {
            for (const QString& file : listFiles()) {
                const QString relative = relativePath(m_root, file);
                if (relative.toLower().contains(query)) {
                    results.append(relative);
                }
                if (results.size() >= maxResults) {
                    break;
                }
            }
        }
        text = results.isEmpty() ? QStringLiteral("No matching files") : results.join(QLatin1Char('\n'));
    } else if (name == QStringLiteral("create_new_file")) {
        const QString path = resolvePath(arguments.value(QStringLiteral("path")).toString());
        if (path.isEmpty()) {
            text = QStringLiteral("Path is outside the workspace");
            *isError = true;
        } else {
            QDir().mkpath(QFileInfo(path).absolutePath());
            QFile file(path);
            if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
                text = QStringLiteral("Cannot create file: %1").arg(path);
                *isError = true;
            } else {
                file.write(arguments.value(QStringLiteral("content")).toString().toUtf8());
                text = QStringLiteral("Created %1").arg(relativePath(m_root, path));
            }
        }
    } else if (name == QStringLiteral("git_status") || name == QStringLiteral("git_diff")) {
        QStringList gitArguments{QStringLiteral("-C"), m_root};
        if (name == QStringLiteral("git_status")) {
            gitArguments << QStringLiteral("status") << QStringLiteral("--porcelain=v2") << QStringLiteral("--branch");
        } else {
            gitArguments << QStringLiteral("diff") << QStringLiteral("--no-color");
            if (arguments.value(QStringLiteral("staged")).toBool()) {
                gitArguments << QStringLiteral("--cached");
            }
            const QString path = arguments.value(QStringLiteral("path")).toString();
            if (!path.isEmpty()) {
                gitArguments << QStringLiteral("--") << path;
            }
        }

        QProcess process;
        process.start(QStringLiteral("git"), gitArguments);
        if (!process.waitForFinished(5000)) {
            process.kill();
            text = QStringLiteral("git timed out");
            *isError = true;
        } else {
            text = QString::fromUtf8(process.readAllStandardOutput() + process.readAllStandardError());
            if (text.isEmpty()) {
                text = QStringLiteral("(no output)");
            }
            *isError = process.exitCode() != 0;
        }
    } else {
        text = QStringLiteral("Unknown tool: %1").arg(name);
        *isError = true;
    }

    QJsonObject result{
        {QStringLiteral("content"),
         QJsonArray{QJsonObject{{QStringLiteral("type"), QStringLiteral("text")}, {QStringLiteral("text"), text}}}},
    };
    if (*isError) {
        result.insert(QStringLiteral("isError"), true);
    }
    return result;
}

QString McpWorkspace::resolvePath(const QString& path) const
{
    if (m_root.isEmpty()) {
        return {};
    }

    const QString root = QFileInfo(m_root).canonicalFilePath();
    if (root.isEmpty()) {
        return {};
    }

    const QString candidate =
        path.isEmpty() ? root : (QFileInfo(path).isAbsolute() ? path : root + QLatin1Char('/') + path);
    QString canonical = QFileInfo(candidate).canonicalFilePath();
    if (canonical.isEmpty()) {
        canonical = QDir::cleanPath(QFileInfo(candidate).absoluteFilePath());
    }

    // Qt paths use '/' even on Windows, where canonical paths may also differ in drive-letter case.
    const QString normalizedRoot = QDir::fromNativeSeparators(root);
    const QString normalizedCanonical = QDir::fromNativeSeparators(canonical);
#ifdef Q_OS_WIN
    constexpr Qt::CaseSensitivity kPathCase = Qt::CaseInsensitive;
#else
    constexpr Qt::CaseSensitivity kPathCase = Qt::CaseSensitive;
#endif
    if (normalizedCanonical.compare(normalizedRoot, kPathCase) == 0 ||
        normalizedCanonical.startsWith(normalizedRoot + QLatin1Char('/'), kPathCase)) {
        return canonical;
    }
    return {};
}

QStringList McpWorkspace::listFiles() const
{
    QStringList files;
    QDirIterator iterator(m_root, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        const QString path = iterator.next();
        if (!isIgnoredPath(relativePath(m_root, path))) {
            files.append(path);
        }
    }
    return files;
}

} // namespace loom
