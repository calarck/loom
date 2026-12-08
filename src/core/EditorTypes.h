// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QHash>
#include <QString>
#include <QVector>

namespace loom {

enum class DiagnosticSeverity
{
    Error = 1,
    Warning = 2,
    Information = 3,
    Hint = 4,
};

struct Diagnostic
{
    int startLine = 0;
    int startColumn = 0;
    int endLine = 0;
    int endColumn = 0;
    DiagnosticSeverity severity = DiagnosticSeverity::Error;
    QString message;
    QString source;
    QString code;
};

struct CompletionItem
{
    QString label;
    QString detail;
    QString documentation;
    QString insertText;
    int replaceStartLine = -1;
    int replaceStartColumn = -1;
    int replaceEndLine = -1;
    int replaceEndColumn = -1;
};

struct SourceLocation
{
    QString path;
    int line = 0;
    int column = 0;
};

struct DocumentSymbol
{
    QString name;
    QString kind;
    int line = 0;
    int column = 0;
    QVector<DocumentSymbol> children;
};

struct WorkspaceSymbol
{
    QString name;
    QString kind;
    SourceLocation location;
};

struct TextEdit
{
    int startLine = 0;
    int startColumn = 0;
    int endLine = 0;
    int endColumn = 0;
    QString newText;
};

struct WorkspaceEdit
{
    QHash<QString, QVector<TextEdit>> changes;
};

struct CodeAction
{
    QString title;
    QString kind;
    WorkspaceEdit edit;
};

} // namespace loom
