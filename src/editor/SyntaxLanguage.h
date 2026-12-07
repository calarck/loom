// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "tree_sitter/api.h"

#include <QHash>
#include <QString>
#include <QVector>

#include <memory>

namespace loom {

enum class TokenKind
{
    Keyword,
    String,
    Comment,
    Number,
    Type,
    Function,
    Variable,
    Constant,
    Operator,
    Punctuation,
    Preprocessor,
    Property,
    Namespace,
    Label,
    Builtin,
    Count,
};

struct SyntaxSpan
{
    int start = 0;
    int length = 0;
    TokenKind kind = TokenKind::Variable;
};

struct SyntaxLanguage
{
    QString id;
    const TSLanguage* language = nullptr;
    TSQuery* query = nullptr;
    QVector<int> captureKinds;

    SyntaxLanguage() = default;
    ~SyntaxLanguage();
    SyntaxLanguage(const SyntaxLanguage&) = delete;
    SyntaxLanguage& operator=(const SyntaxLanguage&) = delete;
};

class SyntaxRegistry
{
public:
    static SyntaxRegistry& instance();

    SyntaxLanguage* languageForPath(const QString& path);
    SyntaxLanguage* languageById(const QString& id);

private:
    SyntaxRegistry() = default;
    ~SyntaxRegistry();

    SyntaxLanguage* load(const QString& id);

    QHash<QString, std::shared_ptr<SyntaxLanguage>> m_languages;
};

} // namespace loom
