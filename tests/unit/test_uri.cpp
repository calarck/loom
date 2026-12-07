// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "lsp/Uri.h"

#include <QDir>

#include <catch2/catch_test_macros.hpp>

using namespace loom;

TEST_CASE("file uri round trip")
{
    const QString path = QDir::temp().filePath(QStringLiteral("loom test/\u6587\u4ef6.py"));
    REQUIRE(uriToPath(pathToUri(path)) == path);
}
