#include "protocol.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QTime>

namespace proto {

QByteArray encode(const QJsonObject &obj)
{
    QByteArray line = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    line.append('\n');
    return line;
}

QJsonObject decode(const QByteArray &line, bool *ok)
{
    QJsonParseError error {};
    const QJsonDocument doc = QJsonDocument::fromJson(line, &error);
    const bool valid = (error.error == QJsonParseError::NoError) && doc.isObject();
    if (ok)
        *ok = valid;
    return valid ? doc.object() : QJsonObject();
}

QJsonObject join(const QString &name)
{
    return {{"type", type::Join}, {"name", name}};
}

QJsonObject joinOk(const QString &name)
{
    return {{"type", type::JoinOk}, {"name", name}};
}

QJsonObject joinFail(const QString &reason)
{
    return {{"type", type::JoinFail}, {"reason", reason}};
}

QJsonObject chat(const QString &text)
{
    return {{"type", type::Chat}, {"text", text}};
}

QJsonObject privateTo(const QString &to, const QString &text)
{
    return {{"type", type::Private}, {"to", to}, {"text", text}};
}

QJsonObject message(const QString &from, const QString &text, const QString &time,
                    const QString &to)
{
    QJsonObject obj {{"type", type::Message}, {"from", from}, {"text", text}, {"time", time}};
    if (to.isEmpty()) {
        obj.insert("scope", QStringLiteral("broadcast"));
    } else {
        obj.insert("scope", QStringLiteral("private"));
        obj.insert("to", to);
    }
    return obj;
}

QJsonObject system(const QString &text)
{
    return {{"type", type::System}, {"text", text}, {"time", now()}};
}

QJsonObject userList(const QStringList &users)
{
    return {{"type", type::UserList}, {"users", QJsonArray::fromStringList(users)}};
}

QString now()
{
    return QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));
}

qsizetype maxLineSize()
{
    return 64 * 1024;
}

void LineBuffer::append(const QByteArray &data)
{
    m_buf.append(data);
}

bool LineBuffer::nextLine(QByteArray *line)
{
    const qsizetype index = m_buf.indexOf('\n');
    if (index < 0)
        return false;
    if (line)
        *line = m_buf.left(index);
    m_buf.remove(0, index + 1);
    return true;
}

void LineBuffer::clear()
{
    m_buf.clear();
}

} // namespace proto
