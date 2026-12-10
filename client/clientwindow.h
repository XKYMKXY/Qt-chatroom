#ifndef CLIENTWINDOW_H
#define CLIENTWINDOW_H

#include "protocol.h"

#include <QAbstractSocket>
#include <QWidget>

QT_BEGIN_NAMESPACE
namespace Ui {
class ClientWindow;
}
QT_END_NAMESPACE

class QTcpSocket;

class ClientWindow : public QWidget
{
    Q_OBJECT

public:
    explicit ClientWindow(QWidget *parent = nullptr);
    ~ClientWindow() override;

    /// 启动参数直接连接：host/port/name
    void autoconnect(const QString &host, quint16 port, const QString &name);

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void on_btnConnect_clicked();
    void onConnected();
    void onDisconnected();
    void onSocketError(QAbstractSocket::SocketError error);
    void onReadyRead();
    void on_btnSend_clicked();
    void onReturnPressed();

private:
    void sendLine(const QByteArray &line);
    void appendSystem(const QString &text);
    void setConnectedState(bool connected, const QString &status);
    void setUserList(const QStringList &users);
    void handleMessage(const QJsonObject &message);

    Ui::ClientWindow *ui;
    QTcpSocket *m_socket = nullptr;
    proto::LineBuffer m_buffer;
    QString m_name;
    bool m_joined = false;
    bool m_manualClose = false;
};

#endif // CLIENTWINDOW_H
