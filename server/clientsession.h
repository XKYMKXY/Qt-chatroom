#ifndef CLIENTSESSION_H
#define CLIENTSESSION_H

#include "protocol.h"

#include <QJsonObject>
#include <QObject>

class QThread;
class QTcpSocket;

/*
 * 一个客户端连接对应一个 ClientSession + 一个 QThread。
 * ClientSession 对象被 moveToThread() 到工作线程，
 * QTcpSocket 在工作线程的 start() 中创建，socket 的所有读写都发生在该线程。
 * 与主线程（ChatServer）之间只用排队信号通信，不共享可变状态。
 */
class ClientSession : public QObject
{
    Q_OBJECT

public:
    explicit ClientSession(int id, qintptr descriptor, QObject *parent = nullptr);
    ~ClientSession() override;

    int id() const { return m_id; }
    QThread *thread() const { return m_thread; }

    /// 在工作线程中创建并接管已 accept 的套接字
    void start();

    /// 线程安全：把一行数据排入工作线程发送
    void sendLine(const QByteArray &line);

    /// 线程安全：优雅关闭连接
    void shutdown();

signals:
    void started(const QString &peer);
    void lineReceived(int id, const QJsonObject &message);
    void warning(int id, const QString &text);
    void closed(int id);

private:
    void writeLine(const QByteArray &line);
    void onReadyRead();
    void onSocketDisconnected();
    void closeSocket();

    int m_id;
    qintptr m_descriptor;
    QThread *m_thread = nullptr;
    QTcpSocket *m_socket = nullptr;
    proto::LineBuffer m_buffer;
    bool m_closedEmitted = false;
};

#endif // CLIENTSESSION_H
