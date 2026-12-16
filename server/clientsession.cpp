#include "clientsession.h"

#include <QTcpSocket>
#include <QThread>

ClientSession::ClientSession(int id, qintptr descriptor, QObject *parent)
    : QObject(parent)
    , m_id(id)
    , m_descriptor(descriptor)
    , m_thread(new QThread)
{
    setObjectName(QStringLiteral("session-%1").arg(id));
    m_thread->setObjectName(QStringLiteral("ClientSessionThread-%1").arg(id));
    moveToThread(m_thread);
    connect(m_thread, &QThread::started, this, &ClientSession::start);
}

ClientSession::~ClientSession()
{
    delete m_socket;
}

void ClientSession::start()
{
    m_socket = new QTcpSocket; // 无父对象，由析构函数释放；不跨线程
    if (!m_socket->setSocketDescriptor(m_descriptor)) {
        emit warning(m_id, QStringLiteral("接管套接字失败：%1").arg(m_socket->errorString()));
        emit closed(m_id);
        return;
    }
    emit started(QStringLiteral("%1:%2")
                     .arg(m_socket->peerAddress().toString().remove(QStringLiteral("::ffff:")))
                     .arg(m_socket->peerPort()));
    connect(m_socket, &QTcpSocket::readyRead, this, &ClientSession::onReadyRead);
    connect(m_socket, &QTcpSocket::disconnected, this, &ClientSession::onSocketDisconnected);
}

void ClientSession::sendLine(const QByteArray &line)
{
    QMetaObject::invokeMethod(this, [this, line] { writeLine(line); }, Qt::QueuedConnection);
}

void ClientSession::shutdown()
{
    // 阻塞式排队：主线程等 closeSocket() 在工作线程执行完再继续，
    // 避免随后 quit()/delete 与仍在排队的 closeSocket 竞争。
    QMetaObject::invokeMethod(this, [this] { closeSocket(); }, Qt::BlockingQueuedConnection);
}

void ClientSession::writeLine(const QByteArray &line)
{
    if (!m_socket || m_socket->state() != QAbstractSocket::ConnectedState)
        return;
    m_socket->write(line);
}

void ClientSession::onReadyRead()
{
    m_buffer.append(m_socket->readAll());

    if (m_buffer.pending() > proto::maxLineSize()) {
        m_buffer.clear();
        emit warning(m_id, QStringLiteral("收到超长数据（>%1 字节），断开该连接")
                                 .arg(proto::maxLineSize()));
        m_socket->abort();
        return;
    }

    QByteArray line;
    while (m_buffer.nextLine(&line)) {
        if (line.trimmed().isEmpty())
            continue;
        bool ok = false;
        const QJsonObject obj = proto::decode(line, &ok);
        if (!ok) {
            emit warning(m_id, QStringLiteral("收到无法解析的 JSON，已忽略"));
            continue;
        }
        emit lineReceived(m_id, obj);
    }
}

void ClientSession::onSocketDisconnected()
{
    closeSocket();
}

void ClientSession::closeSocket()
{
    if (!m_socket)
        return;
    if (m_socket->state() == QAbstractSocket::ConnectedState) {
        m_socket->flush();
        m_socket->disconnectFromHost();
    }
    m_socket->deleteLater();
    m_socket = nullptr;
    if (!m_closedEmitted) {
        m_closedEmitted = true;
        emit closed(m_id);
    }
}
