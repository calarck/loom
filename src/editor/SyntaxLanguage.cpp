// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "editor/SyntaxLanguage.h"

#include "core/LanguageDetector.h"

#include <QDebug>
#include <QFile>
#include <QFileInfo>

extern "C" const TSLanguage* tree_sitter_cpp(void);
extern "C" const TSLanguage* tree_sitter_java(void);
extern "C" const TSLanguage* tree_sitter_javascript(void);
extern "C" const TSLanguage* tree_sitter_python(void);

namespace {

const TSLanguage* grammarForId(const QString& id)
{
    if (id == QStringLiteral("cpp")) {
        return tree_sitter_cpp();
    }
    if (id == QStringLiteral("python")) {
        return tree_sitter_python();
    }
    if (id == QStringLiteral("javascript")) {
        return tree_sitter_javascript();
    }
    if (id == QStringLiteral("java")) {
        return tree_sitter_java();
    }
    return nullptr;
}

int captureKind(const QString& captureName)
{
    const QString head = captureName.section(QLatin1Char('.'), 0, 0);

    if (head == QStringLiteral("keyword")) {
        return int(loom::TokenKind::Keyword);
    }
    if (head == QStringLiteral("string") || head == QStringLiteral("escape")) {
        return int(loom::TokenKind::String);
    }
    if (head == QStringLiteral("comment")) {
        return int(loom::TokenKind::Comment);
    }
    if (head == QStringLiteral("number") || head == QStringLiteral("float")) {
        return int(loom::TokenKind::Number);
    }
    if (head == QStringLiteral("type") || head == QStringLiteral("constructor")) {
        return int(loom::TokenKind::Type);
    }
    if (head == QStringLiteral("function") || head == QStringLiteral("method")) {
        return int(loom::TokenKind::Function);
    }
    if (head == QStringLiteral("variable") || head == QStringLiteral("parameter")) {
        return int(loom::TokenKind::Variable);
    }
    if (head == QStringLiteral("constant") || head == QStringLiteral("boolean")) {
        return int(loom::TokenKind::Constant);
    }
    if (head == QStringLiteral("operator")) {
        return int(loom::TokenKind::Operator);
    }
    if (head == QStringLiteral("punctuation") || head == QStringLiteral("delimiter")) {
        return int(loom::TokenKind::Punctuation);
    }
    if (head == QStringLiteral("preproc") || head == QStringLiteral("preprocessor")) {
        return int(loom::TokenKind::Preprocessor);
    }
    if (head == QStringLiteral("property") || head == QStringLiteral("field")) {
        return int(loom::TokenKind::Property);
    }
    if (head == QStringLiteral("namespace") || head == QStringLiteral("module")) {
        return int(loom::TokenKind::Namespace);
    }
    if (head == QStringLiteral("label")) {
        return int(loom::TokenKind::Label);
    }
    if (head == QStringLiteral("builtin")) {
        return int(loom::TokenKind::Builtin);
    }

    return -1;
}

} // namespace

namespace loom {

SyntaxLanguage::~SyntaxLanguage()
{
    if (query) {
        ts_query_delete(query);
    }
}

SyntaxRegistry& SyntaxRegistry::instance()
{
    static SyntaxRegistry registry;
    return registry;
}

SyntaxRegistry::~SyntaxRegistry() = default;

SyntaxLanguage* SyntaxRegistry::languageForPath(const QString& path)
{
    const QString id = syntaxLanguageIdForPath(path);
    return id.isEmpty() ? nullptr : languageById(id);
}

SyntaxLanguage* SyntaxRegistry::languageById(const QString& id) { return load(id); }

SyntaxLanguage* SyntaxRegistry::load(const QString& id)
{
    auto existing = m_languages.find(id);
    if (existing != m_languages.end()) {
        return existing->get();
    }

    const TSLanguage* grammar = grammarForId(id);
    if (!grammar) {
        return nullptr;
    }

    QFile queryFile(QStringLiteral(":/syntax/%1/highlights.scm").arg(id));
    if (!queryFile.open(QIODevice::ReadOnly)) {
        qWarning() << "Tree-sitter highlight query missing for" << id;
        return nullptr;
    }
    const QByteArray source = queryFile.readAll();

    uint32_t errorOffset = 0;
    TSQueryError errorType = TSQueryErrorNone;
    TSQuery* query = ts_query_new(grammar, source.constData(), uint32_t(source.size()), &errorOffset, &errorType);
    if (!query) {
        qWarning().noquote() << "Tree-sitter query failed for" << id << "at byte" << errorOffset << "error code"
                             << int(errorType) << "near:" << source.mid(qMax(0, int(errorOffset) - 40), 80);
        return nullptr;
    }

    auto language = std::make_shared<SyntaxLanguage>();
    language->id = id;
    language->language = grammar;
    language->query = query;

    const uint32_t captureCount = ts_query_capture_count(query);
    language->captureKinds.resize(int(captureCount));
    for (uint32_t i = 0; i < captureCount; ++i) {
        uint32_t length = 0;
        const char* name = ts_query_capture_name_for_id(query, i, &length);
        language->captureKinds[int(i)] = captureKind(QString::fromUtf8(name, int(length)));
    }

    SyntaxLanguage* raw = language.get();
    m_languages.insert(id, std::move(language));
    return raw;
}

} // namespace loom
