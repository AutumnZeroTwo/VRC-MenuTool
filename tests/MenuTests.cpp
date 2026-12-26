#include <QPainter>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include "network/UpdateChecker.h"
#include <QSqlQuery>
#include "app/AppSettings.h"
#include "input/GlobalHotkey.h"
#include "platform/WindowPlacement.h"
#include "storage/AvatarBindings.h"
#include "platform/ClickThrough.h"
#include "menu/MenuModel.h"
#include "menu/MenuNavigator.h"
#include "menu/MenuText.h"
#include "network/OscReceiver.h"
#include "network/OscSender.h"
#include "network/OscQuery.h"
#include <QTcpServer>
#include <QTcpSocket>
#include "menu/RadialMenu.h"
#include "audio/SoundPlayer.h"
#include "app/TrayController.h"
#include "platform/SingleInstance.h"
#include "platform/FollowStart.h"
#include <shellapi.h>
#include <QApplication>
#include <QPushButton>
#include <QDesktopServices>
#include "vr/VrOverlay.h"

#include <QNetworkDatagram>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QtTest>
#include <cmath>

class MenuTests : public QObject
{
    Q_OBJECT
    QTemporaryDir dir{QDir::current().filePath("menu-fixture-XXXXXX")};
    MenuModel model;
    OscSender sender;
    MenuNavigator nav{&model, &sender};
    RadialMenu desktop;
    VrOverlay vr{&model, &nav};
    OscReceiver receiver;
    QUdpSocket wire;
    QUrl intercepted;
    Q_INVOKABLE void captureUrl(const QUrl &url) { intercepted = url; }

    QVariantMap item(int index) { return model.rootControls().at(index).toMap(); }
    QByteArray packet()
    {
        if (!wire.hasPendingDatagrams()) wire.waitForReadyRead(300);
        return wire.receiveDatagram().data();
    }

signals:
    void doublePressed(); // No global keyboard hook in the test process.

private slots:
    void initTestCase()
    {
        QVERIFY(dir.isValid());
        QGuiApplication::setFont(QFont("Microsoft YaHei"));
        QApplication::setWindowIcon(QIcon(":/assets/VRC-MenuTool.ico"));
        QFile types(dir.filePath("parameters.json"));
        QVERIFY(types.open(QIODevice::WriteOnly));
        types.write("{\"Mode\":\"int\",\"Size\":\"float\",\"Hat\":\"bool\",\"Style\":\"int\",\"Wave\":\"int\"}");
        types.close();
        QFile menu(dir.filePath("menu.json"));
        QVERIFY(menu.open(QIODevice::WriteOnly));
        menu.write("{\"name\":\"<b>示例菜单</b>\", \"controls\":["
                    "          {\"name\":\"<color=#FFCC44><b>高度调整</b></color>\", \"type\":\"radial\","
                    "           \"parameter\":\"Mode\",\"value\":\"125\",\"sub_parameters\":[\"Size\"]},"
                    "          {\"name\":\"帽子\",\"type\":\"toggle\",\"parameter\":\"Hat\",\"value\":\"1\"},"
                    "          {\"name\":\"<color=#77DDEE>蓝色</color>\",\"type\":\"toggle\",\"parameter\":\"Style\",\"value\":2},"
                    "          {\"name\":\"挥手\",\"type\":\"button\",\"parameter\":\"Wave\",\"value\":\"3\"},"
                    "          {\"name\":\"位置\",\"type\":\"twoaxis\",\"sub_parameters\":[\"X\",\"Y\"]},"
                    "          {\"name\":\"方向\",\"type\":\"fouraxis\",\"sub_parameters\":[\"U\",\"R\",\"D\",\"L\"]},"
                    "          {\"name\":\"更多\",\"type\":\"submenu\",\"sub\":{\"controls\":["
                    "            {\"type\":\"submenu\",\"name\":\"内层\",\"sub\":{\"controls\":[{\"type\":\"toggle\",\"parameter\":\"Style\",\"value\":\"4\"}]}}"
                    "          ]}},"
                    "          {\"name\":\"<i>未绑定</i>\",\"type\":\"radial\"}"
                    "        ]}");
        menu.close();
        QVERIFY(wire.bind(QHostAddress::LocalHost, 0));
        sender.setTarget(QString("127.0.0.1:%1").arg(wire.localPort()));
        QVERIFY(receiver.listen(0));
        connect(&receiver, &OscReceiver::parameterReceived, &nav, &MenuNavigator::receiveValue);
        connect(&receiver, &OscReceiver::avatarChanged, &nav, &MenuNavigator::avatarChanged);
        desktop.setSize({640,640});
        nav.attachMenu(&desktop);
        connect(&nav, &MenuNavigator::pageChanged, this, [this] {
            desktop.setPage(nav.controls(), nav.title(), nav.isMainPage(), {});
            nav.applyState(&desktop);
        });
        connect(&nav, &MenuNavigator::stateChanged, this, [this] { nav.applyState(&desktop); });
    }

    void init()
    {
        // qmlSmoke ends with an unbound avatar and clears the shared model.
        QVERIFY(model.load(dir.filePath("menu.json")));
        nav.reset();
        while (wire.hasPendingDatagrams()) wire.receiveDatagram();
    }

    void text()
    {
        const auto label = MenuText::parse("<b>A<color=#FF550080>B</color>C</b><size=200%>D", 10);
        QCOMPARE(label.text, "ABCD");
        QCOMPARE(label.formats.size(), 4);
        QCOMPARE(label.formats[1].format.foreground().color(), QColor(255,85,0,128));
        QCOMPARE(label.formats[1].format.fontWeight(), int(QFont::Bold));
        QCOMPARE(label.formats[3].format.fontPointSize(), 15.);
        QCOMPARE(MenuText::parse("<voffset=24em><b>一<br>二", 12).text, QString("一 二"));
    }

    void readback()
    {
        OscSender game;
        game.setTarget(QString("127.0.0.1:%1").arg(receiver.port()));
        game.sendBool("Hat", true);
        game.sendFloat("Size", .625);
        game.sendInt("Style", 2);
        QTRY_VERIFY(nav.isToggled(item(1)));
        QTRY_VERIFY(nav.isToggled(item(2)));
        QTRY_COMPARE(desktop.valueOf("Size"), .625);
        QCOMPARE(vr.m_menu->valueOf("Size"), .625);
        QVERIFY(!wire.hasPendingDatagrams());
        vr.handleHit(3);
        QVERIFY(!nav.isToggled(item(1)));
        QVERIFY(packet().contains(",F"));
        desktop.activated(item(2));
        QVERIFY(!nav.isToggled(item(2)));
        QCOMPARE(packet().right(4), QByteArray(4, 0));
        game.sendFloat("Size", std::numeric_limits<float>::quiet_NaN());
        game.sendFloat("Unrelated", .9);
        game.sendBool("Hat", true);
        QTRY_VERIFY(nav.isToggled(item(1)));
        QCOMPARE(desktop.valueOf("Size"), .625);
        QCOMPARE(desktop.valueOf("Unrelated"), 0.);
    }

    void bundleAndAvatar()
    {
        auto send = [this](const QByteArray &data) {
            return wire.writeDatagram(data, QHostAddress::LocalHost, receiver.port());
        };
        const QByteArray header = QByteArray("#bundle\0", 8) + QByteArray(8, 0);
        QVERIFY(send(header + QByteArray::fromHex("ffffffff")) > 0);
        const QByteArray flag("/avatar/parameters/Hat\0\0,T\0\0", 28);
        QVERIFY(send(header + QByteArray::fromHex("0000001c") + flag) > 0);
        QTRY_VERIFY(nav.isToggled(item(1)));
        QVERIFY(send(QByteArray("/avatar/change\0\0,s\0\0avtr_A1\0", 28)) > 0);
        QTRY_VERIFY(!nav.isToggled(item(1)));
        QVERIFY(!wire.hasPendingDatagrams());
    }

    void sharedControls()
    {
        desktop.enterPuppet(item(0));
        QVERIFY(vr.m_menu->inPuppet());
        QVERIFY(!vr.m_menu->ownsPuppet());
        QVERIFY(packet().endsWith(QByteArray::fromHex("0000007d")));
        desktop.moveStick(1, 0);
        QCOMPARE(vr.m_menu->valueOf("Size"), .25);
        const auto radial = packet();
        QVERIFY(radial.contains("/avatar/parameters/Size"));
        QVERIFY(radial.endsWith(QByteArray::fromHex("3e800000")));
        desktop.exitPuppet();
        QCOMPARE(packet().right(4), QByteArray(4, 0));
        QVERIFY(!vr.m_menu->inPuppet());
        vr.handleHit(6);
        vr.processInput(-.5, .75, .9, false, false);
        QCOMPARE(desktop.valueOf("X"), -.5);
        QCOMPARE(desktop.valueOf("Y"), .75);
        vr.processInput(0, 0, 0, false, false);
        QCOMPARE(desktop.valueOf("X"), 0.);
        QCOMPARE(desktop.valueOf("Y"), 0.);
        vr.processInput(-.5, .75, .9, false, false);
        vr.processInput(-.5, .75, .9, true, false);
        QCOMPARE(desktop.valueOf("X"), -.5);
        QVERIFY(!desktop.inPuppet());
        vr.processInput(0, 0, 0, false, false);
        desktop.enterPuppet(item(5));
        desktop.moveStick(.6, -.8);
        QCOMPARE(vr.m_menu->valueOf("U"), 0.);
        QCOMPARE(vr.m_menu->valueOf("R"), .6);
        QCOMPARE(vr.m_menu->valueOf("D"), .8);
        QCOMPARE(vr.m_menu->valueOf("L"), 0.);
        desktop.exitPuppet();
        desktop.enterPuppet(item(7));
        QVERIFY(!desktop.inPuppet());
    }

    void singleCommit()
    {
        const double angle = 3 * 2 * M_PI / 10;
        vr.processInput(std::sin(angle), std::cos(angle), 1, false, false);
        vr.processInput(std::sin(angle), std::cos(angle), 1, true, false);
        vr.processInput(0, 0, 0, false, false);
        QVERIFY(nav.isToggled(item(1)));
        QVERIFY(packet().contains("/Hat"));
        QVERIFY(!wire.hasPendingDatagrams());
    }

    void vrFrameBudget()
    {
        VrOverlay overlay(&model, &nav);
        overlay.m_overlayVisible = true;
        overlay.m_useD3d = true;
        overlay.m_dirty = true;
        QVERIFY(!overlay.frameDue(13));
        QVERIFY(overlay.frameDue(14));
        overlay.m_renderedCursor = overlay.m_cursor;
        overlay.m_dirty = false;
        QVERIFY(!overlay.frameDue(249));
        QVERIFY(overlay.frameDue(250));
        overlay.m_cursor.rx() += .1;
        QVERIFY(!overlay.frameDue(14));
        overlay.m_cursor.rx() += .2;
        QVERIFY(overlay.frameDue(14));
        overlay.m_cursor = overlay.m_renderedCursor;
        overlay.m_menu->setArmedIndex(2);
        QVERIFY(overlay.frameDue(14));
        overlay.m_dirty = false;
        overlay.m_menu->m_overflow = true;
        overlay.m_menu->tickScroll();
        QVERIFY(overlay.frameDue(14));
        overlay.m_useD3d = false;
        QVERIFY(!overlay.frameDue(32));
        QVERIFY(overlay.frameDue(33));
        overlay.m_overlayVisible = false;
        QVERIFY(!overlay.frameDue(1000));
    }

    void originalAssets()
    {
        const auto root = qEnvironmentVariable("MENU_ORIGINAL_ASSETS");
        if (root.isEmpty()) return; // Text-only builds generate their own art.
        const auto compareAsset = [&](const QString &alias, const QString &path) {
            QFile embedded(":" + alias), original(root + path);
            QVERIFY2(embedded.open(QIODevice::ReadOnly), qPrintable(alias));
            QVERIFY2(original.open(QIODevice::ReadOnly), qPrintable(path));
            QVERIFY2(original.size() > 0 && embedded.readAll() == original.readAll(), qPrintable(alias));
        };
        const auto icons = QDir(":/icons").entryList({"*.png"}, QDir::Files);
        QCOMPARE(icons.size(), 62);
        for (const auto &icon : icons) compareAsset("/icons/" + icon, "/icons/" + icon);
        for (const QString &name : {"hover", "tick", "on", "off", "click", "back"})
            compareAsset("/sounds/" + name + ".wav", name == "hover" || name == "tick"
                         ? "/sounds/focus.wav" : "/sounds/confirm.wav");
        compareAsset("/assets/VRC-MenuTool.ico", "/VRC-MenuTool.ico");
    }

