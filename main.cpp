#include "network/UpdateChecker.h"
#include "app/AppSettings.h"
#include "storage/AvatarBindings.h"
#include "platform/ClickThrough.h"
#include "input/GlobalHotkey.h"
#include "platform/RunningProcess.h"
#include "menu/MenuModel.h"
#include "menu/MenuNavigator.h"
#include "menu/RadialMenu.h"
#include "network/OscSender.h"
#include "network/OscReceiver.h"
#include "network/OscQuery.h"
#include "vr/VrOverlay.h"
#include "audio/SoundPlayer.h"
#include "app/TrayController.h"
#include "platform/SingleInstance.h"
#include <QMessageBox>

#include <QDebug>
#include <QFile>
#include <QTextStream>
#include <QDir>
#include <QApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QQmlContext>
#include <QtQml>

static QFile *g_logFile = nullptr;

/// 把 Qt 日志统一写到程序目录的 qt.log，方便排查 GUI 程序的问题。
static void fileMessageHandler(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    Q_UNUSED(type)
    Q_UNUSED(context)
    if (g_logFile && g_logFile->isOpen()) {
        QTextStream stream(g_logFile);
        stream << message << Qt::endl;
    }
}

int main(int argc, char *argv[])
{
    SingleInstance instance;
    if (instance.result() == SingleInstance::Forwarded) return 0;

    QQuickWindow::setDefaultAlphaBuffer(true);
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    if (instance.result() == SingleInstance::Error) {
        QMessageBox::warning(nullptr, QStringLiteral("VRC-MenuTool"),
                             QStringLiteral("无法唤回已有实例或创建单例事件，请检查程序的运行权限。"));
        return 1;
    }
    app.setWindowIcon(QIcon(QStringLiteral(":/assets/VRC-MenuTool.ico")));
    app.setOrganizationName(QStringLiteral("VRC-MenuTool"));
    app.setApplicationName(QStringLiteral("VRC-MenuTool"));
    app.setApplicationDisplayName(app.applicationName());
    app.setApplicationVersion(QStringLiteral(MENU_VERSION));

    static QFile logFile(QCoreApplication::applicationDirPath() + QStringLiteral("/qt.log"));
    logFile.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate);
    g_logFile = &logFile;
    qInstallMessageHandler(fileMessageHandler);

    AppSettings appSettings;
    if (appSettings.wantsFollowStart() && !appSettings.followStart())
        appSettings.setFollowStart(true);
    ClickThrough clickThrough;
    OscSender oscSender;
    SoundPlayer soundPlayer;
    MenuModel menuModel;
    MenuNavigator navigator(&menuModel, &oscSender);
    AvatarBindings bindings(&menuModel, &navigator);
    navigator.setAppSettings(&appSettings);
    OscReceiver oscReceiver;
    OscQuery oscQuery;
    QObject::connect(&oscQuery, &OscQuery::reading, &navigator, &MenuNavigator::beginSnapshot);
    QObject::connect(&oscQuery, &OscQuery::snapshotReady, &navigator, &MenuNavigator::applySnapshot);
    QObject::connect(&oscReceiver, &OscReceiver::parameterReceived,
                     &navigator, &MenuNavigator::receiveValue);
    QObject::connect(&oscReceiver, &OscReceiver::avatarChanged,
                     &navigator, &MenuNavigator::avatarChanged);
    QObject::connect(&navigator, &MenuNavigator::soundRequested, &soundPlayer, &SoundPlayer::play);
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &navigator, &MenuNavigator::releaseControls);
    oscReceiver.listen();
    VrOverlay vrOverlay(&menuModel, &navigator);
    vrOverlay.setSoundPlayer(&soundPlayer);
    vrOverlay.setAppSettings(&appSettings);
    if (appSettings.vrAutoStart()) {
        QTimer::singleShot(800, &vrOverlay, [&vrOverlay]() { vrOverlay.start(); });
    }

    // Only an explicit file argument can override the empty startup page.
    const auto menuPath = app.arguments().value(1);
    if (!menuPath.isEmpty() && QFileInfo(menuPath).isFile())
        bindings.selectMenu({}, menuPath);

    qmlRegisterType<RadialMenu>("VRCMenuTool", 1, 0, "RadialMenu");

    TrayController tray;
    GlobalHotkey globalHotkey(false);
    clickThrough.bindInput(&globalHotkey);
    QObject::connect(&globalHotkey, &GlobalHotkey::doublePressed, &tray, [&] {
        if (!appSettings.hotkeyVrchatOnly() || runningInSession(L"VRChat.exe"))
            tray.toggleFromHotkey();
    });
    QTimer processCheck;
    processCheck.setInterval(1000);
    const auto syncHotkey = [&] {
        const bool restricted = appSettings.hotkeyVrchatOnly();
        const bool monitor = restricted || appSettings.keyboardVrchatOnly();
        if (monitor && !processCheck.isActive()) processCheck.start();
        if (!monitor) processCheck.stop();
        const bool running = monitor && runningInSession(L"VRChat.exe");
        appSettings.setChatRunning(running);
        globalHotkey.setShortcutEnabled(!restricted || running);
    };
    QObject::connect(&processCheck, &QTimer::timeout, &tray, syncHotkey);
    QObject::connect(&appSettings, &AppSettings::hotkeyVrchatOnlyChanged, &tray, syncHotkey);
    QObject::connect(&appSettings, &AppSettings::keyboardRestrictionChanged, &tray, syncHotkey);
    syncHotkey();
    QObject::connect(&tray, &TrayController::quitRequested, &app, [] { QCoreApplication::exit(0); });
    UpdateChecker updates;
    QObject::connect(&updates, &UpdateChecker::newVersion, &tray, &TrayController::notifyUpdate);
    QTimer updateTimer;
    QObject::connect(&updateTimer, &QTimer::timeout, &updates, &UpdateChecker::check);
    updateTimer.start(6 * 60 * 60 * 1000);
    QTimer::singleShot(10000, &updates, &UpdateChecker::check);
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("updates", &updates);
    engine.rootContext()->setContextProperty(QStringLiteral("avatarBindings"), &bindings);
    engine.rootContext()->setContextProperty(QStringLiteral("trayController"), &tray);
    engine.rootContext()->setContextProperty(QStringLiteral("appSettings"), &appSettings);
    engine.rootContext()->setContextProperty(QStringLiteral("oscSender"), &oscSender);
    engine.rootContext()->setContextProperty(QStringLiteral("soundPlayer"), &soundPlayer);
    engine.rootContext()->setContextProperty(QStringLiteral("vrOverlay"), &vrOverlay);
    engine.rootContext()->setContextProperty(QStringLiteral("navigator"), &navigator);
    engine.rootContext()->setContextProperty(QStringLiteral("clickThrough"), &clickThrough);
    engine.rootContext()->setContextProperty(QStringLiteral("menuModel"), &menuModel);
    engine.rootContext()->setContextProperty(QStringLiteral("oscReceiver"), &oscReceiver);
    engine.rootContext()->setContextProperty(QStringLiteral("oscQuery"), &oscQuery);
    engine.addImportPath(QCoreApplication::applicationDirPath() + QStringLiteral("/qml"));
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) {
        return -1;
    }
    QWinEventNotifier activation(instance.event());
    QObject::connect(&activation, &QWinEventNotifier::activated, &tray, [&tray] {
        tray.restore();
        qInfo() << "[单例] 已唤回圆盘";
    });
    oscQuery.start();
    return app.exec();
}
