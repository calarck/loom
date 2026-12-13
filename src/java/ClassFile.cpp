// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "java/ClassFile.h"

#include <QStringList>

namespace loom::java {
namespace {

constexpr quint16 kAccInterface = 0x0200;

class Reader
{
public:
    explicit Reader(const QByteArray& data) : m_data(data) {}

    bool ok() const { return m_ok; }
    int position() const { return m_position; }

    quint8 u8()
    {
        if (m_position + 1 > m_data.size()) {
            m_ok = false;
            return 0;
        }
        return quint8(m_data[m_position++]);
    }

    quint16 u16()
    {
        if (m_position + 2 > m_data.size()) {
            m_ok = false;
            return 0;
        }
        const quint16 value = quint16(quint8(m_data[m_position])) << 8 | quint16(quint8(m_data[m_position + 1]));
        m_position += 2;
        return value;
    }

    quint32 u32()
    {
        if (m_position + 4 > m_data.size()) {
            m_ok = false;
            return 0;
        }
        const quint32 value = quint32(quint8(m_data[m_position])) << 24 |
                              quint32(quint8(m_data[m_position + 1])) << 16 |
                              quint32(quint8(m_data[m_position + 2])) << 8 | quint32(quint8(m_data[m_position + 3]));
        m_position += 4;
        return value;
    }

    QByteArray bytes(int count)
    {
        if (count < 0 || m_position + count > m_data.size()) {
            m_ok = false;
            return {};
        }
        const QByteArray result = m_data.mid(m_position, count);
        m_position += count;
        return result;
    }

    void skip(int count)
    {
        if (count < 0 || m_position + count > m_data.size()) {
            m_ok = false;
            return;
        }
        m_position += count;
    }

private:
    const QByteArray& m_data;
    int m_position = 0;
    bool m_ok = true;
};

struct ConstantPoolEntry
{
    quint8 tag = 0;
    QString utf8;
    quint16 first = 0;
    quint16 second = 0;
};

bool fail(QString* error, const QString& message)
{
    if (error) {
        *error = message;
    }
    return false;
}

} // namespace

QString ParsedClass::dottedName() const
{
    QString result = name;
    result.replace(QLatin1Char('/'), QLatin1Char('.'));
    result.replace(QLatin1Char('$'), QLatin1Char('.'));
    return result;
}

bool ParsedClass::isInterface() const { return (accessFlags & kAccInterface) != 0; }

std::optional<ParsedClass> parseClassFile(const QByteArray& data, QString* error)
{
    Reader reader(data);
    if (reader.u32() != 0xCAFEBABE) {
        fail(error, QStringLiteral("Not a class file"));
        return std::nullopt;
    }
    reader.u16(); // minor version
    reader.u16(); // major version

    const quint16 poolCount = reader.u16();
    QVector<ConstantPoolEntry> pool(poolCount);
    for (int i = 1; i < poolCount && reader.ok(); ++i) {
        ConstantPoolEntry& entry = pool[i];
        entry.tag = reader.u8();
        switch (entry.tag) {
        case 1: { // Utf8
            const quint16 length = reader.u16();
            entry.utf8 = QString::fromUtf8(reader.bytes(length));
            break;
        }
        case 3:  // Integer
        case 4:  // Float
        case 9:  // Fieldref
        case 10: // Methodref
        case 11: // InterfaceMethodref
        case 12: // NameAndType
        case 17: // Dynamic
        case 18: // InvokeDynamic
            reader.u32();
            break;
        case 5: // Long
        case 6: // Double
            reader.u32();
            reader.u32();
            ++i; // takes two constant pool slots
            break;
        case 7:  // Class
        case 8:  // String
        case 16: // MethodType
        case 19: // Module
        case 20: // Package
            entry.first = reader.u16();
            break;
        case 15: // MethodHandle
            reader.u8();
            entry.first = reader.u16();
            break;
        default:
            fail(error, QStringLiteral("Unknown constant pool tag %1").arg(entry.tag));
            return std::nullopt;
        }
    }
    if (!reader.ok()) {
        fail(error, QStringLiteral("Truncated constant pool"));
        return std::nullopt;
    }

    const auto utf8At = [&pool](int index) -> QString {
        return index > 0 && index < pool.size() ? pool[index].utf8 : QString();
    };
    const auto classNameAt = [&pool, &utf8At](int index) -> QString {
        if (index <= 0 || index >= pool.size() || pool[index].tag != 7) {
            return {};
        }
        return utf8At(pool[index].first);
    };

    ParsedClass parsed;
    parsed.accessFlags = reader.u16();
    const quint16 thisClass = reader.u16();
    const quint16 superClass = reader.u16();
    parsed.name = classNameAt(thisClass);
    parsed.superName = classNameAt(superClass);

    const quint16 interfaceCount = reader.u16();
    for (quint16 i = 0; i < interfaceCount && reader.ok(); ++i) {
        parsed.interfaces.append(classNameAt(reader.u16()));
    }

    const auto readMembers = [&reader, &utf8At](QVector<MemberInfo>& members) {
        const quint16 count = reader.u16();
        for (quint16 i = 0; i < count && reader.ok(); ++i) {
            MemberInfo member;
            member.accessFlags = reader.u16();
            const quint16 nameIndex = reader.u16();
            const quint16 descriptorIndex = reader.u16();
            member.name = utf8At(nameIndex);
            member.descriptor = utf8At(descriptorIndex);

            const quint16 attributeCount = reader.u16();
            for (quint16 a = 0; a < attributeCount && reader.ok(); ++a) {
                reader.u16();
                reader.skip(int(reader.u32()));
            }
            members.append(member);
        }
    };

    readMembers(parsed.fields);
    readMembers(parsed.methods);
    if (!reader.ok()) {
        fail(error, QStringLiteral("Truncated class members"));
        return std::nullopt;
    }

    const quint16 attributeCount = reader.u16();
    for (quint16 i = 0; i < attributeCount && reader.ok(); ++i) {
        const quint16 nameIndex = reader.u16();
        const quint32 length = reader.u32();
        if (utf8At(nameIndex) == QStringLiteral("SourceFile")) {
            parsed.sourceFile = utf8At(reader.u16());
            reader.skip(int(length) - 2);
        } else {
            reader.skip(int(length));
        }
    }
    if (!reader.ok()) {
        fail(error, QStringLiteral("Truncated class attributes"));
        return std::nullopt;
    }

    if (parsed.name.isEmpty()) {
        fail(error, QStringLiteral("Class file has no name"));
        return std::nullopt;
    }
    return parsed;
}

} // namespace loom::java