    void soundsAndStick()
    {
        for (const QString &name : {"click", "back", "hover", "tick", "on", "off"}) {
            QFile file(":/sounds/" + name + ".wav");
            QVERIFY(file.open(QIODevice::ReadOnly));
            QVERIFY(file.size() > 44);
            QCOMPARE(file.read(4), "RIFF");
        }
        QSignalSpy cues(&nav, &MenuNavigator::soundRequested);
        desktop.setHoverIndex(3);
        desktop.setHoverIndex(3);
        desktop.activated(item(1));
        vr.handleHit(3);
        QCOMPARE(cues.size(), 3);
        QCOMPARE(cues[0][0].toString(), "hover");
        QCOMPARE(cues[1][0].toString(), "on");
        QCOMPARE(cues[2][0].toString(), "off");

        const double angle = 2 * 2 * M_PI / 10;
        vr.processInput(std::sin(angle), std::cos(angle), 1, false, false);
        vr.processInput(0, 0, 0, false, false);
        QVERIFY(vr.m_menu->ownsPuppet());
        vr.processInput(-1, 0, 1, false, false);
        QCOMPARE(desktop.valueOf("Size"), .75);
        vr.processInput(0, 0, 0, false, false);
        QCOMPARE(desktop.valueOf("Size"), .75);
        vr.processInput(0, 0, 0, true, false);
        vr.processInput(0, 0, 0, false, false);
        QVERIFY(!desktop.inPuppet());
        QCOMPARE(cues.last().first().toString(), "back");
    }

    void pagesAndButtonHold()
    {
        desktop.activated(item(6));
        vr.handleHit(1);
        QCOMPARE(nav.depth(), 2);
        desktop.activated(nav.controls().first().toMap());
        nav.goBack();
        QCOMPARE(desktop.title(), QString("更多"));
        QCOMPARE(vr.m_menu->title(), desktop.title());
        nav.goBack();
        QCOMPARE(nav.depth(), 0);
        QVERIFY(packet().contains("/Style"));
        vr.processInput(0, -1, 1, false, false);
        vr.processInput(0, -1, 1, true, false);
        QVERIFY(packet().endsWith(QByteArray::fromHex("00000003")));
        QTest::qWait(1150);
        QVERIFY(!wire.hasPendingDatagrams());
        vr.processInput(0, 0, 0, false, false);
        QCOMPARE(packet().right(4), QByteArray(4,0));
    }

    void unicodeAndButtons()
    {
        QCOMPARE(OscSender::defaultAddress("c/袜"), QString("/avatar/parameters/c/\\u889c"));
        QCOMPARE(OscSender::defaultAddress("猫 A/🎵"), QString("/avatar/parameters/\\u732b_A/\\ud83c\\udfb5"));
        const auto boolButton = QVariantMap{{"parameter","Hat"},{"value",1},{"type","button"}};
        desktop.buttonPressed(boolButton);
        QVERIFY(packet().contains(",T"));
        desktop.buttonReleased();
        QVERIFY(packet().contains(",F"));
        desktop.buttonPressed({{"parameter","Size"},{"value",.75},{"type","button"}});
        QVERIFY(packet().endsWith(QByteArray::fromHex("3f400000")));
        desktop.buttonReleased();
        QVERIFY(packet().endsWith(QByteArray::fromHex("2c66000000000000")));
        const auto custom = QJsonObject{{"name","Hat"},
            {"input", QJsonObject{{"address","/avatar/parameters/c/\\u889c"},{"type","Bool"}}},
            {"output", QJsonObject{{"address","/custom/袜"}}}};
        sender.setMappings({custom});
        desktop.buttonPressed(boolButton);
        QVERIFY(packet().startsWith("/avatar/parameters/c/\\u889c"));
        desktop.buttonReleased();
        QVERIFY(packet().contains(",F"));
        nav.receiveValue("/custom/袜", 1);
        QVERIFY(nav.isToggled(item(1)));
        sender.setMappings({});
    }

