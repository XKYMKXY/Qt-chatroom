#ifndef CHATSERVER_H
#define CHATSERVER_H

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QTcpServer>

class ClientSession;

/// 重写 incomingConnection(qintptr)，做到"套接字只在一个线程里创建"：
/// 基类不会替我们建 QTcpSocket，描述符直接交给工作线程。
class ListenServer : public QTcpServer
{
    Q_OBJECT

public:
    explicit ListenServer(QObject *parent = nullptr);

signals:
    void newDescriptor(qintptr descriptor);

protected:
    void incomingConnection(qintptr descriptor) override;
};

/*
 * ChatServer 活在主线程：
 *   QTcpServer、在线用户表（id->昵称）、会话容器都只在主线程访问。
 * 每个连接对应一个 ClientSession，运行在独立 QThread 中。
 * 两边的交互只有排队信号：ClientSession::lineReceived -> ChatServer 槽，
 * ChatServer 通过 ClientSession::sendLine() 投递到工作线程发送。
 */
class ChatServer : public QObject
{
    Q_OBJECT

public:
    explicit ChatServer(QObject *parent = nullptr);
    ~ChatServer() override;

    bool start(quint16 port);
    void stop();
    bool isRunning() const;

    quint16 port() const;

signals:
    void logMessage(const QString &text);
    void userListChanged(const QStringList &users);

private slots:
    void onNewDescriptor(qintptr descriptor);
    void onLineReceived(int id, const QJsonObject &message);
    void onSessionWarning(int id, const QString &text);
    void onSessionClosed(int id);

private:
    void handleJoin(ClientSession *session, const QJsonObject &message);
    void handleChat(ClientSession *session, const QJsonObject &message);
    void handlePrivate(ClientSession *session, const QJsonObject &message);
    void broadcast(const QJsonObject &message, int exceptId = -1);
    void publishUserList();
    void dropSession(int id);
    void destroySession(ClientSession *session);
    ClientSession *sessionForName(const QString &name) const;
    QString nameOf(int id) const;
    void log(const QString &text);

    ListenServer *m_server = nullptr;
    QHash<int, ClientSession *> m_sessions;   // id -> session
    QHash<int, QString> m_names;              // 已加入的 id -> 昵称
    int m_nextId = 1;
};

#endif // CHATSERVER_H
