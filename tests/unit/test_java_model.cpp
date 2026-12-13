// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "java/ClassFile.h"
#include "java/JavaIndex.h"
#include "java/JavaProject.h"
#include "java/JavaSourceFile.h"
#include "java/ZipArchive.h"

#include <QDir>
#include <QFile>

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

const MemberInfo* findMember(const QVector<MemberInfo>& members, const QString& name)
{
    for (const MemberInfo& member : members) {
        if (member.name == name) {
            return &member;
        }
    }
    return nullptr;
}

} // namespace

TEST_CASE("zip archive reads jar entries")
{
    ZipArchive zip(fixture(QStringLiteral("java/fixture.jar")));
    QString error;
    REQUIRE(zip.open(&error));
    CHECK(zip.contains(QStringLiteral("com/example/api/Greeter.class")));

    const QByteArray bytes = zip.read(QStringLiteral("com/example/api/Greeter.class"), &error);
    REQUIRE(bytes.size() > 8);
    CHECK(quint8(bytes[0]) == 0xCA);
    CHECK(quint8(bytes[1]) == 0xFE);

    CHECK(zip.read(QStringLiteral("missing/Entry.class")).isEmpty());
}

TEST_CASE("class file parser exposes name, supertypes and members")
{
    ZipArchive zip(fixture(QStringLiteral("java/fixture.jar")));
    REQUIRE(zip.open());

    const auto parsed = parseClassFile(zip.read(QStringLiteral("com/example/impl/EnglishGreeter.class")));
    REQUIRE(parsed.has_value());
    CHECK(parsed->dottedName() == QStringLiteral("com.example.impl.EnglishGreeter"));
    CHECK(parsed->superName == QStringLiteral("java/lang/Object"));
    REQUIRE(parsed->interfaces.size() == 1);
    CHECK(parsed->interfaces.first() == QStringLiteral("com/example/api/Greeter"));
    CHECK(parsed->sourceFile == QStringLiteral("EnglishGreeter.java"));

    const MemberInfo* greet = findMember(parsed->methods, QStringLiteral("greet"));
    REQUIRE(greet != nullptr);
    CHECK(greet->descriptor == QStringLiteral("(Ljava/lang/String;)Ljava/lang/String;"));
    CHECK(findMember(parsed->fields, QStringLiteral("prefix")) != nullptr);
}

TEST_CASE("java source parser extracts package, imports and members")
{
    const QString text = readText(fixture(QStringLiteral("java/fixture-src/com/example/app/Main.java")));
    REQUIRE(!text.isEmpty());

    JavaSourceFile source = JavaSourceFile::parse(text);
    REQUIRE(source.isValid());
    CHECK(source.packageName() == QStringLiteral("com.example.app"));
    REQUIRE(source.imports().size() == 2);
    CHECK(source.imports().first().name == QStringLiteral("com.example.api.Greeter"));

    REQUIRE(source.types().size() == 1);
    const TypeDecl& mainType = source.types().first();
    CHECK(mainType.name == QStringLiteral("Main"));

    bool hasMain = false;
    for (const MemberDecl& member : mainType.members) {
        if (member.name == QStringLiteral("main") && member.kind == DeclKind::Method) {
            hasMain = true;
        }
    }
    CHECK(hasMain);

    const int offset = text.indexOf(QStringLiteral("EnglishGreeter"));
    REQUIRE(offset > 0);
    const TSNode node = source.nodeAt(offset);
    CHECK(source.nodeText(node) == QStringLiteral("EnglishGreeter"));
}

TEST_CASE("java index prefers source files and resolves archive sources")
{
    JavaIndex index;
    index.addSourceRoot(fixture(QStringLiteral("java/fixture-src")));
    index.addArchive(fixture(QStringLiteral("java/fixture.jar")));

    const auto greeter = index.findType(QStringLiteral("com.example.api.Greeter"));
    REQUIRE(greeter.has_value());
    CHECK(greeter->isSourceFile());
    CHECK(greeter->sourcePath.endsWith(QStringLiteral("Greeter.java")));

    JavaIndex jarOnly;
    jarOnly.addArchive(fixture(QStringLiteral("java/fixture-nosrc.jar")));
    const auto fromJar = jarOnly.findType(QStringLiteral("com.example.api.Greeter"));
    REQUIRE(fromJar.has_value());
    CHECK(!fromJar->isSourceFile());
    CHECK(fromJar->archiveEntry == QStringLiteral("com/example/api/Greeter.class"));
    CHECK(!fromJar->hasSource());

    JavaIndex withSources;
    withSources.addArchive(fixture(QStringLiteral("java/fixture.jar")));
    const auto attached = withSources.findType(QStringLiteral("com.example.api.Greeter"));
    REQUIRE(attached.has_value());
    CHECK(attached->hasSource());
    CHECK(attached->sourceEntry == QStringLiteral("com/example/api/Greeter.java"));
    CHECK(withSources.readSource(*attached).contains(QStringLiteral("interface Greeter")));
}

TEST_CASE("maven project discovery finds root and source roots")
{
    const QString file = fixture(QStringLiteral("java/maven-demo/src/main/java/com/example/demo/Demo.java"));
    const auto project = discoverJavaProject(file);
    REQUIRE(project.has_value());
    CHECK(project->buildTool == QStringLiteral("maven"));
    CHECK(QDir::cleanPath(project->rootPath) == QDir::cleanPath(fixture(QStringLiteral("java/maven-demo"))));
    CHECK(project->sourceRoots.contains(QDir::cleanPath(fixture(QStringLiteral("java/maven-demo/src/main/java")))));
}
