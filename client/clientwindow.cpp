#include "clientwindow.h"
#include "ui_clientwindow.h"

#include <QCloseEvent>
#include <QDateTime>
#include <QJsonArray>
#include <QMessageBox>
#include <QTcpSocket>

ClientWindow::ClientWindow(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::ClientWindow)
    , m_socket(new QTcpSocket(this))
{
    ui->setupUi(this);

    connect(m_socket, &QTcpSocket::connected, this, &ClientWindow::onConnected);
    connect(m_socket, &QTcpSocket::disconnected, this, &ClientWindow::onDisconnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &ClientWindow::onReadyRead);
    connect(m_socket, &QAbstractSocket::errorOccurred, this, &ClientWindow::onSocketError);
    connect(ui->editInput, &QLineEdit::returnPressed, this, &ClientWindow::onReturnPressed);

    setConnectedState(false, QStringLiteral("未连接"));
}

ClientWindow::~ClientWindow()
{
    delete ui;
}

void ClientWindow::closeEvent(QCloseEvent *event)
{
    m_manualClose = true;
    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->disconnectFromHost();
        m_socket->waitForDisconnected(1000);
    }
    QWidget::closeEvent(event);
}

void ClientWindow::autoconnect(const QString &host, quint16 port, const QString &name)
{
    ui->editHost->setText(host);
    ui->spinPort->setValue(port);
    ui->editName->setText(name);
    on_btnConnect_clicked();
}

void ClientWindow::on_btnConnect_clicked()
{
    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_manualClose = true;
        m_socket->disconnectFromHost();
        return;
    }

    const QString name = ui->editName->text().trimmed();
    if (name.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("提示"), QStringLiteral("请输入昵称后再连接"));
        ui->editName->setFocus();
        return;
    }

    m_name = name;
    m_joined = false;
    m_manualClose = false;
    m_buffer.clear();
    setConnectedState(false, QStringLiteral("连接中…"));
    ui->editChat->clear();
    appendSystem(QStringLiteral("正在连接 %1:%2 …")
                     .arg(ui->editHost->text().trimmed())
                     .arg(ui->spinPort->value()));

    m_socket->abort();
    m_socket->connectToHost(ui->editHost->text().trimmed(), static_cast<quint16>(ui->spinPort->value()));
}

void ClientWindow::onConnected()
{
    sendLine(proto::encode(proto::join(m_name)));
    setConnectedState(true, QStringLiteral("已连接，等待服务器确认…"));
}

void ClientWindow::onDisconnected()
{
    m_joined = false;
    m_buffer.clear();
    setUserList({});
    if (m_manualClose) {
        setConnectedState(false, QStringLiteral("已断开"));
        appendSystem(QStringLiteral("已主动断开连接"));
    } else {
        setConnectedState(false, QStringLiteral("连接已断开"));
        appendSystem(QStringLiteral("与服务器的连接已断开"));
        ui->btnConnect->setText(QStringLiteral("重新连接"));
    }
    m_manualClose = false;
}

void ClientWindow::onSocketError(QAbstractSocket::SocketError error)
{
    Q_UNUSED(error)
    if (m_manualClose)
        return;
    setConnectedState(false, QStringLiteral("连接失败"));
    appendSystem(QStringLiteral("网络错误：%1").arg(m_socket->errorString()));
    ui->btnConnect->setText(QStringLiteral("重新连接"));
}

void ClientWindow::onReadyRead()
{
    m_buffer.append(m_socket->readAll());

    if (m_buffer.pending() > proto::maxLineSize()) {
        m_buffer.clear();
        appendSystem(QStringLiteral("收到超长数据，已忽略"));
        m_socket->abort();
        return;
    }

    QByteArray line;
    while (m_buffer.nextLine(&line)) {
        if (line.trimmed().isEmpty())
            continue;
        bool ok = false;
        const QJsonObject message = proto::decode(line, &ok);
        if (ok)
            handleMessage(message);
    }
}

