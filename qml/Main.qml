import QtQuick
import FluentUI

FluLauncher {
    id: launcher
    property var mainWindow: null

    Component.onCompleted: {
        FluApp.init(launcher)
        FluTheme.darkMode = FluThemeType.Dark
        FluTheme.animationEnabled = true
        var component = Qt.createComponent("qrc:/qml/MainWindow.qml")
        if (component.status === Component.Ready) {
            mainWindow = component.createObject(null)
            if (mainWindow) {
                mainWindow.show()
            }
        } else {
            console.error("MainWindow 加载失败:", component.errorString())
        }
    }
}
