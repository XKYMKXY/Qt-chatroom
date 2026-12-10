#ifndef SERVERWINDOW_H
#define SERVERWINDOW_H

#include <QFile>
#include <QStringList>
#include <QWidget>

QT_BEGIN_NAMESPACE
namespace Ui {
class ServerWindow;
}
QT_END_NAMESPACE

class ChatServer;

class ServerWindow : public QWidget
{
    Q_OBJECT

public:
    explicit ServerWindow(const QString &logPath = QString(), QWidget *parent = nullptr);
    ~ServerWindow() override;

    /// 供无界面/自动化场景使用：设置端口并立即启动
    bool autostart(quint16 port);

private slots:
    void on_btnStart_clicked();
    void on_btnStop_clicked();
    void appendLog(const QString &text);
    void updateUserList(const QStringList &users);
    void updateRunningState(bool running);

private:
    Ui::ServerWindow *ui;
    ChatServer *m_server = nullptr;
    bool m_running = false;
    QFile m_logFile;
};
#endif // SERVERWINDOW_H
