// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "java/JavaIndex.h"
#include "java/JavaNavigator.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>

#include <catch2/catch_test_macros.hpp>

using namespace loom::java;

namespace {

QString fixture(const QString& relative) { return QDir(QStringLiteral(TEST_FIXTURE_DIR)).filePath(relative); }

QString readText(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QString::fromUtf8(file.readAll());
}

QPair<int, int> positionOf(const QString& text, int offset)
{
    const int lineStart = text.lastIndexOf(QLatin1Char('\n'), offset - 1) + 1;
    return {text.left(offset).count(QLatin1Char('\n')), offset - lineStart};
}

Location findAt(JavaNavigator& navigator, const QString& path, const QString& text, int offset)
{
    const QPair<int, int> position = positionOf(text, offset);
    return navigator.findDefinition(path, text, position.first, position.second);
}

} // namespace

TEST_CASE("definition follows imports and interface methods in a source project")
{
    JavaIndex index;
    index.addSourceRoot(fixture(QStringLiteral("java/fixture-src")));
    JavaNavigator navigator(&index);

    const QString path = fixture(QStringLiteral("java/fixture-src/com/example/app/Main.java"));
    const QString text = readText(path);
    REQUIRE(!text.isEmpty());

    const int typeOffset = text.lastIndexOf(QStringLiteral("EnglishGreeter"));
    REQUIRE(typeOffset > 0);
    Location typeLocation = findAt(navigator, path, text, typeOffset);
    REQUIRE(typeLocation.isValid());
    CHECK(typeLocation.path.endsWith(QStringLiteral("EnglishGreeter.java")));
    CHECK(typeLocation.line == 4);

    const int methodOffset = text.indexOf(QStringLiteral(".greet(")) + 1;
    REQUIRE(methodOffset > 0);
    Location methodLocation = findAt(navigator, path, text, methodOffset);
    REQUIRE(methodLocation.isValid());
    CHECK(methodLocation.path.endsWith(QStringLiteral("Greeter.java")));
    CHECK(methodLocation.line == 3);
    CHECK(methodLocation.column == 11);
}

TEST_CASE("definition jumps into attached source jars")
{
    JavaIndex index;
    index.addArchive(fixture(QStringLiteral("java/fixture.jar")));
    JavaNavigator navigator(&index);

    const QString path = fixture(QStringLiteral("java/fixture-src/com/example/app/Main.java"));
    const QString text = readText(path);
    const int methodOffset = text.indexOf(QStringLiteral(".greet(")) + 1;
    REQUIRE(methodOffset > 0);

    const Location location = findAt(navigator, path, text, methodOffset);
    REQUIRE(location.isValid());
    CHECK(location.path.endsWith(QStringLiteral("fixture-sources.jar")));
    CHECK(location.entry == QStringLiteral("com/example/api/Greeter.java"));
    CHECK(location.line == 3);
}

TEST_CASE("definition falls back to the class entry when no source exists")
{
    JavaIndex index;
    index.addArchive(fixture(QStringLiteral("java/fixture-nosrc.jar")));
    JavaNavigator navigator(&index);

    const QString path = fixture(QStringLiteral("java/fixture-src/com/example/app/Main.java"));
    const QString text = readText(path);
    const int methodOffset = text.indexOf(QStringLiteral(".greet(")) + 1;
    REQUIRE(methodOffset > 0);

    const Location location = findAt(navigator, path, text, methodOffset);
    REQUIRE(location.isValid());
    CHECK(location.path.endsWith(QStringLiteral("fixture-nosrc.jar")));
    CHECK(location.entry == QStringLiteral("com/example/api/Greeter.class"));
}

TEST_CASE("implementations follow the subtype graph")
{
    JavaIndex index;
    index.addSourceRoot(fixture(QStringLiteral("java/fixture-src")));
    index.finalize();
    JavaNavigator navigator(&index);

    const QString path = fixture(QStringLiteral("java/fixture-src/com/example/app/Main.java"));
    const QString text = readText(path);
    const int offset = text.indexOf(QStringLiteral("Greeter greeter"));
    REQUIRE(offset > 0);
    const QPair<int, int> position = positionOf(text, offset);

    const QVector<Location> locations = navigator.findImplementations(path, text, position.first, position.second);
    REQUIRE(locations.size() == 1);
    CHECK(locations.first().path.endsWith(QStringLiteral("EnglishGreeter.java")));
    CHECK(locations.first().line == 4);
}

TEST_CASE("method implementations resolve to the override")
{
    JavaIndex index;
    index.addSourceRoot(fixture(QStringLiteral("java/fixture-src")));
    index.finalize();
    JavaNavigator navigator(&index);

    const QString path = fixture(QStringLiteral("java/fixture-src/com/example/app/Main.java"));
    const QString text = readText(path);
    const int offset = text.indexOf(QStringLiteral(".greet(")) + 1;
    REQUIRE(offset > 0);
    const QPair<int, int> position = positionOf(text, offset);

    const QVector<Location> implementations =
        navigator.findImplementations(path, text, position.first, position.second);
    REQUIRE(implementations.size() == 1);
    CHECK(implementations.first().path.endsWith(QStringLiteral("EnglishGreeter.java")));
    CHECK(implementations.first().line == 8);
}

