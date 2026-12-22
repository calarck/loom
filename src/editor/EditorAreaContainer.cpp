// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "editor/EditorAreaContainer.h"

#include "editor/CodeEditor.h"

#include <QApplication>
#include <QFileInfo>
#include <QSet>

namespace loom {

EditorAreaContainer::EditorAreaContainer(QWidget* parent) : QSplitter(parent)
{
    setChildrenCollapsible(false);
    setHandleWidth(6);

    connect(qApp, &QApplication::focusChanged, this, [this](QWidget*, QWidget* now) {
        if (!now) {
            return;
        }
        for (EditorArea* area : m_areas) {
            if (area == now || area->isAncestorOf(now)) {
                setActiveArea(area);
                break;
            }
        }
    });

    createArea();
}

EditorArea* EditorAreaContainer::activeArea() const { return m_activeArea; }

int EditorAreaContainer::areaCount() const { return m_areas.size(); }

void EditorAreaContainer::split(Qt::Orientation orientation)
{
    if (m_areas.size() == 1) {
        setOrientation(orientation);
    }

    EditorArea* area = createArea();
    area->newDocument();
    setSizes(QList<int>(m_areas.size(), 1));
    area->setFocus();
}

void EditorAreaContainer::closeActiveSplit()
{
    if (m_areas.size() <= 1 || !m_activeArea) {
        return;
    }
    if (!m_activeArea->maybeSaveAll()) {
        return;
    }

    EditorArea* closing = m_activeArea;
    m_areas.removeAll(closing);
    closing->setParent(nullptr);
    closing->deleteLater();

    m_activeArea = m_areas.isEmpty() ? nullptr : m_areas.last();
    emit currentDocumentChanged();
}

CodeEditor* EditorAreaContainer::currentEditor() const
{
    return m_activeArea ? m_activeArea->currentEditor() : nullptr;
}

QString EditorAreaContainer::currentPath() const { return m_activeArea ? m_activeArea->currentPath() : QString(); }

QString EditorAreaContainer::currentLineEnding() const
{
    return m_activeArea ? m_activeArea->currentLineEnding() : QStringLiteral("LF");
}

bool EditorAreaContainer::currentIsLargeFile() const { return m_activeArea && m_activeArea->currentIsLargeFile(); }

QString EditorAreaContainer::currentEncoding() const
{
    return m_activeArea ? m_activeArea->currentEncoding() : QStringLiteral("UTF-8");
}

void EditorAreaContainer::setCurrentEncoding(const QString& encoding, bool bom)
{
    if (m_activeArea) {
        m_activeArea->setCurrentEncoding(encoding, bom);
    }
}

QString EditorAreaContainer::currentTabText() const
{
    return m_activeArea ? m_activeArea->tabText(m_activeArea->currentIndex()) : QString();
}

CodeEditor* EditorAreaContainer::newDocument() { return m_activeArea ? m_activeArea->newDocument() : nullptr; }

CodeEditor* EditorAreaContainer::openFile(const QString& path, QString* errorMessage)
{
    const QString absolute = QFileInfo(path).absoluteFilePath();
    for (EditorArea* area : m_areas) {
        if (area->activatePath(absolute)) {
            setActiveArea(area);
            return area->currentEditor();
        }
    }
    return m_activeArea ? m_activeArea->openFile(path, errorMessage) : nullptr;
}

int EditorAreaContainer::openWidgetTab(QWidget* page, const QString& title)
{
    return m_activeArea ? m_activeArea->openWidgetTab(page, title) : -1;
}

bool EditorAreaContainer::saveCurrent() { return m_activeArea && m_activeArea->saveCurrent(); }

bool EditorAreaContainer::saveCurrentAs() { return m_activeArea && m_activeArea->saveCurrentAs(); }

bool EditorAreaContainer::maybeSaveAll()
{
    for (EditorArea* area : m_areas) {
        if (!area->maybeSaveAll()) {
            return false;
        }
    }
    return true;
}

bool EditorAreaContainer::closeAll()
{
    for (EditorArea* area : m_areas) {
        if (!area->closeAll()) {
            return false;
        }
    }
    return true;
}

void EditorAreaContainer::refreshSyntaxThemes()
{
    for (EditorArea* area : m_areas) {
        area->refreshSyntaxThemes();
    }
}

void EditorAreaContainer::applyDiagnostics(const QString& path, const QVector<Diagnostic>& diagnostics)
{
    for (EditorArea* area : m_areas) {
        area->applyDiagnostics(path, diagnostics);
    }
}

bool EditorAreaContainer::applyWorkspaceEdit(const WorkspaceEdit& edit)
{
    QHash<EditorArea*, WorkspaceEdit> byArea;
    for (auto it = edit.changes.cbegin(); it != edit.changes.cend(); ++it) {
        EditorArea* target = nullptr;
        for (EditorArea* area : m_areas) {
            if (area->openPaths().contains(it.key())) {
                target = area;
                break;
            }
        }
        if (!target) {
            target = m_activeArea;
        }
        if (target) {
            byArea[target].changes.insert(it.key(), it.value());
        }
    }

    bool ok = true;
    for (auto it = byArea.begin(); it != byArea.end(); ++it) {
        if (!it.key()->applyWorkspaceEdit(it.value())) {
            ok = false;
        }
    }
    return ok;
}

void EditorAreaContainer::applyEditorSettings(const QString& fontFamily, int fontSize, int tabSize)
{
    for (EditorArea* area : m_areas) {
        area->applyEditorSettings(fontFamily, fontSize, tabSize);
    }
}

void EditorAreaContainer::refreshLanguageModes()
{
    for (EditorArea* area : m_areas) {
        area->refreshLanguageModes();
    }
}

void EditorAreaContainer::showWelcome(const QStringList& recentProjects)
{
    if (m_activeArea) {
        m_activeArea->showWelcome(recentProjects);
    }
}

void EditorAreaContainer::applyGitGutterBase(const QString& path, bool inRepository, bool existsInHead,
                                             const QByteArray& data)
{
    for (EditorArea* area : m_areas) {
        area->applyGitGutterBase(path, inRepository, existsInHead, data);
    }
}

void EditorAreaContainer::refreshGitGutters()
{
    for (EditorArea* area : m_areas) {
        area->refreshGitGutters();
    }
}

QStringList EditorAreaContainer::openPaths() const
{
    QSet<QString> paths;
    for (EditorArea* area : m_areas) {
        for (const QString& path : area->openPaths()) {
            paths.insert(path);
        }
    }
    QStringList result(paths.cbegin(), paths.cend());
    result.sort();
    return result;
}

bool EditorAreaContainer::activatePath(const QString& path)
{
    for (EditorArea* area : m_areas) {
        if (area->activatePath(path)) {
            setActiveArea(area);
            return true;
        }
    }
    return false;
}

EditorArea* EditorAreaContainer::createArea()
{
    auto* area = new EditorArea(this);
    m_areas.append(area);
    addWidget(area);
    connectArea(area);
    setActiveArea(area);
    return area;
}

void EditorAreaContainer::setActiveArea(EditorArea* area)
{
    if (!area || area == m_activeArea) {
        return;
    }
    m_activeArea = area;
    emit currentDocumentChanged();
}

void EditorAreaContainer::connectArea(EditorArea* area)
{
    connect(area, &EditorArea::currentDocumentChanged, this, [this, area] {
        if (area == m_activeArea) {
            emit currentDocumentChanged();
        }
    });
    connect(area, &EditorArea::documentModified, this, &EditorAreaContainer::documentModified);
    connect(area, &EditorArea::documentOpened, this, &EditorAreaContainer::documentOpened);
    connect(area, &EditorArea::documentChanged, this, &EditorAreaContainer::documentChanged);
    connect(area, &EditorArea::documentSaved, this, &EditorAreaContainer::documentSaved);
    connect(area, &EditorArea::documentClosed, this, &EditorAreaContainer::documentClosed);
    connect(area, &EditorArea::gitGutterRequested, this, &EditorAreaContainer::gitGutterRequested);
    connect(area, &EditorArea::breakpointToggled, this, &EditorAreaContainer::breakpointToggled);
    connect(area, &EditorArea::runFileRequested, this, &EditorAreaContainer::runFileRequested);
    connect(area, &EditorArea::debugFileRequested, this, &EditorAreaContainer::debugFileRequested);
    connect(area, &EditorArea::definitionRequested, this, &EditorAreaContainer::definitionRequested);
    connect(area, &EditorArea::referencesRequested, this, &EditorAreaContainer::referencesRequested);
    connect(area, &EditorArea::addSelectionToContextRequested, this,
            &EditorAreaContainer::addSelectionToContextRequested);
    connect(area, &EditorArea::welcomeOpenProjectRequested, this, &EditorAreaContainer::welcomeOpenProjectRequested);
    connect(area, &EditorArea::welcomeRemoveRecentProjectRequested, this,
            &EditorAreaContainer::welcomeRemoveRecentProjectRequested);
    connect(area, &EditorArea::welcomeOpenFolderRequested, this, &EditorAreaContainer::welcomeOpenFolderRequested);
    connect(area, &EditorArea::welcomeNewFileRequested, this, &EditorAreaContainer::welcomeNewFileRequested);
    connect(area, &EditorArea::statusMessage, this, &EditorAreaContainer::statusMessage);
}

} // namespace loom