    void unicodeMenu()
    {
        QFile file(dir.filePath("中文 🎵.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{\"controls\":[{\"name\":\" \",\"type\":\"toggle\",\"parameter\":\"c/袜\"},"
                   "{\"type\":\"toggle\",\"parameter\":\"猫 A/🎵\"}]}");
        file.close();
        MenuModel unicodeModel;
        OscSender unicodeSender;
        unicodeSender.setTarget(QString("127.0.0.1:%1").arg(wire.localPort()));
        MenuNavigator unicodeNav(&unicodeModel, &unicodeSender);
        QVERIFY(unicodeModel.load(file.fileName()));
        const auto first = unicodeNav.controls()[0].toMap();
        const auto second = unicodeNav.controls()[1].toMap();
        QCOMPARE(first.value("name").toString(), QString(" "));
        QVERIFY(second.value("name").toString().isEmpty());
        unicodeNav.receiveValue("/avatar/parameters/c/\\u889c", 1);
        QVERIFY(unicodeNav.isToggled(first));
        unicodeNav.receiveValue("/avatar/parameters/猫 A/🎵", 1);
        QVERIFY(unicodeNav.isToggled(second));
        unicodeNav.activate(first);
        QVERIFY(packet().startsWith("/avatar/parameters/c/\\u889c"));
    }

    void polling()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        QFile log(dir.filePath("output_log_test.txt"));
        QVERIFY(log.open(QIODevice::WriteOnly));
        log.write("Advertising Service VRChat-Client-ABCDEF of type OSCQuery on " +
                  QByteArray::number(server.serverPort()) + "\n");
        log.close();
        QCOMPARE(OscQuery::advertisedPort(dir.path()), server.serverPort());
        const auto data = OscQuery::parse("{\"CONTENTS\":{\"avatar\":{\"CONTENTS\":{\"parameters\":{"
            "\"CONTENTS\":{\"c\":{\"CONTENTS\":{\"袜\":{\"TYPE\":\"T\",\"VALUE\":[true]}}}}}}}}}");
        QCOMPARE(data.values.value("/avatar/parameters/c/袜"), 1.);

        QList<qint64> times;
        QElapsedTimer clock;
        clock.start();
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            auto *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                if (!socket->peek(4096).contains("\r\n\r\n")) return;
                socket->readAll();
                times.append(clock.elapsed());
                const QByteArray body = "{\"CONTENTS\":{\"avatar\":{\"CONTENTS\":{"
                    "\"change\":{\"VALUE\":[\"avtr_test\"]},\"parameters\":{\"CONTENTS\":{"
                    "\"Size\":{\"TYPE\":\"f\",\"VALUE\":[0.42]},"
                    "\"Hat\":{\"TYPE\":\"T\",\"VALUE\":[true]}}}}}}}";
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: "
                              + QByteArray::number(body.size()) + "\r\n\r\n" + body);
            });
        });
        OscQuery query;
        connect(&query, &OscQuery::reading, &nav, &MenuNavigator::beginSnapshot);
        connect(&query, &OscQuery::snapshotReady, &nav, &MenuNavigator::applySnapshot);
        query.start(server.serverPort());
        QTRY_VERIFY_WITH_TIMEOUT(times.size() >= 4, 1800);
        QVERIFY(times[3] - times[0] >= 480 && times[3] - times[0] <= 800);
        QVERIFY(query.connected());
        QCOMPARE(desktop.valueOf("Size"), .42);
        QCOMPARE(vr.m_menu->valueOf("Size"), .42);
        QVERIFY(nav.isToggled(item(1)));
        QVERIFY(!wire.hasPendingDatagrams());
        nav.beginSnapshot();
        nav.receiveValue("/avatar/parameters/Size", .28);
        AvatarSnapshot stale;
        stale.values.insert("/avatar/parameters/Size", .1);
        nav.applySnapshot(stale);
        QCOMPARE(desktop.valueOf("Size"), .28);
    }

    void popups()
    {
        vr.setDebugInfo(false);
        vr.setFlipVertical(false);
        vr.m_menu->setIconScale(2.17);
        vr.m_menu->setFontScale(1.18);
        nav.receiveValue("/avatar/parameters/Size", .26);
        QVariantList controls;
        for (int i : {0, 4, 5}) {
            auto control = item(i);
            control["name"] = i == 0 ? "RadialPuppet" : i == 4 ? "TwoAxisPuppet" : "FourAxisPuppet";
            controls.append(control);
        }
        vr.m_menu->setPage(controls, {}, false, {});
        nav.applyState(vr.m_menu);
        for (int i = 0; i < controls.size(); ++i) {
            vr.handleHit(i + 1);
            QVERIFY(vr.m_menu->ownsPuppet());
            vr.renderToImage();
            QVERIFY(vr.m_image.save("menu-" + controls[i].toMap().value("type").toString() + ".png"));
            nav.goBack();
        }
        vr.syncPage();
    }

    void avatarBindings()
    {
        const auto database = dir.filePath("模型绑定.sqlite");
        const auto packA = dir.filePath("menu.json");
        const auto packB = dir.filePath("另一套菜单.json");
        QFile other(packB);
        QVERIFY(other.open(QIODevice::WriteOnly));
        other.write(R"({"name":"换装","controls":[{"type":"toggle","name":"帽子","parameter":"Hat"}]})");
        other.close();
        MenuModel current;
        OscSender output;
        output.setTarget(QString("127.0.0.1:%1").arg(wire.localPort()));
        MenuNavigator navigator(&current, &output);
        VrOverlay headset(&current, &navigator);
        {
            AvatarBindings db(&current, &navigator, database);
            QVERIFY2(db.error().isEmpty(), qPrintable(db.error()));
            QSignalSpy prompt(&db, &AvatarBindings::bindingRequested);
            auto snapshot = OscQuery::parse(R"({"CONTENTS":{"avatar":{"CONTENTS":{"change":{"VALUE":["avtr_A"]},"parameters":{"CONTENTS":{"Size":{"TYPE":"f","VALUE":[0.42]}}}}}}})");
            navigator.beginSnapshot();
            navigator.applySnapshot(snapshot);
            QCOMPARE(db.avatarId(), QString("avtr_A"));
            QVERIFY(db.needsBinding());
            QCOMPARE(prompt.size(), 1);
            navigator.beginSnapshot();
            navigator.applySnapshot(snapshot);
            QCOMPARE(prompt.size(), 1);
            QVERIFY(db.selectMenu("avtr_A", packA));
            QCOMPARE(headset.m_menu->valueOf("Size"), .42);
            QVERIFY(!db.selectMenu("avtr_A", dir.filePath("parameters.json")));
            QCOMPARE(db.menuPath(), packA);
            QCOMPARE(current.rootControls().size(), 8);
            navigator.pressButton(headset.m_menu, current.rootControls().at(3).toMap());
            QVERIFY(packet().contains("/Wave"));
            navigator.beginSnapshot();
            navigator.avatarChanged("avtr_B");
            navigator.releaseButton(headset.m_menu);
            QVERIFY(!wire.hasPendingDatagrams());
            navigator.applySnapshot(snapshot);
            QCOMPARE(db.avatarId(), QString("avtr_B"));
            QVERIFY(current.rootControls().isEmpty());
            QCOMPARE(headset.m_menu->valueOf("Size"), 0.);
            QVERIFY(!db.selectMenu("avtr_A", packA));
            navigator.receiveValue("/avatar/parameters/Hat", 1);
            QVERIFY(db.selectMenu("avtr_B", packB));
            QVERIFY(navigator.isToggled(current.rootControls().first().toMap()));
            navigator.avatarChanged("avtr_A");
            QCOMPARE(db.menuPath(), packA);
            QCOMPARE(current.rootControls().size(), 8);
            QCOMPARE(headset.m_menu->valueOf("Size"), 0.);
            navigator.beginSnapshot();
            navigator.applySnapshot(snapshot);
            QCOMPARE(headset.m_menu->valueOf("Size"), .42);
            QCOMPARE(prompt.size(), 2);
        }
        MenuModel reloaded;
        MenuNavigator next(&reloaded, &output);
        AvatarBindings db(&reloaded, &next, database);
        QSignalSpy prompt(&db, &AvatarBindings::bindingRequested);
        next.beginSnapshot();
        next.applySnapshot({"avtr_B", {{"/avatar/parameters/Hat", 1}}, {}});
        QCOMPARE(db.menuPath(), packB);
        QCOMPARE(reloaded.title(), QString("换装"));
        QVERIFY(next.isToggled(reloaded.rootControls().first().toMap()));
        next.beginSnapshot();
        next.applySnapshot({"avtr_A", {{"/avatar/parameters/Size", .83}}, {}});
        QCOMPARE(db.menuPath(), packA);
        QCOMPARE(prompt.size(), 0);
        QVERIFY(other.rename(dir.filePath("已移动.json")));
        next.avatarChanged("avtr_B");
        QVERIFY(!db.needsBinding());
        QVERIFY(db.error().isEmpty());
        QCOMPARE(reloaded.title(), QString("换装"));
        QCOMPARE(prompt.size(), 0);
        QVERIFY(db.unbind("avtr_B"));
        QVERIFY(db.menuPath().isEmpty());
        next.avatarChanged("avtr_A");
        QCOMPARE(db.menuPath(), packA);
    }

    void emptyStartup()
    {
        MenuModel blank;
        MenuNavigator n(&blank, &sender);
        RadialMenu disk;
        disk.setSize({640,640});
        n.attachMenu(&disk);
        connect(&n,&MenuNavigator::pageChanged,&disk,[&] {
            disk.setPage(n.controls(),n.title(),n.isMainPage(),blank.icons());
            n.applyState(&disk);
        });
        connect(&n,&MenuNavigator::stateChanged,&disk,[&] { n.applyState(&disk); });
        n.reset();
        QVERIFY(blank.rootControls().isEmpty());
        QVERIFY(blank.icons().isEmpty());
        QCOMPARE(n.title(),QString("待导入绑定"));
        QCOMPARE(disk.pageControls().size(),3);
        auto preview = [&](const QString &file) {
            QImage image(640,640,QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
            QPainter painter(&image);
            disk.renderTo(&painter,image.size());
            painter.end();
            QVERIFY(image.save(file));
        };
        preview("waiting.png");
        QSignalSpy details(&n,&MenuNavigator::detailsRequested);
        n.activate(disk.pageControls().first().toMap());
        QCOMPARE(details.size(),1);
        n.activate(disk.pageControls().last().toMap());
        QCOMPARE(n.title(),QString("离线测试"));
        const auto items = n.controls();
        QCOMPARE(items.size(),4);
        n.activate(items[0].toMap());
        QVERIFY(n.isToggled(items[0].toMap()));
        preview("offline-test.png");
        disk.setKeyboardMenu(true);
        auto tap = [&](int key) { disk.menuKey(key,true); disk.menuKey(key,false); };
        tap(3); tap(10); tap(13); tap(12);
        QCOMPARE(disk.valueOf("level"), .5);
        preview("keyboard-percent.png");
        tap(10);
        QCOMPARE(disk.valueOf("level"), .52);
        tap(3); tap(10); tap(11); tap(0);
        QCOMPARE(disk.valueOf("level"), .52);
        tap(4); tap(10);
        disk.menuKey(12,true);
        disk.menuKey(11,true);
        QTest::qWait(85);
        QVERIFY(disk.m_pendingAxis.x() < -.1 && disk.m_pendingAxis.y() > .1);
        disk.menuKey(11,false);
        const auto diagonal = disk.m_pendingAxis;
        QTest::qWait(50);
        QCOMPARE(disk.m_pendingAxis.x(), diagonal.x());
        QVERIFY(disk.m_pendingAxis.y() > diagonal.y());
        disk.menuKey(12,false);
        const auto stopped = disk.m_pendingAxis;
        QTest::qWait(35);
        QCOMPARE(disk.m_pendingAxis, stopped);
        tap(0);
        tap(4); tap(10); tap(11); tap(14);
        QCOMPARE(disk.valueOf("x"), 0.);
        preview("keyboard-direction.png");
        tap(10);
        QCOMPARE(disk.valueOf("x"), -.05);
        QCOMPARE(disk.valueOf("y"), -.05);
        disk.enterPuppet(items[2].toMap());
        disk.moveStick(1,0);
        QCOMPARE(disk.valueOf("level"), .25);
        disk.exitPuppet();
        disk.enterPuppet(items[3].toMap());
        disk.moveStick(0,1);
        disk.exitPuppet();
        n.pressButton(&disk,items[1].toMap());
        QVERIFY(n.isToggled(items[1].toMap()));
        n.goBack();
        n.releaseButton(&disk);
        QVERIFY(!wire.hasPendingDatagrams());
        QCOMPARE(n.title(),QString("待导入绑定"));
        QVERIFY(n.controls().isEmpty());
    }

    void updateCheck()
    {
        UpdateChecker checker;
        checker.process(404, {});
        QVERIFY(!checker.available());
        QVERIFY(checker.status().contains("未找到"));
        checker.process(200, R"({"tag_name":"v10.2.1"})");
        QVERIFY(checker.available());
        checker.process(200, R"({"tag_name":"v0.1"})");
        QVERIFY(!checker.available());
        checker.process(200,R"({"tag_name":"v10.1.0","prerelease":true})");
        QVERIFY(!checker.available());
        checker.process(200, "invalid");
        QVERIFY(!checker.available());
        checker.process(403, {});
        QVERIFY(checker.status().contains("限制"));
        const QByteArray sample("test installer");
        const QString name = "VRC-MenuTool-v10.2.3-Windows-x64-Setup.exe";
        QJsonObject asset{{"name",name}, {"state","uploaded"}, {"size",int(sample.size())},
            {"digest","sha256:" + QString::fromLatin1(QCryptographicHash::hash(sample,QCryptographicHash::Sha256).toHex())},
            {"browser_download_url",checker.repository()+"/releases/download/v10.2.3/"+name}};
        const auto processAsset = [&](QJsonObject input) {
            checker.process(200,QJsonDocument(QJsonObject{{"tag_name","v10.2.3"},
                {"assets",QJsonArray{input}}}).toJson());
        };
        QSignalSpy notifications(&checker, &UpdateChecker::newVersion);
        processAsset(asset);
        processAsset(asset);
        QCOMPARE(notifications.count(),1);
        QVERIFY(checker.downloadable());
        QFile file(dir.filePath("fake-update.bin"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(sample),sample.size());
        file.close();
        QVERIFY(checker.verified(file.fileName()));
        checker.m_path = file.fileName();
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QByteArray(sample.size(),'x'));
        file.close();
        checker.install();
        QVERIFY(!checker.ready());
        QVERIFY(checker.status().contains("校验失败"));
        auto bad = asset;
        bad["digest"] = "sha256:000";
        processAsset(bad);
        QVERIFY(!checker.downloadable());
        bad = asset;
        bad["browser_download_url"] = "https://example.org/setup.exe";
        processAsset(bad);
        QVERIFY(!checker.downloadable());
        if (qEnvironmentVariableIsSet("TEST_GITHUB_UPDATES")) {
            checker.check();
            QVERIFY(checker.busy());
            QTRY_VERIFY_WITH_TIMEOUT(!checker.busy(), 55000);
            qInfo() << checker.status();
            QVERIFY(!checker.status().contains("无法"));
            QVERIFY(!checker.status().contains("限制"));
        }
        if (qEnvironmentVariableIsSet("TEST_UPDATE_MANIFEST")) {
            // Download only. Never run an installer in this test.
            QFile manifest(qEnvironmentVariable("TEST_UPDATE_MANIFEST"));
            QVERIFY(manifest.open(QIODevice::ReadOnly));
            QStandardPaths::setTestModeEnabled(true);
            checker.selectInstaller(QJsonDocument::fromJson(manifest.readAll()).object());
            checker.m_available = true;
            QVERIFY(checker.downloadable());
            connect(&checker, &UpdateChecker::changed, &checker, [&checker] {
                qInfo() << checker.status();
            });
            checker.download();
            QTRY_VERIFY_WITH_TIMEOUT(!checker.busy(), 150000);
            QVERIFY2(checker.ready(), qPrintable(checker.status()));
            QVERIFY(QFile::remove(checker.m_path));
            QStandardPaths::setTestModeEnabled(false);
        }
    }

    void blueprintBindings()
    {
        QTemporaryDir tmp(dir.filePath("blueprint-XXXXXX"));
        QVERIFY(tmp.isValid());
        const QString a = "avtr_11111111-2222-3333-4444-555555555555";
        const QString b = "avtr_aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee";
        const auto folder = tmp.filePath("新导出目录");
        QVERIFY(QDir().mkpath(folder));
        const auto dbPath = tmp.filePath("library.sqlite");
        auto package = [&](const QString &id, const QString &name) -> QByteArray {
            QFile json(tmp.filePath("source.json"));
            if (!json.open(QIODevice::WriteOnly)) return {};
            json.write(QJsonDocument(QJsonObject{{"name",name},{"controls",QJsonArray{}},{"blueprintId",id}}).toJson());
            json.close();
            return MenuModel::readPackage(json.fileName());
        };
        auto save = [&](QString name, QByteArray data) -> bool {
            QFile out(folder + "/" + name + ".avtrmenu");
            return out.open(QIODevice::WriteOnly) && !data.isEmpty() && out.write(data) == data.size();
        };
        const auto fixture = qEnvironmentVariable("TEST_BLUEPRINT_DIR");
        const auto fromUnity = fixture.isEmpty() ? package(a,"蓝图往返")
            : MenuModel::readPackage(fixture + "/renamed.avtrmenu");
        const auto legacy = fixture.isEmpty() ? package("","无 ID")
            : MenuModel::readPackage(fixture + "/legacy.avtrmenu");
        QVERIFY(save("重命名", fromUnity));
        QVERIFY(save(b, legacy));
        QVERIFY(save("损坏",fromUnity.chopped(5)));
        {
            MenuModel current;
            MenuNavigator n(&current, &sender);
            AvatarBindings db(&current, &n, dbPath);
            QVERIFY(db.exports()->chooseFolder(QUrl::fromLocalFile(folder)));
            QTRY_COMPARE(db.exports()->packages().size(),3);
            QSignalSpy prompt(&db,&AvatarBindings::bindingRequested);
            n.avatarChanged(a);
            QTRY_COMPARE(current.title(),QString("蓝图往返"));
            QCOMPARE(prompt.count(),0);
            QCOMPARE(db.records().size(),1);
            QVERIFY(save("新导出",package(a,"重复导出")));
            db.exports()->refresh();
            QTRY_COMPARE(db.exports()->packages().size(),4);
            QCOMPARE(current.title(),QString("蓝图往返"));
            n.avatarChanged(b);
            QVERIFY(db.needsBinding());
            QTRY_COMPARE(prompt.count(),1);
            QVERIFY(save("晚到",package(b.toUpper(),"测试 B")));
            QTRY_COMPARE_WITH_TIMEOUT(current.title(),QString("测试 B"),6500);
            QCOMPARE(db.records().size(),2);
            QVERIFY(!db.bindFor("avtr_bad",folder+"/新导出.avtrmenu"));
            QVERIFY(db.renameBinding(a, "  自定义 A  "));
            QVERIFY(!db.renameBinding(a, QString(49,'x')));
            QVERIFY(db.bindFor(a,folder+"/新导出.avtrmenu"));
            QCOMPARE(current.title(),QString("测试 B"));
            QVERIFY(db.unbind(b));
            QVERIFY(db.needsBinding());
            n.avatarChanged(a);
            QCOMPARE(current.title(),QString("重复导出"));
        }
        MenuModel current;
        MenuNavigator n(&current, &sender);
        AvatarBindings restored(&current, &n, dbPath);
        QCOMPARE(restored.exports()->folder(),folder);
        QTRY_COMPARE(restored.exports()->packages().size(),5);
        n.avatarChanged(b);
        QVERIFY(restored.needsBinding());
        QVERIFY(restored.bindFor(b,folder+"/晚到.avtrmenu"));
        QCOMPARE(current.title(),QString("测试 B"));
        n.avatarChanged(a);
        QCOMPARE(current.title(),QString("重复导出"));
        QCOMPARE(restored.records().size(),2);
        for (const auto &row : restored.records()) {
            const auto entry = row.toMap();
            QCOMPARE(entry.value("displayName").toString(),entry.value("id") == a ? QString("自定义 A") : QString());
        }
        QVERIFY(restored.renameBinding(a, ""));
        for (const auto &row : restored.records()) QVERIFY(row.toMap().value("displayName").toString().isEmpty());
    }

    void exportDirectoryChange()
    {
        QTemporaryDir tmp(dir.filePath("switch-XXXXXX"));
        QVERIFY(tmp.isValid());
        const QString id = "avtr_98765432-abcd-abcd-abcd-000000000001";
        const auto folder = tmp.filePath("Unity 共享");
        QVERIFY(QDir().mkpath(folder));
        MenuModel current;
        MenuNavigator n(&current,&sender);
        AvatarBindings db(&current,&n,tmp.filePath("switch.sqlite"));
        n.avatarChanged(id);
        QVERIFY(db.needsBinding());
        for (int index = 0; index < 2; ++index) {
            QFile source(tmp.filePath("input.json"));
            QVERIFY(source.open(QIODevice::WriteOnly));
            source.write(QJsonDocument(QJsonObject{{"name",QString::number(index)},{"blueprintId",id},
                                                   {"controls",QJsonArray{}}}).toJson());
            source.close();
            QFile file(folder + "/" + QString::number(index) + ".avtrmenu");
            QVERIFY(file.open(QIODevice::WriteOnly));
            QVERIFY(file.write(MenuModel::readPackage(source.fileName())) > 0);
            QVERIFY(file.flush());
            QVERIFY(file.setFileTime(QDateTime::currentDateTime().addSecs(index * 60 - 120),QFileDevice::FileModificationTime));
        }
        QFile setting(tmp.filePath("export-folder.txt"));
        QVERIFY(setting.open(QIODevice::WriteOnly));
        setting.write(QDir::toNativeSeparators(folder).toUtf8());
        setting.close();
        db.exports()->poll();
        QTRY_COMPARE(current.title(),QString("1"));
        QCOMPARE(db.exports()->folder(),folder);
        QCOMPARE(db.exports()->packages().size(),2);
        QCOMPARE(db.records().size(),1);
    }

    void packageImport()
    {
        QTemporaryDir tmp(dir.filePath("library-XXXXXX"));
        QVERIFY(tmp.isValid());
        const auto path = tmp.filePath("示例菜单.avtrmenu");
        QFile pack(path);
        QVERIFY(pack.open(QIODevice::WriteOnly));
        const auto external = qEnvironmentVariable("TEST_MENU_PACKAGE");
        const auto bytes = MenuModel::readPackage(external.isEmpty() ? dir.filePath("menu.json") : external);
        QVERIFY(!bytes.isEmpty());
        QCOMPARE(pack.write(bytes), bytes.size());
        pack.close();
        MenuModel current;
        MenuNavigator n(&current, &sender);
        const auto dbFile = tmp.filePath("import.sqlite");
        QVariantMap icons;
        QString backup;
        QVariantList controls;
        {
            AvatarBindings db(&current, &n, dbFile);
            n.avatarChanged("avtr_package");
            QVERIFY2(db.selectMenu("avtr_package", path), qPrintable(db.error()));
            icons = current.icons();
            controls = current.rootControls();
            QVERIFY(!controls.isEmpty());
            QVERIFY(current.parameterCount() > 0);
            if (!external.isEmpty()) {
                QVERIFY(!icons.isEmpty());
                qInfo() << "Package icons" << icons.size() << "parameters" << current.parameterCount();
                QImage image;
                QVERIFY(image.loadFromData(icons.first().toByteArray()));
            }
            QVERIFY(pack.open(QIODevice::WriteOnly));
            pack.write(bytes.first(bytes.size()-5));
            pack.close();
            QVERIFY(!db.selectMenu("avtr_package", path));
            QCOMPARE(current.rootControls(), controls);
            QVERIFY(pack.remove());
            backup = db.backupLibrary(tmp.path());
            QVERIFY(QFileInfo::exists(backup));
        }
        MenuNavigator next(&current, &sender);
        AvatarBindings restored(&current, &next, backup);
        current.clear("empty");
        next.avatarChanged("avtr_package");
        QCOMPARE(current.rootControls(), controls);
        QCOMPARE(current.icons(), icons);
    }

    void migrateFixture()
    {
        const auto base = qEnvironmentVariable("TEST_LIBRARY_FIXTURE");
        if (base.isEmpty()) return;
        const auto target = base + "/Local/menu-library.sqlite";
        QVERIFY(!QFile::exists(target));
        QSettings ini(base + "/Local/settings.ini", QSettings::IniFormat);
        MenuLibrary library;
        QVERIFY(library.open(target, &ini, base + "/LocalLow"));
        QSqlQuery q(library.db);
        QVERIFY(q.exec("SELECT package FROM avatar_menus"));
        int count = 0;
        while (q.next()) {
            MenuModel loaded;
            QVERIFY(loaded.loadPackage(q.value(0).toByteArray()));
            qInfo() << "Migrated icons" << loaded.icons().size() << "parameters" << loaded.parameterCount();
            ++count;
        }
        QVERIFY(count > 0);
    }

    void migrateLibrary()
    {
        QTemporaryDir tmp(dir.filePath("library-XXXXXX"));
        QVERIFY(tmp.isValid());
        auto iniPath = tmp.filePath("settings.ini");
        QSettings old(iniPath, QSettings::IniFormat);
        old.setValue("memory/avtr_old/7", QByteArray(R"({"name":"便装","values":{"Hat":1}})"));
        old.sync();
        {
            MenuLibrary source;
            source.db = QSqlDatabase::addDatabase("QSQLITE", "legacy_fixture");
            source.db.setDatabaseName(tmp.filePath("avatar-menus.sqlite"));
            QVERIFY(source.db.open());
            QSqlQuery q(source.db);
            QVERIFY(q.exec("CREATE TABLE avatar_menus(avatar_id TEXT, menu_path TEXT)"));
            q.prepare("INSERT INTO avatar_menus VALUES('avtr_old',?)");
            q.addBindValue(dir.filePath("menu.json"));
            QVERIFY(q.exec());
        }
        {
            AppSettings migrated(iniPath);
            QCOMPARE(migrated.memory("avtr_old", 7).value("name").toString(), QString("便装"));
            QVERIFY(migrated.saveMemory("avtr_old", 7, {{"name","更新"}}));
            MenuModel current;
            MenuNavigator n(&current, &sender);
            AvatarBindings db(&current, &n, tmp.filePath("menu-library.sqlite"));
            n.avatarChanged("avtr_old");
            QVERIFY(!db.needsBinding());
            QVERIFY(!current.rootControls().isEmpty());
            QVERIFY(db.unbind("avtr_old"));
        }
        AppSettings reopened(iniPath);
        QCOMPARE(reopened.memory("avtr_old", 7).value("name").toString(), QString("更新"));
        MenuModel current;
        MenuNavigator n(&current, &sender);
        AvatarBindings db(&current, &n, tmp.filePath("menu-library.sqlite"));
        n.avatarChanged("avtr_old");
        QVERIFY(db.needsBinding());
    }

    void windowPositions()
    {
        const QRect left(-1920, -120, 1920, 1040), main(0, 0, 1366, 728);
        const QRect frame(-1600, -75, 860, 900);
        QCOMPARE(WindowPlacement::position(frame, left, left, frame.size(), true, true), frame.topLeft());
        const QSize small(860, 728);
        QCOMPARE(WindowPlacement::position(frame, left, main, small, false, true), QPoint(253, 0));
        const QRect rearranged(1920, 0, 1920, 1040);
        QCOMPARE(WindowPlacement::position(frame, left, rearranged, frame.size(), true, true), QPoint(2240,45));
        const QRect scaled(0, 40, 1280, 900);
        const auto mapped = WindowPlacement::position(frame, left, scaled, frame.size(), true, true);
        QVERIFY(scaled.contains(QRect(mapped, frame.size())));
        const auto bad = WindowPlacement::position({-32000,-32000,474,600}, main, main, {474,600}, true, false);
        QVERIFY(main.contains(QRect(bad, QSize(474,600))));

        const auto file = dir.filePath("positions.ini");
        const auto area = QGuiApplication::primaryScreen()->availableGeometry();
        const auto point = area.topLeft() + QPoint(80,95);
        {
            AppSettings prefs(file);
            QWindow window;
            window.setFlags(Qt::FramelessWindowHint);
            window.resize(200,180);
            prefs.trackWindow(&window, nullptr);
            window.show();
            window.setFramePosition(point);
            QTRY_COMPARE(window.framePosition(), point);
            window.hide();
        }
        AppSettings prefs(file);
        QWindow reopened;
        reopened.setFlags(Qt::FramelessWindowHint);
        reopened.resize(200,180);
        prefs.trackWindow(&reopened, nullptr);
        reopened.show();
        QTRY_COMPARE(reopened.framePosition(), point);
    }

    void singleInstance()
    {
        const auto name = QString("Local\\VRCM-Test-%1").arg(QCoreApplication::applicationPid()).toStdWString();
        {
            SingleInstance primary(name.c_str());
            QCOMPARE(primary.result(), SingleInstance::Primary);
            SingleInstance early(name.c_str());
            QCOMPARE(early.result(), SingleInstance::Forwarded);
            QWinEventNotifier notifier(primary.event());
            int requests = 0;
            connect(&notifier, &QWinEventNotifier::activated, this, [&] { ++requests; });
            QTRY_COMPARE(requests, 1);
            SingleInstance other(name.c_str());
            QCOMPARE(other.result(), SingleInstance::Forwarded);
            QTRY_COMPARE(requests, 2);
            QProcess child;
            child.start(QCoreApplication::applicationFilePath(),
                        {"--test-activation", QString::number(QCoreApplication::applicationPid())});
            QVERIFY(child.waitForFinished(5000));
            QCOMPARE(child.exitStatus(), QProcess::NormalExit);
            QCOMPARE(child.exitCode(), 0);
            QTRY_COMPARE(requests, 3);
        }
        SingleInstance restart(name.c_str());
        QCOMPARE(restart.result(), SingleInstance::Primary);
    }

    void followStart()
    {
        FollowStart::State state;
        QVERIFY(!state.advance({}));
        QVERIFY(state.advance({111, 0}));
        QVERIFY(!state.advance({111, 0}));
        QVERIFY(state.advance({111, 222}));
        QVERIFY(!state.advance({0, 222}));
        QVERIFY(state.advance({333, 222}));
        QVERIFY(!state.advance({}));
        QVERIFY(state.advance({0, 444}));
        QVERIFY(state.advance({0, 555}));
        QVERIFY(!state.advance({0, 555}));
    }

    void trayRegistration()
    {
        if (QGuiApplication::platformName() != "windows") QSKIP("Requires a Windows taskbar");
        QWindow window;
        TrayController tray;
        tray.attach(&window);
        QTRY_VERIFY(tray.available());
        NOTIFYICONIDENTIFIER id{};
        id.cbSize = sizeof(id);
        id.hWnd = reinterpret_cast<HWND>(tray.winId());
        id.uID = 1;
        RECT rect{};
        const auto hr = Shell_NotifyIconGetRect(&id, &rect);
        qInfo() << "Tray geometry" << hr << rect.left << rect.top << rect.right << rect.bottom;
        NOTIFYICONDATAW info{};
        info.cbSize = sizeof(info);
        info.hWnd = id.hWnd;
        info.uID = id.uID;
        QVERIFY(Shell_NotifyIconW(NIM_MODIFY, &info));
        QVERIFY(Shell_NotifyIconW(NIM_DELETE, &info));
        QVERIFY(!Shell_NotifyIconW(NIM_MODIFY, &info));
        PostMessageW(id.hWnd, tray.m_taskbarCreated, 0, 0);
        QTRY_VERIFY(Shell_NotifyIconW(NIM_MODIFY, &info));
    }

    void independentScaleMigration()
    {
        const auto path = dir.filePath("scale-migration.ini");
        {
            AppSettings settings(path);
            settings.setDiskScale(.45);
        }
        AppSettings settings(path);
        QCOMPARE(settings.diskScale(), .45);
        QCOMPARE(settings.vrDiskScale(), 1.);
        QSignalSpy changes(&settings, &AppSettings::vrDiskScaleChanged);
        settings.setVrDiskScale(1.1);
        QCOMPARE(changes.count(), 0);
        settings.setVrDiskScale(.4);
        settings.setVrDiskScale(.5);
        QCOMPARE(changes.count(), 1);
        QCOMPARE(settings.vrDiskScale(), .6);
        QCOMPARE(settings.diskScale(), .45);
    }

    void desktopSettings()
    {
        const auto ini = dir.filePath("input.ini");
        {
            AppSettings settings(ini);
            QVERIFY(settings.passMouse());
            QVERIFY(!settings.hotkeyVrchatOnly());
            QVERIFY(settings.wantsFollowStart());
            QVERIFY(settings.keyboardActive());
            settings.setKeyboardVrchatOnly(true);
            QVERIFY(!settings.keyboardActive());
            QVERIFY(!settings.hotkeyVrchatOnly());
            settings.setChatRunning(true);
            QVERIFY(settings.keyboardActive());
            settings.setKeyboardMenu(false);
            QVERIFY(!settings.keyboardActive());
            settings.setKeyboardMenu(true);
            settings.setChatRunning(false);
            QVERIFY(!settings.keyboardActive());
            settings.setPassMouse(false);
            settings.setHotkeyVrchatOnly(true);
        }
        AppSettings settings(ini);
        QVERIFY(!settings.passMouse());
        QVERIFY(settings.hotkeyVrchatOnly());
        QVERIFY(settings.keyboardVrchatOnly());
        QVERIFY(!settings.keyboardActive());
        QSettings(ini, QSettings::IniFormat).setValue("followStartEnabled", false);
        AppSettings disabled(ini);
        QVERIFY(!disabled.wantsFollowStart());
    }

    void memorySlots()
    {
        const auto ini = dir.filePath("memory.ini");
        AppSettings settings(ini);
        MenuNavigator n(&model, &sender);
        n.setAppSettings(&settings);
        n.reset();
        auto open = [&] {
            n.openSettings();
            n.activate(n.controls().at(2).toMap());
            n.activate(n.controls().last().toMap());
        };
        auto save = [&] { n.activate(n.controls().last().toMap()); };
        auto apply = [&] { n.activate(n.controls().first().toMap()); };
        open();
        save();
        apply();
        QVERIFY(!wire.hasPendingDatagrams());
        n.avatarChanged("avtr_first");
        QCOMPARE(n.memoryNames().last(), QString("配置8"));
        QVERIFY(n.renameMemory("avtr_first", 7, "日常"));
        n.receiveValue("/avatar/parameters/Hat", 1);
        n.receiveValue("/avatar/parameters/Style", 2);
        n.receiveValue("/avatar/parameters/Size", .625);
        n.receiveValue("/avatar/parameters/Unrelated", 42);
        open();
        QCOMPARE(n.title(), QString("日常"));
        save();
        QVERIFY(!wire.hasPendingDatagrams());
        n.avatarChanged("avtr_second");
        QVERIFY(!n.renameMemory("avtr_first", 7, "错误模型"));
        QCOMPARE(n.memoryNames().last(), QString("配置8"));
        open();
        apply();
        QVERIFY(!wire.hasPendingDatagrams());
        n.receiveValue("/avatar/parameters/Hat", 0);
        save();
        apply();
        QVERIFY(packet().contains(",F"));
        AppSettings reloaded(ini);
        n.setAppSettings(&reloaded);
        n.avatarChanged("avtr_first");
        open();
        QCOMPARE(n.title(), QString("日常"));
        n.beginSnapshot();
        apply();
        const auto hat = packet(), size = packet(), style = packet();
        QVERIFY(hat.startsWith("/avatar/parameters/Hat") && hat.contains(",T"));
        QVERIFY(size.contains(",f") && size.endsWith(QByteArray::fromHex("3f200000")));
        QVERIFY(style.contains(",i") && style.endsWith(QByteArray::fromHex("00000002")));
        QVERIFY(!wire.hasPendingDatagrams());
        QVERIFY(n.renameMemory("avtr_first", 7, ""));
        QCOMPARE(n.title(), QString("配置8"));
        QCOMPARE(reloaded.memory("avtr_first", 7).value("values").toMap().size(), 3);
    }

    void launcherSettings()
    {
        const auto ini = dir.filePath("launch.ini");
        const auto exe = QUrl::fromLocalFile(QCoreApplication::applicationFilePath());
        AppSettings settings(ini);
        QCOMPARE(settings.apps().size(), 3);
        QVERIFY(!settings.chooseApp(-1, QUrl("https://example.com/tool.exe")));
        QVERIFY(!settings.launchApp(-1));
        QDesktopServices::setUrlHandler("steam", this, "captureUrl");
        QDesktopServices::setUrlHandler("file", this, "captureUrl");
        const auto cleanup = qScopeGuard([] {
            QDesktopServices::unsetUrlHandler("steam");
            QDesktopServices::unsetUrlHandler("file");
        });
        for (int i = 0; i < 3; ++i) {
            const auto row = settings.apps().at(i).toMap();
            if (!row.contains("steam")) continue;
            QVERIFY(settings.launchApp(i));
            QCOMPARE(intercepted, QUrl("steam://rungameid/" + row.value("steam").toString()));
        }
        QVERIFY(settings.chooseApp(0, exe));
        QVERIFY(settings.launchApp(0));
        QCOMPARE(intercepted, exe);
        QCOMPARE(settings.apps().first().toMap().value("name").toString(), QString("VRChat"));
        for (int i = 0; i < 3; ++i) QVERIFY(settings.chooseApp(-1, exe));
        AppSettings restored(ini);
        QCOMPARE(restored.apps().size(), 6);
        QCOMPARE(restored.apps().first().toMap().value("path").toString(), exe.toLocalFile());
        MenuNavigator pages(&model, &sender);
        pages.setAppSettings(&restored);
        pages.openSettings();
        pages.activate(pages.controls().at(1).toMap());
        QCOMPARE(pages.controls().size(), 7);
        pages.activate(pages.controls().at(5).toMap());
        QCOMPARE(pages.controls().first().toMap().value("appIndex").toInt(), 5);
        while (!restored.apps().isEmpty()) restored.removeApp(0);
        QCOMPARE(pages.controls().size(), 1);
        AppSettings empty(ini);
        QVERIFY(empty.apps().isEmpty());
    }

    void doubleR()
    {
        DoubleCtrlRDetector detector(true);
        QVERIFY(!detector.sample(true, true, 0)); // held at startup
        QVERIFY(!detector.sample(false, true, 20));
        QVERIFY(!detector.sample(true, true, 30));
        QVERIFY(!detector.sample(true, true, 100));
        QVERIFY(!detector.sample(true, true, 3000));
        QVERIFY(!detector.sample(false, true, 3100));
        QVERIFY(!detector.sample(true, true, 3200));
        QVERIFY(!detector.sample(false, true, 3240));
        QVERIFY(detector.sample(true, true, 3600));
        QVERIFY(!detector.sample(false, true, 3620));
        QVERIFY(!detector.sample(true, true, 3700));
        QVERIFY(!detector.sample(false, true, 3710));
        QVERIFY(detector.sample(true, true, 3800));
        QVERIFY(!detector.sample(false, true, 3810));
        QVERIFY(!detector.sample(true, true, 4000));
        QVERIFY(!detector.sample(false, true, 4050));
        QVERIFY(!detector.sample(true, true, 4401));
    }

    void backgroundToggle()
    {
        QWindow disk, other;
        disk.resize(140, 140);
        other.resize(100, 100);
        disk.setOpacity(0);
        other.setOpacity(0);
        TrayController tray;
        tray.attach(&disk);
        disk.show();
        other.show();
        other.requestActivate();
        QTRY_VERIFY(!disk.isActive());

        GlobalHotkey keys;
        if (QGuiApplication::platformName() == "windows") {
            QVERIFY(keys.m_systemHotkey || keys.m_registered);
        }
        if (keys.m_registered) {
            UINT count = 0;
            QCOMPARE(GetRegisteredRawInputDevices(nullptr, &count, sizeof(RAWINPUTDEVICE)), 0u);
            std::vector<RAWINPUTDEVICE> devices(count);
            QCOMPARE(GetRegisteredRawInputDevices(devices.data(), &count, sizeof(RAWINPUTDEVICE)), count);
            QVERIFY(std::any_of(devices.begin(), devices.end(), [&](const RAWINPUTDEVICE &entry) {
                return entry.usUsagePage == 1 && entry.usUsage == 6 &&
                       (entry.dwFlags & RIDEV_INPUTSINK) &&
                       entry.hwndTarget == reinterpret_cast<HWND>(keys.winId());
            }));
        }
        connect(&keys, &GlobalHotkey::doublePressed, &tray, &TrayController::toggleFromHotkey);
        QSignalSpy events(&keys, &GlobalHotkey::doublePressed);
        if (keys.m_systemHotkey) {
            for (int i = 0; i < 4; ++i) {
                QVERIFY(PostMessageW(reinterpret_cast<HWND>(keys.winId()), WM_HOTKEY,
                                     keys.hotkeyId, MAKELPARAM(MOD_CONTROL, 'R')));
                QTRY_COMPARE(events.size(), (i + 1) / 2);
            }
            QTRY_COMPARE(disk.visibility(), QWindow::Windowed);
            events.clear();
        }
        for (quint32 t : {0u, 110u}) {
            keys.handleKey('R', true, t);
            keys.handleKey('R', false, t + 30);
        }
        QCoreApplication::processEvents();
        QCOMPARE(events.size(), 0);
        for (int i = 0; i < 6; ++i) {
            const quint32 start = 1000 * (i + 1);
            const auto ctrl = i ? VK_RCONTROL : VK_LCONTROL;
            keys.handleKey(ctrl, true, start - 10);
            keys.handleKey('R', true, start);
            keys.handleKey('R', true, start + 20);
            keys.handleKey('R', false, start + 40);
            if (i) {
                keys.handleKey(ctrl, false, start + 55);
                keys.handleKey(ctrl, true, start + 105);
            }
            keys.handleKey('R', true, start + 130);
            keys.handleKey('R', false, start + 165);
            keys.handleKey(ctrl, false, start + 180);
            QTRY_COMPARE(events.size(), i + 1);
            QTRY_COMPARE(tray.isShown(), bool(i % 2));
            QTRY_COMPARE(disk.visibility(), i % 2 ? QWindow::Windowed : QWindow::Minimized);
            if (QGuiApplication::platformName() == "windows") {
                const auto hwnd = reinterpret_cast<HWND>(disk.winId());
                QTRY_VERIFY(IsWindowVisible(hwnd));
                QTRY_COMPARE(bool(IsIconic(hwnd)), !(i % 2));
            }
        }
        if (QGuiApplication::platformName() == "windows")
            QVERIFY(GetWindowLongPtrW(reinterpret_cast<HWND>(disk.winId()), GWL_EXSTYLE) & WS_EX_TOPMOST);
    }

    void trayActions()
    {
        const auto icon = QApplication::windowIcon();
        for (int px : {16, 20, 24, 32, 40, 48, 64, 96, 128, 256}) {
            QVERIFY(icon.availableSizes().contains(QSize(px, px)));
            QVERIFY(!icon.pixmap(px).isNull());
        }
        QWindow window;
        window.resize(160, 160);
        window.setOpacity(0);
        TrayController tray;
        tray.attach(&window);
        window.show();
        if (!tray.available() && QGuiApplication::platformName() == "windows")
            QVERIFY(tray.m_retry.isActive());
        const auto actions = tray.m_menu.actions();
        QCOMPARE(actions.size(), 5);
        QCOMPARE(actions.first()->text(), QString("隐藏圆盘"));
        actions.first()->trigger();
        if (tray.available()) QTRY_VERIFY(!window.isVisible());
        else QTRY_COMPARE(window.visibility(), QWindow::Minimized);
        QCOMPARE(actions.first()->text(), QString("显示圆盘"));
        if (tray.available())
            PostMessageW(reinterpret_cast<HWND>(tray.winId()), WM_APP + 37, 0, NIN_SELECT);
        else
            tray.restore();
        QTRY_COMPARE(window.visibility(), QWindow::Windowed);
        tray.restore();
        QVERIFY(window.isVisible());
        if (QGuiApplication::platformName() == "windows") {
            const auto hwnd = reinterpret_cast<HWND>(window.winId());
            QVERIFY(GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST);
        }
        window.showMinimized();
        QTRY_COMPARE(window.visibility(), QWindow::Minimized);
        tray.toggle();
        QTRY_COMPARE(window.visibility(), QWindow::Windowed);
        window.setPosition(-32000, -32000);
        actions[2]->trigger();
        QTRY_VERIFY(QGuiApplication::screenAt(window.geometry().center()) != nullptr);
        QSignalSpy quitting(&tray, &TrayController::quitRequested);
        actions.last()->trigger();
        QCOMPARE(quitting.size(), 1);
    }

    void qmlSmoke()
    {
        qmlRegisterType<RadialMenu>("VRCMenuTool", 1, 0, "RadialMenu");
        AppSettings settings(dir.filePath("settings.ini"));
        nav.setAppSettings(&settings);
        AvatarBindings bindings(&model, &nav, dir.filePath("qml.sqlite"));
        vr.setAppSettings(&settings);
        ClickThrough clickThrough;
        GlobalHotkey desktopInput(false);
        clickThrough.bindInput(&desktopInput);
        SoundPlayer sounds;
        OscQuery query;
        TrayController tray;
        UpdateChecker updates;
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("updates", &updates);
        auto *ctx = engine.rootContext();
        ctx->setContextProperty("avatarBindings", &bindings);
        ctx->setContextProperty("trayController", &tray);
        ctx->setContextProperty("oscQuery", &query);
        ctx->setContextProperty("navigator", &nav);
        ctx->setContextProperty("appSettings", &settings);
        connect(this, &MenuTests::doublePressed, &tray, &TrayController::toggleFromHotkey);
        ctx->setContextProperty("menuModel", &model);
        ctx->setContextProperty("vrOverlay", &vr);
        ctx->setContextProperty("soundPlayer", &sounds);
        ctx->setContextProperty("oscSender", &sender);
        ctx->setContextProperty("oscReceiver", &receiver);
        ctx->setContextProperty("clickThrough", &clickThrough);
        engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
        engine.load(QUrl("qrc:/qml/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(
            engine.rootObjects().first()->property("mainWindow").value<QObject *>());
        QVERIFY(window);
        QCOMPARE(window->title(), QString("VRC-MenuTool"));
        auto *menu = window->findChild<RadialMenu *>();
        QVERIFY(menu);
        QVERIFY(settings.passMouse());
        QVERIFY(!settings.hotkeyVrchatOnly());
        QVERIFY(window->flags().testFlag(Qt::WindowTransparentForInput));
        QVERIFY(window->flags().testFlag(Qt::WindowDoesNotAcceptFocus));
        if (QGuiApplication::platformName() == "windows") {
            QTest::qWait(100);
            const auto disk = reinterpret_cast<HWND>(window->winId());
            const auto gear = QPoint(window->width()/2 + 140, window->height()/2 - 193) * window->devicePixelRatio();
            POINT point{gear.x(), gear.y()};
            QVERIFY(ClientToScreen(disk, &point));
            // Release Alt inside the disk. A render pass may replay Qt's last
            // hover position after the raw cursor has already changed sectors.
            desktopInput.altInput(true);
            const auto oldHover = QPointF(menu->width()/2, menu->height()/2);
            QHoverEvent stale(QEvent::HoverMove, oldHover, oldHover, oldHover);
            menu->hoverMoveEvent(&stale);
            desktopInput.altInput(false);
            desktopInput.pointerMoved(QPoint(point.x, point.y));
            const auto tracked = menu->m_cursorPos;
            QCOMPARE(menu->m_hover, 1);
            menu->hoverMoveEvent(&stale);
            QCOMPARE(menu->m_cursorPos, tracked);
            QCOMPARE(menu->m_hover, 1);
            // A late Qt leave must not clear the newer passive cursor.
            QHoverEvent leave(QEvent::HoverLeave, oldHover, oldHover, oldHover);
            menu->hoverLeaveEvent(&leave);
            QVERIFY(menu->m_cursorValid);
            QCOMPARE(menu->m_cursorPos, tracked);
            QCOMPARE(menu->m_hover, 1);
            // A real exit must still clear it, and re-entry needs no click.
            menu->observePointer(QPointF(-100, -100), Qt::NoButton, Qt::NoButton);
            QVERIFY(!menu->m_cursorValid);
            QCOMPARE(menu->m_hover, -1);
            menu->observePointer(tracked, Qt::NoButton, Qt::NoButton);
            QVERIFY(menu->m_cursorValid);
            // Releasing Alt must retire the native press before passive delivery resumes.
            desktopInput.altInput(true);
            const QPoint gearLocal = gear / window->devicePixelRatio();
            QMouseEvent held(QEvent::MouseButtonPress, gearLocal, gearLocal, window->mapToGlobal(gearLocal),
                             Qt::LeftButton, Qt::LeftButton, Qt::AltModifier);
            QCoreApplication::sendEvent(window, &held);
            QCOMPARE(menu->m_pressed, 1);
            desktopInput.pointerInput(Qt::LeftButton, QPoint(point.x, point.y));
            desktopInput.altInput(false);
            QCOMPARE(menu->m_pressed, -1);
            QVERIFY(window->mouseGrabberItem() != menu);
            desktopInput.pointerInput(Qt::NoButton, QPoint(point.x, point.y));
            QVERIFY(nav.isMainPage());
            desktopInput.pointerMoved(QPoint(point.x, point.y));
            QCOMPARE(menu->m_hover, 1);
            desktopInput.pointerInput(Qt::LeftButton, QPoint(point.x, point.y));
            desktopInput.pointerInput(Qt::NoButton, QPoint(point.x, point.y));
            QCOMPARE(nav.title(), QString("快捷设置"));
            nav.goRoot();
            for (bool altFirst : {false, true}) {
                const auto origin = window->position();
                const auto center = QPoint(window->width()/2, window->height()/2);
                const auto start = window->mapToGlobal(center);
                const auto delta = QPoint(32, -24);
                desktopInput.altInput(true);
                QMouseEvent down(QEvent::MouseButtonPress, center, center, start,
                                 Qt::LeftButton, Qt::LeftButton, Qt::AltModifier);
                QCoreApplication::sendEvent(window, &down);
                QVERIFY(menu->m_movingWindow);
                QMouseEvent drag(QEvent::MouseMove, center + delta, center + delta, start + delta,
                                 Qt::NoButton, Qt::LeftButton, Qt::AltModifier);
                QCoreApplication::sendEvent(window, &drag);
                QVERIFY((window->position() - origin - delta).manhattanLength() <= 2);
                if (altFirst) desktopInput.altInput(false);
                QMouseEvent up(QEvent::MouseButtonRelease, center, center, start + delta,
                               Qt::LeftButton, Qt::NoButton, altFirst ? Qt::NoModifier : Qt::AltModifier);
                QCoreApplication::sendEvent(window, &up);
                if (!altFirst) desktopInput.altInput(false);
                QVERIFY(!menu->m_movingWindow);
                POINT moved{gear.x(), gear.y()};
                QVERIFY(ClientToScreen(disk, &moved));
                const QPoint target(moved.x, moved.y);
                desktopInput.pointerMoved(target);
                QVERIFY(menu->m_cursorValid);
                QCOMPARE(menu->m_hover, 1);
                desktopInput.pointerInput(Qt::LeftButton, target);
                desktopInput.pointerInput(Qt::NoButton, target);
                QCOMPARE(nav.title(), QString("快捷设置"));
                nav.goRoot();
                window->setPosition(origin);
            }
            for (int i = 0; i < 14; ++i) {
                desktopInput.altInput(true);
                QVERIFY(clickThrough.altHeld());
                desktopInput.altInput(false);
                QVERIFY(!clickThrough.altHeld());
                POINT check = point;
                QVERIFY(ScreenToClient(disk, &check));
                const auto pos = QPoint(check.x, check.y) / window->devicePixelRatio();
                if (!window->mask().contains(pos) || pos != gear / window->devicePixelRatio())
                    qInfo() << "Alt transition" << i << gear << pos << window->geometry()
                            << window->mask().boundingRect() << window->devicePixelRatio();
                desktopInput.pointerMoved(QPoint(point.x, point.y));
                QVERIFY(menu->m_cursorValid);
                QCOMPARE(menu->m_hover, 1);
                desktopInput.pointerInput(Qt::LeftButton, QPoint(point.x, point.y));
                desktopInput.pointerInput(Qt::NoButton, QPoint(point.x, point.y));
                QCOMPARE(nav.title(), QString("快捷设置"));
                nav.goRoot();
            }
        }
        if (QGuiApplication::platformName() == "windows" && qEnvironmentVariableIsSet("TEST_DISK_INPUT")) {
            QVERIFY(desktopInput.rawAvailable());
            desktopInput.setShortcutEnabled(true);
            desktopInput.setShortcutEnabled(false);
            QVERIFY(desktopInput.rawAvailable());
            QTest::qWait(150);
            const auto disk = reinterpret_cast<HWND>(window->winId());
            const auto old = QCursor::pos();
            auto restorePos = qScopeGuard([old] { QCursor::setPos(old); });
            const auto gear = window->mapToGlobal(QPoint(window->width()/2 + 140, window->height()/2 - 193));
            QPushButton below("Input test");
            below.setWindowFlags(Qt::FramelessWindowHint | Qt::Window);
            below.setGeometry(QRect(gear - QPoint(80,50), QSize(160,100)));
            below.show();
            below.activateWindow();
            const auto target = reinterpret_cast<HWND>(below.winId());
            QTRY_VERIFY(GetForegroundWindow() == target);
            tray.toggleFromHotkey();
            QTest::qWait(200);
            tray.toggleFromHotkey();
            QTest::qWait(250);
            QVERIFY(GetForegroundWindow() == target);
            auto *details = window->findChild<QQuickWindow *>("settingsWindow");
            QVERIFY(details && !details->flags().testFlag(Qt::WindowTransparentForInput));
            QVERIFY(!details->flags().testFlag(Qt::WindowDoesNotAcceptFocus));
            QCursor::setPos(gear);
            QTest::qWait(100);
            POINT p{};
            GetCursorPos(&p);
            QVERIFY(WindowFromPoint(p) == target);
            QSignalSpy clicked(&below, &QPushButton::clicked);
            mouse_event(MOUSEEVENTF_LEFTDOWN, 0,0,0,0);
            QTest::qWait(55);
            mouse_event(MOUSEEVENTF_LEFTUP, 0,0,0,0);
            QTRY_COMPARE(clicked.size(), 1);
            QTRY_COMPARE(nav.title(), QString("快捷设置"));
            QVERIFY(GetForegroundWindow() == target);
            nav.goRoot();
            keybd_event(VK_MENU, 0, 0, 0);
            QTest::qWait(120);
            const bool hit = WindowFromPoint(p) == disk;
            if (hit) {
                mouse_event(MOUSEEVENTF_LEFTDOWN, 0,0,0,0);
                QTest::qWait(45);
                mouse_event(MOUSEEVENTF_LEFTUP, 0,0,0,0);
                QTest::qWait(80);
            }
            keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0);
            QTest::qWait(100);
            QVERIFY(hit);
            QCOMPARE(clicked.size(), 1);
            QCOMPARE(nav.title(), QString("快捷设置"));
            nav.goRoot();
            QTest::qWait(100);
            QCursor::setPos(gear);
            GetCursorPos(&p);
            QVERIFY(WindowFromPoint(p) == target);
            mouse_event(MOUSEEVENTF_LEFTDOWN, 0,0,0,0);
            mouse_event(MOUSEEVENTF_LEFTUP, 0,0,0,0);
            QTRY_COMPARE_WITH_TIMEOUT(clicked.size(), 2, 1200);
            QTRY_COMPARE_WITH_TIMEOUT(nav.title(), QString("快捷设置"), 1200);
            nav.goRoot();
            // Release over the gear, then move across the hub without any clicks.
            // Wait through multiple Qt Quick frames at each point.
            QCursor::setPos(gear);
            keybd_event(VK_MENU, 0, 0, 0);
            QTest::qWait(100);
            keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0);
            QTest::qWait(100);
            QVERIFY(!menu->acceptHoverEvents());
            for (const auto &offset : {QPoint(-140,-193), QPoint(0,0), QPoint(140,-193)}) {
                const auto local = QPoint(window->width()/2, window->height()/2) + offset;
                QCursor::setPos(window->mapToGlobal(local));
                QTest::qWait(170);
                QVERIFY(menu->m_cursorValid);
                const auto expected = menu->mapFromScene(local);
                QVERIFY((menu->m_cursorPos - expected).manhattanLength() < 4);
                QCOMPARE(menu->m_hover, qMax(-1, menu->hitTest(expected)));
            }
            QCOMPARE(clicked.size(), 2);
            // Alt alone, including repeated switches with the cursor stationary.
            for (int round = 0; round < 3; ++round) {
                keybd_event(VK_MENU, 0, 0, 0);
                QTest::qWait(85);
                const bool blocked = WindowFromPoint(p) == disk;
                keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0);
                QTest::qWait(70);
                QVERIFY(blocked);
                QCursor::setPos(gear);
                GetCursorPos(&p);
                QVERIFY(WindowFromPoint(p) == target);
                mouse_event(MOUSEEVENTF_LEFTDOWN, 0,0,0,0);
                mouse_event(MOUSEEVENTF_LEFTUP, 0,0,0,0);
                QTRY_COMPARE_WITH_TIMEOUT(clicked.size(), 3 + round, 1200);
                QTRY_COMPARE_WITH_TIMEOUT(nav.title(), QString("快捷设置"), 1200);
                nav.goRoot();
            }
        }
        sender.setTarget(QString("127.0.0.1:%1").arg(wire.localPort()));
        QVERIFY(menu->keyboardMenu());
        settings.setKeyboardVrchatOnly(true);
        QVERIFY(!menu->keyboardMenu());
        settings.setChatRunning(true);
        QVERIFY(menu->keyboardMenu());
        settings.setChatRunning(false);
        QVERIFY(!menu->keyboardMenu());
        settings.setKeyboardVrchatOnly(false);
        QVERIFY(menu->keyboardMenu());
        QVERIFY(!vr.m_menu->keyboardMenu());
        QCOMPARE(menu->shortcut(0),0);
        QCOMPARE(menu->shortcut(1),9);
        for (int i = 1; i <= 8; ++i) QCOMPARE(menu->shortcut(i+1),i);
        auto key = [&](int n, bool down = true) {
            desktopInput.menuKey(n,down);
            QCoreApplication::processEvents();
        };
        key(7);
        QCOMPARE(menu->m_armed,8);
        QVERIFY(nav.isMainPage());
        key(10);
        QVERIFY(!nav.isMainPage());
        key(0);
        QCOMPARE(menu->m_armed,0);
        key(10);
        QVERIFY(nav.isMainPage());
        key(4);
        key(10);
        QVERIFY(packet().contains("/Wave"));
        key(10,false);
        QCOMPARE(packet().right(4),QByteArray(4,0));
        QVERIFY(!settings.quickSelect());
        settings.setQuickSelect(true);
        key(4);
        QVERIFY(packet().contains("/Wave"));
        key(4,false);
        QCOMPARE(packet().right(4),QByteArray(4,0));
        key(9); key(1);
        QVERIFY(nav.title() != QString("快捷设置"));
        key(0); key(0,false);
        QCOMPARE(nav.title(),QString("快捷设置"));
        key(1); key(0);
        QTRY_VERIFY_WITH_TIMEOUT(nav.isMainPage(), 1200);
        key(0,false);
        QVERIFY(nav.isMainPage());
        key(9); key(1);
        vr.m_triggerHeld = true;
        vr.handleHit(0);
        QTRY_VERIFY_WITH_TIMEOUT(nav.isMainPage(), 1200);
        vr.processInput(0,0,0,false,false);
        settings.setQuickSelect(false);
        key(9);
        key(10);
        QCOMPARE(nav.title(),QString("快捷设置"));
        settings.setDiskScale(.6);
        key(1); key(10); key(1); key(10); key(13);
        QCOMPARE(settings.diskScale(), .6);
        key(10);
        QCOMPARE(settings.diskScale(), .61);
        key(0); key(10);
        settings.setDiskScale(.6);
        key(1);
        QTest::qWait(80);
        QVERIFY(window->grabWindow().save("keyboard.png"));
        settings.setKeyboardMenu(false);
        key(1);
        key(10);
        QCOMPARE(nav.title(),QString("快捷设置"));
        QCOMPARE(menu->m_armed,-1);
        settings.setKeyboardMenu(true);
        settings.setDiskScale(1.);
        nav.goRoot();
        settings.setPassMouse(false);
        QTRY_VERIFY(!window->flags().testFlag(Qt::WindowTransparentForInput));
        QCOMPARE(menu->pageControls().size(), 10);
        nav.receiveValue("/avatar/parameters/Size", .75);
        nav.receiveValue("/avatar/parameters/Hat", 1);
        QCOMPARE(menu->valueOf("Size"), .75);
        QTest::qWait(100);
        vr.m_menu->setHoverIndex(2);
        vr.setDebugInfo(false);
        vr.setFlipVertical(false);
        vr.m_menu->setIconScale(2.17);
        vr.m_menu->setFontScale(1.18);
        vr.renderToImage();
        QVERIFY(vr.m_image.save("menu-preview.png"));
        // Use the real QML item and mouse dispatch, but keep all OSC traffic on the test socket.
        sender.setTarget(QString("127.0.0.1:%1").arg(wire.localPort()));
        const auto center = menu->mapToScene(QPointF(menu->width() / 2, menu->height() / 2));
        nav.openSettings();
        nav.activate(nav.controls().first().toMap());
        const auto backPoint = (center + QPointF(0,-240) * menu->diskScale()).toPoint();
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, backPoint);
        QTRY_VERIFY_WITH_TIMEOUT(nav.isMainPage(), 1200);
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, backPoint);
        QVERIFY(nav.isMainPage());
        const auto sector = (center + QPointF(240, -78) * menu->diskScale()).toPoint();
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, sector);
        QVERIFY(menu->ownsPuppet());
        QCOMPARE(menu->valueOf("Size"), .75);
        qreal radius;
        const auto dial = menu->mapToScene(menu->puppetCenter(radius));
        const auto right = (dial + QPointF(.65*radius,0)).toPoint();
        QTest::mouseMove(window, right);
        QTRY_VERIFY(std::abs(vr.m_menu->valueOf("Size") - .25) < .003);
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, right);
        QVERIFY(!vr.m_menu->inPuppet());

        QWheelEvent wheel(sector, window->mapToGlobal(sector), {}, {0,120}, Qt::NoButton,
                          Qt::ShiftModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(window, &wheel);
        QVERIFY(std::abs(vr.m_menu->valueOf("Size") - .26) < .003);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, sector);
        QVERIFY(menu->ownsPuppet());
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, sector);
        QVERIFY(!menu->inPuppet());
        while (wire.hasPendingDatagrams()) wire.receiveDatagram();
        const auto button = (center + QPointF(0, 240) * menu->diskScale()).toPoint();
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, button);
        QVERIFY(packet().endsWith(QByteArray::fromHex("00000003")));
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, sector);
        QCOMPARE(packet().right(4), QByteArray(4,0));
        const auto gear = (center + QPointF(140, -193)).toPoint();
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, gear);
        QCOMPARE(nav.title(), QString("快捷设置"));
        QCOMPARE(vr.m_menu->title(), nav.title());
        QVERIFY(window->grabWindow().save("quick-settings.png"));
        QCOMPARE(nav.controls().size(), 5);
        nav.goRoot();
        vr.handleHit(1);
        QCOMPARE(nav.title(), QString("快捷设置"));
        QCOMPARE(menu->pageControls(), vr.m_menu->pageControls());
        nav.activate(nav.controls().at(3).toMap());
        QCOMPARE(menu->title(), QString("VR 设置"));
        vr.handleHit(1);
        const auto oldWidth = settings.vrOverlayWidth();
        nav.activate(nav.controls().first().toMap());
        QVERIFY(settings.vrOverlayWidth() > oldWidth);
        vr.handleHit(0);
        vr.handleHit(0);
        nav.activate(nav.controls().at(2).toMap());
        QCOMPARE(nav.title(), QString("模型参数记忆"));
        QCOMPARE(nav.controls().size(), 8);
        QTest::qWait(80);
        QVERIFY(window->grabWindow().save("memory.png"));
        nav.activate(nav.controls().last().toMap());
        QCOMPARE(nav.controls().size(), 2);
        QCOMPARE(vr.m_menu->title(), QString("配置8"));
        nav.goBack();
        nav.goBack();
        nav.activate(nav.controls().at(1).toMap());
        QCOMPARE(nav.title(), QString("应用启动"));
        QCOMPARE(nav.controls().size(), 4);
        for (const auto &row : settings.apps()) {
            const auto app = row.toMap();
            qInfo() << app.value("name") << app.value("path") << !app.value("image").toString().isEmpty();
        }
        QTest::qWait(60);
        QVERIFY(window->grabWindow().save("launcher.png"));
        nav.activate(nav.controls().last().toMap());
        auto *manager = window->findChild<QQuickWindow *>("settingsWindow");
        QVERIFY(manager);
        QTRY_VERIFY(manager->isVisible());
        QTest::qWait(100);
        QVERIFY(manager->grabWindow().save("manage-apps.png"));
        manager->hide();
        nav.goBack();
        nav.activate(nav.controls().first().toMap());
        QCOMPARE(nav.title(), QString("菜单设置"));
        QCOMPARE(nav.controls().size(), 7);
        QCOMPARE(menu->pageControls(), vr.m_menu->pageControls());
        vr.handleHit(6);
        QCOMPARE(menu->title(), QString("字体大小"));
        const auto vrFont = vr.m_menu->fontScale();
        const auto oldFont = menu->fontScale();
        nav.activate(nav.controls().first().toMap());
        QVERIFY(menu->fontScale() > oldFont);
        QCOMPARE(vrFont, vr.m_menu->fontScale());
        vr.handleHit(0);
        nav.activate(nav.controls().last().toMap());
        QCOMPARE(vr.m_menu->title(), QString("图标大小"));
        const auto vrIcon = vr.m_menu->iconScale();
        const auto oldIcon = menu->iconScale();
        vr.handleHit(2);
        QCOMPARE(menu->iconScale(),oldIcon);
        QVERIFY(vr.m_menu->iconScale() < vrIcon);
        nav.goBack();
        desktop.enterPuppet(nav.controls().at(2).toMap());
        desktop.moveStick(1, 0);
        QCOMPARE(settings.clickVolume(), .25);
        desktop.exitPuppet();
        vr.handleHit(1);
        vr.m_menu->moveStick(0, -1);
        QCOMPARE(settings.vrDiskScale(), .8);
        QCOMPARE(settings.diskScale(), 1.);
        vr.m_menu->exitPuppet();
        settings.resetDesktopSize();
        QCOMPARE(menu->diskScale(),.6);
        QCOMPARE(vr.m_menu->diskScale(),.8);
        QCOMPARE(menu->fontScale(),1.);
        QCOMPARE(menu->iconScale(),1.35);
        settings.setDiskScale(1.);
        settings.setClickVolume(.6);
        QVERIFY(!wire.hasPendingDatagrams());
        auto *settingsPanel = window->findChild<QQuickWindow *>("settingsWindow");
        QVERIFY(settingsPanel);
        nav.goBack();
        nav.activate(nav.controls().last().toMap());
        QTRY_VERIFY(settingsPanel->isVisible());
        settingsPanel->hide();
        emit doublePressed();
        QTRY_COMPARE(window->visibility(), QWindow::Minimized);
        emit doublePressed();
        QTRY_COMPARE(window->visibility(), QWindow::Windowed);
        QSignalSpy quitRequests(&tray, &TrayController::quitRequested);
        QVERIFY(!window->close());
        QTRY_VERIFY(!tray.isShown());
        QCOMPARE(quitRequests.size(), 0);
        tray.m_menu.actions()[1]->trigger();
        QTRY_COMPARE(window->visibility(), QWindow::Windowed);
        QVERIFY(settingsPanel->isVisible());
        const auto menuOrigin = window->framePosition();
        const auto bounds = settingsPanel->screen()->availableGeometry();
        const auto panelOrigin = bounds.topLeft() + QPoint(36, 22);
        settingsPanel->setFramePosition(panelOrigin);
        QTest::qWait(50);
        const auto actualOrigin = settingsPanel->framePosition();
        QVERIFY((actualOrigin - panelOrigin).manhattanLength() <= 2);
        settingsPanel->hide();
        settingsPanel->setFramePosition(bounds.topLeft() + QPoint(105, 52));
        tray.m_menu.actions()[1]->trigger();
        QTRY_VERIFY((settingsPanel->framePosition() - actualOrigin).manhattanLength() <= 2);
        QCOMPARE(window->framePosition(), menuOrigin);
        QVERIFY(settingsPanel->mask().isEmpty());
        QVERIFY(settingsPanel->winId() != window->winId());
        QTest::qWait(100);
        QVERIFY(settingsPanel->grabWindow().save("settings-panel.png"));
        if (qEnvironmentVariableIsSet("VRCM_TEST_MANUAL_INPUT")) {
            settingsPanel->setTitle("VRCM Settings Test");
            QElapsedTimer elapsed;
            elapsed.start();
            while (settingsPanel->isVisible() && elapsed.elapsed() < 120000) QTest::qWait(100);
            qInfo() << "manual input" << settings.theme() << settings.diskScale()
                    << settings.diskOpacity() << settings.clickVolume();
            window->close();
            return;
        }
        const auto selectTheme = [&](QString theme) {
            auto findVisual = [&](auto &self, QQuickItem *root) -> QQuickItem * {
                if (root->objectName() == "theme_" + theme) return root;
                for (auto *child : root->childItems())
                    if (auto *match = self(self, child)) return match;
                return nullptr;
            };
            auto *button = findVisual(findVisual, settingsPanel->contentItem());
            QVERIFY(button);
            QTest::mouseClick(settingsPanel, Qt::LeftButton, Qt::NoModifier,
                              button->mapToScene(button->boundingRect().center()).toPoint());
            QCOMPARE(settings.theme(), theme);
        };
        selectTheme("light");
        QVERIFY(settingsPanel->property("light").toBool());
        selectTheme("system");
        QCOMPARE(settingsPanel->property("light").toBool(), QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Light);
        selectTheme("dark");
        QVERIFY(!settingsPanel->property("light").toBool());
        const auto drag = [&](const char *id) {
            auto *slider = settingsPanel->findChild<QQuickItem *>(id);
            QVERIFY(slider && slider->isVisible() && slider->width() > 100);
            const auto at = [slider](qreal pos) {
                return slider->mapToScene({slider->width() * pos, slider->height()/2}).toPoint();
            };
            const auto start = at(slider->property("position").toReal() * .94 + .03);
            QTest::mousePress(settingsPanel, Qt::LeftButton, Qt::NoModifier, start);
            QTest::mouseMove(settingsPanel, at(.5));
            QVERIFY(std::abs(slider->property("position").toReal() - .5) < .055);
            QTest::mouseMove(settingsPanel, at(.25));
            QTest::mouseRelease(settingsPanel, Qt::LeftButton, Qt::NoModifier, at(.25));
            QTRY_VERIFY(std::abs(slider->property("position").toReal() - .25) < .055);
        };
        const auto oldRatio = clickThrough.diskRadiusRatio();
        drag("sizeSlider");
        QVERIFY(std::abs(settings.diskScale() - .55) < .025);
        QCOMPARE(menu->diskScale(), settings.diskScale());
        QCOMPARE(vr.m_menu->diskScale(), settings.vrDiskScale());
        QVERIFY(clickThrough.diskRadiusRatio() < oldRatio * .75);
        QCOMPARE(menu->hitTestAt({420, 30}, {840, 880}), -1);
        drag("opacitySlider");
        QVERIFY(std::abs(settings.diskOpacity() - .475) < .04);
        QCOMPARE(menu->opacity(), settings.diskOpacity());
        QCOMPARE(vr.m_menu->opacity(), settings.diskOpacity());
        drag("volumeSlider");
        QCOMPARE(sounds.volume(), settings.clickVolume());
        QVERIFY(std::abs(sounds.volume() - .25) < .06);
        settings.setDiskColor("#2E8B8B");
        QCOMPARE(menu->diskColor(), QColor("#2E8B8B"));
        QCOMPARE(vr.m_menu->diskColor(), menu->diskColor());
        settings.setVrFlipVertical(true);
        QVERIFY(vr.flipVertical());
        settings.setVrDebug(true);
        QVERIFY(vr.debugInfo());
        AppSettings reloaded(dir.filePath("settings.ini"));
        QCOMPARE(reloaded.diskScale(), settings.diskScale());
        QCOMPARE(reloaded.diskOpacity(), settings.diskOpacity());
        QCOMPARE(reloaded.clickVolume(), settings.clickVolume());
        settingsPanel->setVisible(false);
        QVERIFY(clickThrough.interactive());
        QTest::qWait(80);
        const auto frame = window->grabWindow();
        QVERIFY(!frame.isNull());
        QVERIFY(frame.save("settings-result.png"));
        const qreal reloadedOpacity = reloaded.diskOpacity();
        // The offscreen software surface may flatten the scene onto black.
        const bool transparentSurface = frame.pixelColor(0, 0).alpha() == 0;
        const auto coverage = [transparentSurface](const QImage &image) {
            const auto c = image.pixelColor(image.width()/2, image.height()/2 - 40);
            return transparentSurface ? c.alphaF() : c.greenF();
        };
        settings.setDiskOpacity(1.0);
        QTest::qWait(50);
        const auto opaqueFrame = window->grabWindow();
        QVERIFY(coverage(opaqueFrame) > .35);
        QVERIFY(std::abs(coverage(frame) / coverage(opaqueFrame) - reloadedOpacity) < .035);
        const auto outer = frame.pixelColor(frame.width()/2, frame.height()/10);
        QVERIFY(outer.alpha() == 0 || outer.value() == 0);
        settings.setDiskScale(1.0);
        QTest::qWait(50);
        const auto largeFrame = window->grabWindow();
        QVERIFY(largeFrame.pixelColor(largeFrame.width()/2, largeFrame.height()/10).green() > 50);
        QVERIFY(!settingsPanel->isVisible());
        nav.avatarChanged("avtr_unbound");
        QVERIFY(bindings.needsBinding());
        QTRY_COMPARE(menu->title(), QString("请绑定当前模型"));
        QCOMPARE(vr.m_menu->title(), menu->title());
        QVERIFY(!settingsPanel->isVisible());
        const auto importItem = menu->pageControls().first().toMap();
        QCOMPARE(importItem.value("action").toString(), QString("import"));
        menu->activated(importItem);
        QTRY_VERIFY(settingsPanel->isVisible());
        key(9);
        QCOMPARE(menu->m_armed,-1);
        QVERIFY(settingsPanel->grabWindow().save("binding-prompt.png"));
        const auto libraryId = QString("avtr_12345678-1234-4567-9876-123456789abc");
        QVERIFY(bindings.bindFor(libraryId,dir.filePath("menu.json")));
        QVERIFY(bindings.needsBinding());
        QVERIFY(QMetaObject::invokeMethod(settingsPanel, "openLibrary"));
        QVERIFY(settingsPanel->property("libraryOpen").toBool());
        QTest::qWait(80);
        auto *rename = settingsPanel->findChild<QObject *>("renameBindingDialog");
        auto *label = settingsPanel->findChild<QObject *>("bindingLabel");
        QVERIFY(rename && label);
        rename->setProperty("targetId",libraryId);
        QVERIFY(QMetaObject::invokeMethod(rename, "open"));
        label->setProperty("text","示例模型 A");
        QVERIFY(QMetaObject::invokeMethod(rename, "accept"));
        QCOMPARE(bindings.records().first().toMap().value("displayName").toString(),QString("示例模型 A"));
        QTest::qWait(100);
        QVERIFY(settingsPanel->grabWindow().save("library-page.png"));
        QFile sample(bindings.exports()->folder()+"/菜单示例.avtrmenu");
        QVERIFY(sample.open(QIODevice::WriteOnly));
        QVERIFY(sample.write(MenuModel::readPackage(dir.filePath("menu.json"))) > 0);
        sample.close();
        bindings.exports()->refresh();
        QTRY_COMPARE(bindings.exports()->packages().size(),1);
        settingsPanel->setProperty("packagesTab",true);
        QTest::qWait(60);
        QVERIFY(settingsPanel->grabWindow().save("exports-page.png"));
        QVERIFY(QMetaObject::invokeMethod(settingsPanel,"confirmBinding",
            Q_ARG(QVariant,QVariant(libraryId)),Q_ARG(QVariant,QVariant(sample.fileName())),
            Q_ARG(QVariant,QVariant(QString()))));
        QTest::qWait(100);
        QVERIFY(settingsPanel->grabWindow().save("confirm-binding.png"));
        auto *dialog = settingsPanel->findChild<QObject *>("bindConfirm");
        QVERIFY(dialog);
        QVERIFY(QMetaObject::invokeMethod(dialog,"accept"));
        QCOMPARE(bindings.records().first().toMap().value("name").toString(),QString("菜单示例.avtrmenu"));
        QVERIFY(bindings.needsBinding());
        settingsPanel->setProperty("libraryOpen",false);
        auto *signature = settingsPanel->findChild<QObject *>("signature");
        auto *about = settingsPanel->findChild<QObject *>("aboutDialog");
        QVERIFY(signature && about);
        QCOMPARE(signature->property("text").toString(),QString("by:Autumn零二"));
        QVERIFY(QMetaObject::invokeMethod(signature,"clicked"));
        QTRY_VERIFY(about->property("opened").toBool());
        QTest::qWait(100);
        QVERIFY(settingsPanel->grabWindow().save("about-page.png"));
        QVERIFY(QMetaObject::invokeMethod(about,"close"));
        settingsPanel->hide();
        nav.avatarChanged("avtr_unbound");
        QVERIFY(!settingsPanel->isVisible());
        settingsPanel->show();
        QVERIFY(!window->close());
        QTRY_VERIFY(!settingsPanel->isVisible());
        QTRY_VERIFY(!tray.isShown());
        QCOMPARE(quitRequests.size(), 0);
        nav.avatarChanged("avtr_hidden");
        QVERIFY(bindings.needsBinding());
        tray.restore();
        QTRY_VERIFY(tray.isShown());
        QTest::qWait(100);
        QVERIFY(!settingsPanel->isVisible());
        tray.m_menu.actions().last()->trigger();
        QCOMPARE(quitRequests.size(), 1);
    }
};

int main(int argc, char **argv)
{
    if (argc == 3 && QByteArray(argv[1]) == "--test-activation") {
        const auto name = QString("Local\\VRCM-Test-%1").arg(QByteArray(argv[2]).toLongLong()).toStdWString();
        SingleInstance child(name.c_str());
        return child.result() == SingleInstance::Forwarded ? 0 : 1;
    }
    QQuickWindow::setDefaultAlphaBuffer(true);
    QApplication app(argc, argv);
    MenuTests tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "MenuTests.moc"
