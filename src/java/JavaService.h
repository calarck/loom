// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "java/JavaIndex.h"
#include "java/JavaTypes.h"

#include <QFutureWatcher>
#include <QObject>
#include <QString>

#include <memory>

namespace loom::java {

// Owns the background Java index for the open project and answers
// navigation requests on the UI thread.
class JavaService : public QObject
{
    Q_OBJECT

public:
    explicit JavaService(QObject* parent = nullptr);
    ~JavaService() override;

    void setProjectRoot(const QString& root);
    QString projectRoot() const;
    bool isIndexReady() const;

    Location findDefinition(const QString& path, const QString& text, int line, int character);
    QVector<Location> findImplementations(const QString& path, const QString& text, int line, int character);
    QVector<Location> findSpringBeans(const QString& path, const QString& text, int line, int character);
    QString readSource(const Location& location, QString* error = nullptr) const;

    // Scans the project sources in the background and reports every use of
    // the symbol under the cursor.
    void requestReferences(const QString& path, const QString& text, int line, int character);

    // Collects the definition and all references in the background so the UI
    // can let the user pick a target.
    void requestNavigationTargets(const QString& path, const QString& text, int line, int character);

    // Decompiles a class entry into targetPath in the background. Emits
    // decompiled() when the file is ready (or when a class outline was
    // written instead).
    void decompile(const Location& location, const QString& targetPath);

signals:
    void indexReady(int typeCount);
    void statusChanged(const QString& status);
    void decompiled(const QString& targetPath, bool success, const QString& message);
    void referencesFound(const QString& path, const QVector<Location>& locations);
    void navigationTargetsReady(const QString& path, const QVector<Location>& locations);

private:
    struct IndexResult
    {
        std::shared_ptr<JavaIndex> index;
        QString status;
    };

    struct ReferenceResult
    {
        QString path;
        QVector<Location> locations;
    };

    struct NavigationResult
    {
        QString path;
        QVector<Location> locations;
    };

    IndexResult buildIndex(const QString& root) const;
    static QString classpathFile(const QString& root);
    static QStringList classpathFromMaven(const QString& root, const QString& pomPath);
    static QString ensureCfrArchive();
    QString classOutline(const Location& location) const;

    QString m_projectRoot;
    std::shared_ptr<JavaIndex> m_index;
    QVector<QFutureWatcher<IndexResult>*> m_watchers;
    QFutureWatcher<ReferenceResult>* m_referenceWatcher = nullptr;
    QFutureWatcher<NavigationResult>* m_navigationWatcher = nullptr;
    quint64 m_generation = 0;
};

} // namespace loom::java
