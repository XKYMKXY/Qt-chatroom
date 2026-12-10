#include "clientwindow.h"

#include <QApplication>
#include <QCommandLineParser>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    QApplication::setApplicationName(QStringLiteral("chatclient"));

    QCommandLineParser parser;
    parser.addHelpOption();
    const QCommandLineOption hostOption(QStringLiteral("host"), QStringLiteral("服务器地址"),
                                        QStringLiteral("host"), QStringLiteral("127.0.0.1"));
    const QCommandLineOption portOption(QStringLiteral("port"), QStringLiteral("服务器端口"),
                                        QStringLiteral("port"), QStringLiteral("9000"));
    const QCommandLineOption nameOption(QStringLiteral("nick"), QStringLiteral("昵称，指定后启动即连接"),
                                        QStringLiteral("name"));
    parser.addOptions({hostOption, portOption, nameOption});
    parser.process(a);

    ClientWindow w;
    w.show();

    if (parser.isSet(nameOption)) {
        bool ok = false;
        const quint16 port = parser.value(portOption).toUShort(&ok);
        w.autoconnect(parser.value(hostOption), ok ? port : 9000, parser.value(nameOption));
    }
    return QApplication::exec();
}