void ClientWindow::handleMessage(const QJsonObject &message)
{
    const QString type = message.value(QStringLiteral("type")).toString();

    if (type == proto::type::JoinOk) {
        m_joined = true;
        setConnectedState(true, QStringLiteral("在线：%1").arg(m_name));
        appendSystem(QStringLiteral("已加入聊天室"));
    } else if (type == proto::type::JoinFail) {
        const QString reason = message.value(QStringLiteral("reason")).toString();
        appendSystem(QStringLiteral("加入失败：%1").arg(reason));
        QMessageBox::warning(this, QStringLiteral("加入失败"), reason);
        m_manualClose = true;
        m_socket->disconnectFromHost();
    } else if (type == proto::type::Message) {
        const QString from = message.value(QStringLiteral("from")).toString();
        const QString text = message.value(QStringLiteral("text")).toString();
        const QString time = message.value(QStringLiteral("time")).toString();
        const QString scope = message.value(QStringLiteral("scope")).toString();
        if (scope == QLatin1String("private")) {
            const QString to = message.value(QStringLiteral("to")).toString();
            if (from == m_name)
                ui->editChat->appendPlainText(QStringLiteral("[%1] 私聊 -> %2：%3").arg(time, to, text));
            else
                ui->editChat->appendPlainText(QStringLiteral("[%1] 私聊 %2 -> 你：%3").arg(time, from, text));
        } else {
            ui->editChat->appendPlainText(QStringLiteral("[%1] %2：%3").arg(time, from, text));
        }
    } else if (type == proto::type::System) {
        appendSystem(message.value(QStringLiteral("text")).toString());
    } else if (type == proto::type::UserList) {
        QStringList users;
        const QJsonArray array = message.value(QStringLiteral("users")).toArray();
        users.reserve(array.size());
        for (const QJsonValue &value : array)
            users.append(value.toString());
        setUserList(users);
    }
}

void ClientWindow::on_btnSend_clicked()
{
    onReturnPressed();
}

void ClientWindow::onReturnPressed()
{
    if (!m_joined) {
        appendSystem(QStringLiteral("尚未加入聊天室，无法发送"));
        return;
    }
    const QString input = ui->editInput->text().trimmed();
    if (input.isEmpty())
        return;

    // @昵称 消息 走私聊，其余广播
    if (input.startsWith(QLatin1Char('@'))) {
        const qsizetype space = input.indexOf(QLatin1Char(' '));
        if (space > 1) {
            const QString to = input.mid(1, space - 1);
            const QString text = input.mid(space + 1).trimmed();
            if (!text.isEmpty()) {
                sendLine(proto::encode(proto::privateTo(to, text)));
                ui->editInput->clear();
                return;
            }
        }
    }

    sendLine(proto::encode(proto::chat(input)));
    ui->editInput->clear();
}

void ClientWindow::sendLine(const QByteArray &line)
{
    if (m_socket->state() == QAbstractSocket::ConnectedState)
        m_socket->write(line);
}

void ClientWindow::appendSystem(const QString &text)
{
    ui->editChat->appendPlainText(QStringLiteral("[%1] * %2")
                                      .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")), text));
}

void ClientWindow::setConnectedState(bool connected, const QString &status)
{
    ui->labStatus->setText(status);
    ui->btnConnect->setText(connected ? QStringLiteral("断开") : QStringLiteral("连接"));
    ui->editHost->setEnabled(!connected);
    ui->spinPort->setEnabled(!connected);
    ui->editName->setEnabled(!connected);
    ui->editInput->setEnabled(connected);
    ui->btnSend->setEnabled(connected);
}

void ClientWindow::setUserList(const QStringList &users)
{
    QStringList sorted = users;
    sorted.sort(Qt::CaseInsensitive);
    ui->listUsers->clear();
    ui->listUsers->addItems(sorted);
}
