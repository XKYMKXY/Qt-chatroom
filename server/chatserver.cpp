#include "chatserver.h"

#include "clientsession.h"

#include <QTcpServer>
#include <QThread>

ListenServer::ListenServer(QObject *parent)
    : QTcpServer(parent)
{
}

void ListenServer::incomingConnection(qintptr descriptor)
{
    emit newDescriptor(descriptor);
}

ChatServer::ChatServer(QObject *parent)
    : QObject(parent)
{
}

ChatServer::~ChatServer()
{
    stop();
}

bool ChatServer::start(quint16 port)
{
    if (m_server)
        return true;

    m_server = new ListenServer();
    connect(m_server, &ListenServer::newDescriptor, this, &ChatServer::onNewDescriptor);

    if (!m_server->listen(QHostAddress::Any, port)) {
        log(QStringLiteral("监听 %1 失败：%2").arg(port).arg(m_server->errorString()));
        m_server->deleteLater();
        m_server = nullptr;
        return false;
    }

    log(QStringLiteral("服务已启动，监听端口 %1").arg(m_server->serverPort()));
    return true;
}

void ChatServer::stop()
{
    if (!m_server)
        return;
    m_server->close();
    m_server->deleteLater();
    m_server = nullptr;
    log(QStringLiteral("服务已停止，正在断开所有客户端"));
    // 先停线程再释放会话：不能先往工作线程投递 closeSocket 再 quit，
    // 否则排队中的 lambda 可能在会话析构后执行，deleteLater 崩在空对象上。
    const auto sessions = m_sessions;
    for (ClientSession *session : sessions)
        destroySession(session);
    m_sessions.clear();
    m_names.clear();
    emit userListChanged({});
}

bool ChatServer::isRunning() const
{
    return m_server && m_server->isListening();
}

quint16 ChatServer::port() const
{
    return m_server ? m_server->serverPort() : 0;
}

void ChatServer::onNewDescriptor(qintptr descriptor)
{
    const int id = m_nextId++;
    auto *session = new ClientSession(id, descriptor);
    connect(session, &ClientSession::lineReceived, this, &ChatServer::onLineReceived);
    connect(session, &ClientSession::warning, this, &ChatServer::onSessionWarning);
    connect(session, &ClientSession::closed, this, &ChatServer::onSessionClosed);
    connect(session, &ClientSession::started, this, [this, id](const QString &peer) {
        log(QStringLiteral("连接 #%1 来自 %2，等待加入").arg(id).arg(peer));
    }, Qt::QueuedConnection);
    m_sessions.insert(id, session);
    session->thread()->start();
}

void ChatServer::onLineReceived(int id, const QJsonObject &message)
{
    ClientSession *session = m_sessions.value(id, nullptr);
    if (!session)
        return;

    const QString type = message.value(QStringLiteral("type")).toString();
    if (type == proto::type::Join) {
        handleJoin(session, message);
    } else if (type == proto::type::Chat) {
        handleChat(session, message);
    } else if (type == proto::type::Private) {
        handlePrivate(session, message);
    } else {
        session->sendLine(proto::encode(proto::system(QStringLiteral("未知消息类型：%1").arg(type))));
    }
}

void ChatServer::handleJoin(ClientSession *session, const QJsonObject &message)
{
    const int id = session->id();
    if (m_names.contains(id))
        return; // 重复 join 忽略

    const QString name = message.value(QStringLiteral("name")).toString().trimmed();
    if (name.isEmpty()) {
        session->sendLine(proto::encode(proto::joinFail(QStringLiteral("昵称不能为空"))));
        return;
    }
    if (name.size() > 32) {
        session->sendLine(proto::encode(proto::joinFail(QStringLiteral("昵称过长"))));
        return;
    }
    if (sessionForName(name)) {
        session->sendLine(proto::encode(proto::joinFail(QStringLiteral("昵称已被占用"))));
        log(QStringLiteral("连接 #%1 申请昵称 \"%2\" 失败：已被占用").arg(id).arg(name));
        return;
    }

    m_names.insert(id, name);
    session->sendLine(proto::encode(proto::joinOk(name)));
    log(QStringLiteral("\"%1\"（#%2）加入聊天室，当前在线 %3 人").arg(name).arg(id).arg(m_names.size()));

    broadcast(proto::system(QStringLiteral("%1 加入了聊天室").arg(name)), id);
    publishUserList();
}

