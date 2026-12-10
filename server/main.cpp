#include "serverwindow.h"

#include <QApplication>
#include <QCommandLineParser>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    QApplication::setApplicationName(QStringLiteral("chatserver"));
    QApplication::setQuitOnLastWindowClosed(false);

    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption logOption(QStringLiteral("log"),
                                 QStringLiteral("把服务器日志同时写入文件"),
                                 QStringLiteral("path"));
    parser.addOption(logOption);
    QCommandLineOption portOption(QStringLiteral("port"),
                                  QStringLiteral("启动后立即监听指定端口（自动化测试用）"),
                                  QStringLiteral("port"));
    parser.addOption(portOption);
    parser.process(a);

    ServerWindow w(parser.value(logOption));
    w.show();

    if (parser.isSet(portOption)) {
        bool ok = false;
        const quint16 port = parser.value(portOption).toUShort(&ok);
        if (!ok || !w.autostart(port)) {
            qWarning("无法在端口 %s 启动服务", qPrintable(parser.value(portOption)));
            return 1;
        }
    }
    return QApplication::exec();
}
