#include "serverwindow.h"
#include "ui_serverwindow.h"

#include "chatserver.h"

#include <QFile>
#include <QTextStream>
#include <QTime>

ServerWindow::ServerWindow(const QString &logPath, QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::ServerWindow)
    , m_server(new ChatServer(this))
{
    ui->setupUi(this);

    if (!logPath.isEmpty()) {
        m_logFile.setFileName(logPath);
        if (!m_logFile.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
            ui->editLog->appendPlainText(QStringLiteral("无法写入日志文件 %1").arg(logPath));
    }

    connect(m_server, &ChatServer::logMessage, this, &ServerWindow::appendLog);
    connect(m_server, &ChatServer::userListChanged, this, &ServerWindow::updateUserList);
    updateRunningState(false);
}

ServerWindow::~ServerWindow()
{
    delete ui;
}

bool ServerWindow::autostart(quint16 port)
{
    ui->spinPort->setValue(port);
    on_btnStart_clicked();
    return m_running;
}

void ServerWindow::on_btnStart_clicked()
{
    if (m_running)
        return;
    const quint16 port = static_cast<quint16>(ui->spinPort->value());
    if (!m_server->start(port)) {
        appendLog(QStringLiteral("%1 启动失败，端口 %2 可能被占用").arg(QTime::currentTime().toString("HH:mm:ss"), QString::number(port)));
        return;
    }
    updateRunningState(true);
}

void ServerWindow::on_btnStop_clicked()
{
    if (!m_running)
        return;
    m_server->stop();
    updateRunningState(false);
}

void ServerWindow::appendLog(const QString &text)
{
    ui->editLog->appendPlainText(text);
    if (m_logFile.isOpen()) {
        QTextStream out(&m_logFile);
        out << text << '\n';
        out.flush();
    }
}

void ServerWindow::updateUserList(const QStringList &users)
{
    QStringList sorted = users;
    sorted.sort(Qt::CaseInsensitive);
    ui->listUsers->clear();
    ui->listUsers->addItems(sorted);
    ui->labelCount->setText(QStringLiteral("在线 %1 人").arg(sorted.size()));
}

void ServerWindow::updateRunningState(bool running)
{
    m_running = running;
    ui->btnStart->setEnabled(!running);
    ui->btnStop->setEnabled(running);
    ui->spinPort->setEnabled(!running);
    ui->labelStatus->setText(running
                                 ? QStringLiteral("运行中 · 端口 %1").arg(m_server->port())
                                 : QStringLiteral("未启动"));
}