TEST_CASE("lombok generated accessors resolve to their fields")
{
    JavaIndex index;
    index.addSourceRoot(fixture(QStringLiteral("java/fixture-src")));
    index.finalize();
    JavaNavigator navigator(&index);

    const QString path = fixture(QStringLiteral("java/fixture-src/com/example/lombok/Person.java"));
    const QString text = readText(path);
    const int offset = text.indexOf(QStringLiteral("getName()"));
    REQUIRE(offset > 0);

    const Location location = findAt(navigator, path, text, offset);
    REQUIRE(location.isValid());
    CHECK(location.path == path);
    CHECK(location.line == 6);
}

TEST_CASE("spring beans are found for injected types and bean methods")
{
    JavaIndex index;
    index.addSourceRoot(fixture(QStringLiteral("java/fixture-src")));
    index.finalize();
    JavaNavigator navigator(&index);

    const QString path = fixture(QStringLiteral("java/fixture-src/com/example/spring/UserController.java"));
    const QString text = readText(path);
    const int offset = text.indexOf(QStringLiteral("UserService"));
    REQUIRE(offset > 0);
    const QPair<int, int> position = positionOf(text, offset);

    const QVector<Location> beans = navigator.findSpringBeans(path, text, position.first, position.second);
    REQUIRE(beans.size() == 2);

    bool hasImplementation = false;
    bool hasBeanMethod = false;
    for (const Location& bean : beans) {
        hasImplementation = hasImplementation || bean.path.endsWith(QStringLiteral("UserServiceImpl.java"));
        hasBeanMethod = hasBeanMethod || bean.path.endsWith(QStringLiteral("AppConfig.java"));
    }
    CHECK(hasImplementation);
    CHECK(hasBeanMethod);
}

TEST_CASE("member calls on class fields resolve through the field type")
{
    JavaIndex index;
    index.addSourceRoot(fixture(QStringLiteral("java/fixture-src")));
    JavaNavigator navigator(&index);

    const QString path = fixture(QStringLiteral("java/fixture-src/com/example/app/FieldUser.java"));
    const QString text = readText(path);
    const int offset = text.indexOf(QStringLiteral(".greet(")) + 1;
    REQUIRE(offset > 0);

    const Location location = findAt(navigator, path, text, offset);
    REQUIRE(location.isValid());
    CHECK(location.path.endsWith(QStringLiteral("Greeter.java")));
    CHECK(location.line == 3);
}

TEST_CASE("references find call sites across the project")
{
    JavaIndex index;
    index.addSourceRoot(fixture(QStringLiteral("java/fixture-src")));
    index.finalize();
    JavaNavigator navigator(&index);

    const QString path = fixture(QStringLiteral("java/fixture-src/com/example/api/Greeter.java"));
    const QString text = readText(path);
    const int offset = text.indexOf(QStringLiteral("greet"));
    REQUIRE(offset > 0);
    const QPair<int, int> position = positionOf(text, offset);

    const QVector<Location> locations = navigator.findReferences(path, text, position.first, position.second);
    REQUIRE(locations.size() == 2);
    QSet<QString> files;
    for (const Location& location : locations) {
        files.insert(QFileInfo(location.path).fileName());
    }
    CHECK(files.contains(QStringLiteral("Main.java")));
    CHECK(files.contains(QStringLiteral("FieldUser.java")));
}

TEST_CASE("navigation targets combine the definition and the references")
{
    JavaIndex index;
    index.addSourceRoot(fixture(QStringLiteral("java/fixture-src")));
    index.finalize();
    JavaNavigator navigator(&index);

    const QString path = fixture(QStringLiteral("java/fixture-src/com/example/app/Main.java"));
    const QString text = readText(path);
    const int offset = text.indexOf(QStringLiteral(".greet(")) + 1;
    REQUIRE(offset > 0);
    const QPair<int, int> position = positionOf(text, offset);

    const QVector<Location> targets = navigator.findNavigationTargets(path, text, position.first, position.second);
    REQUIRE(targets.size() == 3);
    CHECK(targets.first().path.endsWith(QStringLiteral("Greeter.java")));
    CHECK(targets[1].path.endsWith(QStringLiteral("EnglishGreeter.java")));
    CHECK(targets.last().path.endsWith(QStringLiteral("FieldUser.java")));
}

TEST_CASE("definition on a variable usage returns its declaration")
{
    JavaIndex index;
    index.addSourceRoot(fixture(QStringLiteral("java/fixture-src")));
    JavaNavigator navigator(&index);

    const QString path = fixture(QStringLiteral("java/fixture-src/com/example/app/Main.java"));
    const QString text = readText(path);
    const int usageOffset = text.indexOf(QStringLiteral("greeter.greet"));
    REQUIRE(usageOffset > 0);

    const Location location = findAt(navigator, path, text, usageOffset);
    REQUIRE(location.isValid());
    CHECK(location.path == path);
    CHECK(location.line == 7);
}