void ChatServer::handleChat(ClientSession *session, const QJsonObject &message)
{
    const int id = session->id();
    const QString name = nameOf(id);
    if (name.isEmpty()) {
        session->sendLine(proto::encode(proto::system(QStringLiteral("请先加入聊天室"))));
        return;
    }
    const QString text = message.value(QStringLiteral("text")).toString().trimmed();
    if (text.isEmpty())
        return;

    // 广播包含发送者自己，保证客户端显示顺序一致
    broadcast(proto::message(name, text, proto::now()));
    log(QStringLiteral("广播 \"%1\"：%2").arg(name, text));
}

void ChatServer::handlePrivate(ClientSession *session, const QJsonObject &message)
{
    const int id = session->id();
    const QString from = nameOf(id);
    if (from.isEmpty()) {
        session->sendLine(proto::encode(proto::system(QStringLiteral("请先加入聊天室"))));
        return;
    }
    const QString to = message.value(QStringLiteral("to")).toString().trimmed();
    const QString text = message.value(QStringLiteral("text")).toString().trimmed();
    if (to.isEmpty() || text.isEmpty()) {
        session->sendLine(proto::encode(proto::system(QStringLiteral("私聊需要指定对象和内容"))));
        return;
    }

    ClientSession *target = sessionForName(to);
    if (!target) {
        session->sendLine(proto::encode(proto::system(QStringLiteral("用户 %1 不在线").arg(to))));
        return;
    }

    const QJsonObject out = proto::message(from, text, proto::now(), to);
    target->sendLine(proto::encode(out));
    if (target != session)
        session->sendLine(proto::encode(out));
    log(QStringLiteral("私聊 \"%1\" -> \"%2\"：%3").arg(from, to, text));
}

void ChatServer::broadcast(const QJsonObject &message, int exceptId)
{
    const QByteArray line = proto::encode(message);
    for (auto it = m_sessions.constBegin(); it != m_sessions.constEnd(); ++it) {
        if (it.key() == exceptId || !m_names.contains(it.key()))
            continue;
        it.value()->sendLine(line);
    }
}

void ChatServer::publishUserList()
{
    emit userListChanged(m_names.values());
    broadcast(proto::userList(m_names.values()));
}

void ChatServer::onSessionWarning(int id, const QString &text)
{
    log(QStringLiteral("#%1 警告：%2").arg(id).arg(text));
}

void ChatServer::onSessionClosed(int id)
{
    const QString name = nameOf(id);
    dropSession(id);
    if (!name.isEmpty()) {
        log(QStringLiteral("\"%1\"（#%2）离开聊天室，当前在线 %3 人").arg(name).arg(id).arg(m_names.size()));
        broadcast(proto::system(QStringLiteral("%1 离开了聊天室").arg(name)));
        publishUserList();
    } else {
        log(QStringLiteral("连接 #%1 在加入前断开").arg(id));
    }
}

void ChatServer::dropSession(int id)
{
    ClientSession *session = m_sessions.take(id);
    m_names.remove(id);
    if (session)
        destroySession(session);
}

void ChatServer::destroySession(ClientSession *session)
{
    QThread *thread = session->thread();
    if (thread->isRunning()) {
        thread->quit();
        thread->wait(3000);
    }
    delete session;   // 析构函数释放 socket；此时线程已结束
    delete thread;
}

ClientSession *ChatServer::sessionForName(const QString &name) const
{
    for (auto it = m_names.constBegin(); it != m_names.constEnd(); ++it) {
        if (it.value() == name)
            return m_sessions.value(it.key(), nullptr);
    }
    return nullptr;
}

QString ChatServer::nameOf(int id) const
{
    return m_names.value(id);
}

void ChatServer::log(const QString &text)
{
    emit logMessage(QStringLiteral("[%1] %2").arg(proto::now(), text));
}
