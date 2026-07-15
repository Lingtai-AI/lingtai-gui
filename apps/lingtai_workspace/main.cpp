#include "mainwindow.h"
#include "workspace.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDebug>
#include <QTimer>
#include <QUrl>

namespace {

struct CommandLine {
    bool smoke = false;
    bool bridgeSmoke = false;
    bool demo = false;
    QString bridgeUrl = QStringLiteral("http://127.0.0.1:8765");
    QString error;
};

CommandLine parseCommandLine(const QStringList &arguments) {
    CommandLine commandLine;
    for (int index = 1; index < arguments.size(); ++index) {
        const QString argument = arguments.at(index);
        if (argument == QStringLiteral("--smoke")) {
            commandLine.smoke = true;
        } else if (argument == QStringLiteral("--smoke-bridge")) {
            commandLine.bridgeSmoke = true;
        } else if (argument == QStringLiteral("--demo")) {
            commandLine.demo = true;
        } else if (argument == QStringLiteral("--bridge-url")) {
            if (index + 1 >= arguments.size()) {
                commandLine.error = QStringLiteral("--bridge-url requires a URL");
                return commandLine;
            }
            commandLine.bridgeUrl = arguments.at(++index);
        } else if (argument.startsWith(QStringLiteral("--bridge-url="))) {
            commandLine.bridgeUrl = argument.mid(QStringLiteral("--bridge-url=").size());
        } else if (argument == QStringLiteral("--help") || argument == QStringLiteral("-h")) {
            commandLine.error = QStringLiteral("help");
            return commandLine;
        } else {
            commandLine.error = QStringLiteral("unknown option: %1").arg(argument);
            return commandLine;
        }
    }
    return commandLine;
}

void printUsage() {
    qInfo().noquote() << "lingtai_workspace [--demo] [--bridge-url URL] [--smoke | --smoke-bridge]";
    qInfo().noquote() << "  --demo             use deterministic built-in fixture without HTTP";
    qInfo().noquote() << "  --bridge-url URL   use an http loopback bridge (default http://127.0.0.1:8765)";
    qInfo().noquote() << "  --smoke            construct the UI/model, verify fixtures, then exit 0";
    qInfo().noquote() << "  --smoke-bridge     load status/chats/messages from loopback, then exit";
}

}

int main(int argc, char *argv[]) {
    QApplication application(argc, argv);
    qRegisterMetaType<WorkspaceSnapshot>("WorkspaceSnapshot");

    const CommandLine commandLine = parseCommandLine(QCoreApplication::arguments());
    if (!commandLine.error.isEmpty()) {
        if (commandLine.error == QStringLiteral("help")) {
            printUsage();
            return 0;
        }
        qCritical().noquote() << commandLine.error;
        printUsage();
        return 2;
    }

    FixtureDataSource fixture;
    if (commandLine.smoke) {
        WorkspaceModel model(&fixture, nullptr, true);
        MainWindow window(&model);
        model.start();
        QString failure;
        if (!model.verifyFixtures(&failure)) {
            qCritical().noquote() << "SMOKE FAIL:" << failure;
            return 1;
        }
        qInfo().noquote() << "SMOKE PASS: Qt app/window/model constructed; fixture integrity verified; no network source created";
        return 0;
    }

    if (commandLine.bridgeSmoke) {
        HttpBridgeDataSource bridge(QUrl(commandLine.bridgeUrl));
        WorkspaceModel model(&fixture, &bridge, false);
        MainWindow window(&model);
        bool completed = false;
        QObject::connect(&model, &WorkspaceModel::stateChanged, &application,
                         [&application, &model, &completed](const QString &label, const QString &detail) {
            if (label == QStringLiteral("Connected")) {
                completed = true;
                qInfo().noquote() << "BRIDGE SMOKE PASS: connected; chats="
                                  << model.snapshot().chats.size()
                                  << "selected=" << model.selectedChatId();
                application.exit(0);
            } else if (label == QStringLiteral("Offline")) {
                completed = true;
                qCritical().noquote() << "BRIDGE SMOKE FAIL:" << detail;
                application.exit(1);
            }
        });
        QTimer::singleShot(5000, &application, [&application, &completed]() {
            if (!completed) {
                qCritical().noquote() << "BRIDGE SMOKE FAIL: timed out";
                application.exit(1);
            }
        });
        model.start();
        return application.exec();
    }

    if (commandLine.demo) {
        WorkspaceModel model(&fixture, nullptr, true);
        MainWindow window(&model);
        model.start();
        window.show();
        return application.exec();
    }

    HttpBridgeDataSource bridge(QUrl(commandLine.bridgeUrl));
    WorkspaceModel model(&fixture, &bridge, false);
    MainWindow window(&model);
    model.start();
    window.show();
    return application.exec();
}
