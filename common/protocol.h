#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

/*
 * 聊天室协议：一行一个紧凑 JSON 对象，以 '\n' 分隔。
 *
 * 客户端 -> 服务器
 *   {"type":"join","name":"alice"}
 *   {"type":"chat","text":"hello"}
 *   {"type":"private","to":"bob","text":"hi"}
 *
 * 服务器 -> 客户端
 *   {"type":"join_ok","name":"alice"}
 *   {"type":"join_fail","reason":"昵称已被占用"}
 *   {"type":"message","scope":"broadcast","from":"alice","text":"hi","time":"12:00:00"}
 *   {"type":"message","scope":"private","from":"alice","to":"bob","text":"hi","time":"12:00:00"}
 *   {"type":"system","text":"alice 加入了聊天室","time":"12:00:00"}
 *   {"type":"userlist","users":["alice","bob"]}
 */
namespace proto {

namespace type {
inline constexpr auto Join = "join";
inline constexpr auto JoinOk = "join_ok";
inline constexpr auto JoinFail = "join_fail";
inline constexpr auto Chat = "chat";
inline constexpr auto Private = "private";
inline constexpr auto Message = "message";
inline constexpr auto System = "system";
inline constexpr auto UserList = "userlist";
} // namespace type

QByteArray encode(const QJsonObject &obj);
QJsonObject decode(const QByteArray &line, bool *ok = nullptr);

QJsonObject join(const QString &name);
QJsonObject joinOk(const QString &name);
QJsonObject joinFail(const QString &reason);
QJsonObject chat(const QString &text);
QJsonObject privateTo(const QString &to, const QString &text);
QJsonObject message(const QString &from, const QString &text, const QString &time,
                    const QString &to = QString());
QJsonObject system(const QString &text);
QJsonObject userList(const QStringList &users);

QString now();

/// 单条消息允许的最大字节数，超过视为异常客户端
qsizetype maxLineSize();

/// 把 TCP 字节流按 '\n' 切成完整消息行，处理粘包与半包
class LineBuffer
{
public:
    void append(const QByteArray &data);
    bool nextLine(QByteArray *line);
    qsizetype pending() const { return m_buf.size(); }
    void clear();

private:
    QByteArray m_buf;
};

} // namespace proto

#endif // PROTOCOL_H
