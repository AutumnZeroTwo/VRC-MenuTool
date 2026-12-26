import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs as Files

Window {
    id: panel
    objectName: "settingsWindow"
    title: "VRC-MenuTool  ·  详细设置"
    transientParent: null
    flags: Qt.Window | Qt.WindowTitleHint | Qt.WindowCloseButtonHint | Qt.WindowStaysOnTopHint
    width: 474
    height: Math.min(790, Screen.desktopAvailableHeight - 64)
    minimumWidth: 450
    minimumHeight: 380
    color: light ? "#EFF3F7" : "#11151C"
    readonly property bool light: appSettings.theme === "light"
                                  || (appSettings.theme === "system" && Qt.styleHints.colorScheme === Qt.ColorScheme.Light)
    readonly property color ink: light ? "#172538" : "#F3F6FA"
    readonly property color muted: light ? "#4C6079" : "#A8B7CB"
    readonly property color card: light ? "#FFFFFF" : "#1C232F"
    readonly property color field: light ? "#E3EAF1" : "#2B3545"
    readonly property color accent: light ? "#00785E" : "#4ADDB5"
    readonly property color warning: light ? "#905000" : "#FFCB7E"
    readonly property bool identified: avatarBindings.avatarId.length > 0
    readonly property string currentLabel: {
        const row = avatarBindings.records.find(item => item.id.toLowerCase() === avatarBindings.avatarId.toLowerCase())
        return row ? row.displayName : ""
    }
    property bool libraryOpen: false
    property bool packagesTab: false
    readonly property var catalog: avatarBindings.exports
    property string feedback: ""
    function openLibrary() {
        feedback = ""
        packagesTab = false
        libraryOpen = true
        catalog.poll()
    }
    function confirmBinding(target, path, blueprint) {
        bindingId.text = target
        bindConfirm.path = path
        bindConfirm.blueprint = blueprint
        feedback = ""
        bindConfirm.open()
    }
    property string choosingFor: ""
    property string unbinding: ""

    function showApps() {
        libraryOpen = false
        Qt.callLater(function() {
            scroll.contentItem.contentY = Math.max(0, Math.min(appCard.y,
                scroll.contentItem.contentHeight - scroll.contentItem.height))
        })
    }
    Files.FileDialog {
        id: appFile
        property int row: -1
        title: row < 0 ? "添加应用" : "选择启动文件"
        nameFilters: ["应用程序和快捷方式 (*.exe *.lnk)"]
        onAccepted: appError.text = appSettings.chooseApp(row, selectedFile) ? "" : "请选择有效的 exe 或 lnk 文件"
    }
    Dialog {
        id: removeApp
        property int row: -1
        anchors.centerIn: parent
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: appSettings.removeApp(row)
    }
    Dialog {
        id: renameSlot
        property int slotIndex: -1
        property string avatar: ""
        title: "重命名配置 " + (slotIndex + 1)
        modal: true
        anchors.centerIn: parent
        standardButtons: Dialog.Ok | Dialog.Cancel
        contentItem: EditBox {
            id: slotName
            implicitWidth: 260
            maximumLength: 24
            placeholderText: "留空恢复默认名称"
            onAccepted: renameSlot.accept()
        }
        onOpened: { slotName.forceActiveFocus(); slotName.selectAll() }
        onAccepted: navigator.renameMemory(avatar, slotIndex, slotName.text)
        Connections {
            target: avatarBindings
            function onChanged() {
                if (renameSlot.opened && renameSlot.avatar !== avatarBindings.avatarId) renameSlot.reject()
            }
        }
    }
    function present() {
        libraryOpen = false
        showNormal()
        raise()
        requestActivate()
        scroll.contentItem.contentY = 0
    }
    Shortcut { sequence: "Escape"; enabled: !unlinkConfirm.opened && !removeApp.opened && !renameSlot.opened && !bindConfirm.opened && !backupResult.opened && !renameBindingDialog.opened && !aboutDialog.opened; onActivated: { if (libraryOpen) libraryOpen = false; else panel.hide() } }

    component Caption: Text {
        color: panel.muted
        font.pixelSize: 13
        textFormat: Text.PlainText
        elide: Text.ElideRight
    }
    component Heading: Caption {
        color: panel.ink
        font.bold: true
        font.pixelSize: 15
    }
    component ActionButton: Button {
        id: button
        property bool chosen: false
        property bool danger: false
        implicitWidth: Math.max(74, contentItem.implicitWidth + 24)
        implicitHeight: 32
        hoverEnabled: true
        opacity: enabled ? 1 : .4
        contentItem: Text {
            text: button.text
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font.pixelSize: 13
            font.bold: button.chosen
            verticalAlignment: Text.AlignVCenter
            horizontalAlignment: Text.AlignHCenter
            color: button.chosen ? (panel.light ? "white" : "#08271F")
                                : button.danger ? (panel.light ? "#B9263B" : "#FF939D") : panel.ink
        }
        background: Rectangle {
            color: button.chosen ? panel.accent : panel.field
            radius: 8
            border.color: button.hovered || button.visualFocus ? panel.accent : "transparent"
            opacity: button.down ? .66 : 1
        }
    }
    component EditBox: TextField {
        implicitHeight: 34
        color: panel.ink
        font.pixelSize: 13
        selectByMouse: true
        leftPadding: 10
        background: Rectangle { color: panel.field; radius: 7 }
    }
    component SettingSlider: Slider {
        id: control
        required property string label
        width: parent.width
        height: 54
        topPadding: 21
        leftPadding: 1
        rightPadding: 1
        bottomPadding: 0
        live: true
        snapMode: Slider.SnapAlways
        stepSize: .01
        to: 1
        Accessible.name: label
        Caption { text: control.label; color: panel.ink }
        Caption {
            anchors.right: parent.right
            text: Math.round(control.value * 100) + "%"
            color: panel.accent
            font.bold: true
        }
        background: Rectangle {
            x: control.leftPadding + control.handle.width / 2
            y: control.topPadding + (control.availableHeight - height) / 2
            width: control.availableWidth - control.handle.width
            height: 6
            radius: 3
            color: panel.field
            Rectangle {
                width: parent.width * control.visualPosition
                height: parent.height
                color: panel.accent
                radius: 3
            }
        }
        handle: Rectangle {
            x: control.leftPadding + control.visualPosition * (control.availableWidth - width)
            y: control.topPadding + (control.availableHeight - height) / 2
            implicitWidth: 22
            implicitHeight: 22
            radius: 11
            color: panel.accent
            border.color: control.pressed ? panel.ink : panel.card
            border.width: 3
        }
    }

    ScrollView {
        id: scroll
        visible: !panel.libraryOpen
        anchors.fill: parent
        anchors.margins: 14
        anchors.bottomMargin: 86
        contentWidth: availableWidth
        clip: true
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

        Column {
            width: scroll.availableWidth - 10
            spacing: 12
            Caption {
                visible: appSettings.saveFailed
                color: panel.warning
                text: "设置已在本次运行中生效，但无法保存到本地文件。"
            }
            Rectangle {
                width: parent.width
                height: modelInfo.implicitHeight + 30
                radius: 14
                color: panel.card
                border.color: avatarBindings.needsBinding ? panel.warning : "transparent"
                Column {
                    id: modelInfo
                    x: 16; y: 15
                    width: parent.width - 32
                    spacing: 7
                    Heading {
                        objectName: "bindingStatus"
                        text: avatarBindings.needsBinding ? "当前模型需要绑定菜单"
                            : panel.identified ? "已绑定当前模型" : "等待 VRChat 模型"
                        color: avatarBindings.needsBinding ? panel.warning : panel.accent
                    }
                    Caption {
                        width: parent.width
                        text: panel.identified ? avatarBindings.avatarId : "请在 VRChat 中启用 OSC。离线时可临时载入菜单。"
                    }
                    Caption {
                        width: parent.width
                        text: avatarBindings.menuPath && !avatarBindings.needsBinding ? (panel.identified ? "已入库 · " : "临时预览 · ") + (panel.currentLabel || avatarBindings.menuPath.split("/").pop()) : avatarBindings.menuPath || (avatarBindings.needsBinding
                              ? "请选择 .avtrmenu 菜单包，导入后无需保留原路径。"
                              : (menuModel.cleanName(menuModel.title) || "本地菜单") + "  ·  " + menuModel.rootControls.length + " 项")
                        elide: Text.ElideMiddle
                    }
                    Caption {
                        width: parent.width
                        visible: text.length > 0
                        text: avatarBindings.error
                        color: panel.warning
                        wrapMode: Text.Wrap
                        elide: Text.ElideNone
                    }
                    Flow {
                        width: parent.width
                        spacing: 8
                        ActionButton {
                            objectName: "bindMenu"
                            chosen: true
                            text: !panel.identified ? "临时载入菜单" : avatarBindings.needsBinding ? "导入菜单并绑定" : "更换菜单"
                            onClicked: {
                                panel.choosingFor = avatarBindings.avatarId
                                menuDialog.currentFolder = panel.catalog.folderUrl
                                menuDialog.open()
                            }
                        }
                        ActionButton {
                            text: "解除绑定"
                            visible: panel.identified && avatarBindings.menuPath !== ""
                            onClicked: {
                                panel.unbinding = avatarBindings.avatarId
                                unlinkConfirm.open()
                            }
                        }
                        ActionButton {
                            objectName: "openLibrary"
                            text: "绑定管理"
                            onClicked: panel.openLibrary()
                        }
                        ActionButton {
                            text: "备份菜单库"
                            onClicked: backupDialog.open()
                        }
                        ActionButton {
                            text: "快捷圆盘"
                            onClicked: {
                                panel.hide()
                                navigator.openSettings()
                            }
                        }
                    }
                }
            }
            Rectangle {
                width: parent.width
                height: appearance.implicitHeight + 32
                radius: 14
                color: panel.card
                Column {
                    id: appearance
                    x: 16; y: 16
                    width: parent.width - 32
                    spacing: 9
                    Item {
                        width: parent.width
                        height: 21
                        Heading { text: "外观与音效" }
                        Caption { anchors.right: parent.right; text: "Ctrl + ,  快速打开设置" }
                    }
                    Row {
                        spacing: 8
                        Repeater {
                            model: ["dark", "light", "system"]
                            ActionButton {
                                required property string modelData
                                required property int index
                                objectName: "theme_" + modelData
                                width: (appearance.width - 16) / 3
                                chosen: appSettings.theme === modelData
                                text: ["深色", "浅色", "跟随系统"][index]
                                onClicked: appSettings.theme = modelData
                            }
                        }
                    }
                    SettingSlider {
                        objectName: "sizeSlider"
                        label: "桌面圆盘大小"
                        from: .4
                        value: appSettings.diskScale
                        onMoved: appSettings.diskScale = value
                    }
                    SettingSlider {
                        objectName: "opacitySlider"
                        label: "圆盘不透明度"
                        from: .3
                        value: appSettings.diskOpacity
                        onMoved: appSettings.diskOpacity = value
                    }
                    SettingSlider {
                        objectName: "volumeSlider"
                        label: "音效音量"
                        value: appSettings.clickVolume
                        onMoved: appSettings.clickVolume = value
                        onPressedChanged: if (!pressed) soundPlayer.play("click")
                    }
                    Caption { text: "圆盘背景色" }
                    Row {
                        spacing: 6
                        Repeater {
                            model: ["#141416","#1A1A20","#3A6FB6","#2E8B8B","#3E8E5A","#6B4FA8",
                                    "#B04A7B","#C4703A","#A63A3A","#B08A3A","#E8EAF2","#6A6A78"]
                            Rectangle {
                                required property string modelData
                                width: (appearance.width - 66)/12
                                height: 27
                                radius: 7
                                color: modelData
                                border.color: appSettings.diskColor === modelData.toLowerCase() ? panel.accent : "#637084"
                                border.width: appSettings.diskColor === modelData.toLowerCase() ? 3 : 1
                                MouseArea { anchors.fill: parent; onClicked: appSettings.diskColor = modelData }
                            }
                        }
                    }
                    Row {
                        spacing: 7
                        EditBox {
                            width: 108
                            text: appSettings.diskColor
                            onEditingFinished: {
                                appSettings.diskColor = text
                                text = Qt.binding(function() { return appSettings.diskColor })
                            }
                        }
                        ActionButton { text: "默认色"; onClicked: appSettings.diskColor = "#141416" }
                        ActionButton { text: "选择背景图"; onClicked: imageDialog.open() }
                        ActionButton { text: "清除图片"; enabled: !!appSettings.diskBackground; onClicked: appSettings.diskBackground = "" }
                    }
                    Caption { visible: !!text; width: parent.width; text: appSettings.diskBackground; elide: Text.ElideMiddle }
                }
            }
            Rectangle {
                width: parent.width
                height: desktopOptions.implicitHeight + 30
                radius: 14
                color: panel.card
                Column {
                    id: desktopOptions
                    x: 16; y: 15
                    width: parent.width - 32
                    spacing: 8
                    Row {
                        spacing: 8
                        Heading { text: "桌面操作"; width: desktopOptions.width - resetSize.width - 8; anchors.verticalCenter: parent.verticalCenter }
                        ActionButton { id: resetSize; text: "恢复桌面尺寸"; onClicked: appSettings.resetDesktopSize() }
                    }
                    Row {
                        spacing: 8
                        Heading { text: "键盘控制菜单"; width: desktopOptions.width - 82; anchors.verticalCenter: parent.verticalCenter }
                        ActionButton {
                            chosen: appSettings.keyboardMenu
                            text: chosen ? "已开启" : "已关闭"
                            onClicked: appSettings.keyboardMenu = !chosen
                        }
                    }
                    Row {
                        spacing: 8
                        enabled: appSettings.keyboardMenu
                        opacity: enabled ? 1 : 0.5
                        Heading { text: "仅在 VRChat 运行时启用"; width: desktopOptions.width - 82; anchors.verticalCenter: parent.verticalCenter }
                        ActionButton {
                            width: 74
                            chosen: appSettings.keyboardVrchatOnly
                            text: chosen ? "已开启" : "已关闭"
                            onClicked: appSettings.keyboardVrchatOnly = !chosen
                        }
                    }
                    Row {
                        spacing: 8
                        enabled: appSettings.keyboardMenu
                        opacity: enabled ? 1 : 0.5
                        Heading { text: "快速选择模式"; width: desktopOptions.width - 82; anchors.verticalCenter: parent.verticalCenter }
                        ActionButton {
                            width: 74
                            chosen: appSettings.quickSelect
                            text: chosen ? "已开启" : "已关闭"
                            onClicked: appSettings.quickSelect = !chosen
                        }
                    }
                    Caption {
                        width: parent.width
                        wrapMode: Text.Wrap
                        elide: Text.ElideNone
                        text: "1–8 选项，0 返回，9 设置。" + (appSettings.quickSelect ? "数字键直接触发。" : "回车触发。") +
                              "长按返回 0.6 秒回到顶层。调节时方向键预览，回车应用，0 取消。圆盘可见时后台也响应，按键仍会传给前台程序。"
                    }
                    Row {
                        spacing: 8
                        Heading { text: "圆盘鼠标穿透"; width: desktopOptions.width - 82; anchors.verticalCenter: parent.verticalCenter }
                        ActionButton {
                            width: 74
                            chosen: appSettings.passMouse
                            text: chosen ? "已开启" : "已关闭"
                            onClicked: appSettings.passMouse = !chosen
                        }
                    }
                    Caption {
                        width: parent.width; wrapMode: Text.Wrap
                        text: "点击会同时操作圆盘和下方窗口。按住 Alt 可单独操作圆盘或拖动中心。详细设置不穿透。"
                    }
                    Row {
                        spacing: 8
                        Heading { text: "仅 VRChat 运行时启用双击 Ctrl+R"; width: desktopOptions.width - 82; anchors.verticalCenter: parent.verticalCenter }
                        ActionButton {
                            width: 74
                            chosen: appSettings.hotkeyVrchatOnly
                            text: chosen ? "已开启" : "已关闭"
                            onClicked: appSettings.hotkeyVrchatOnly = !chosen
                        }
                    }
                    Caption { text: "开启后，退出 VRChat 会释放全局 Ctrl+R。" }
                    Row {
                        spacing: 8
                        Heading { text: "跟随 SteamVR 或 VRChat 启动"; width: desktopOptions.width - 82; anchors.verticalCenter: parent.verticalCenter }
                        ActionButton {
                            width: 74
                            chosen: appSettings.followStart
                            text: chosen ? "已开启" : "已关闭"
                            onClicked: appSettings.followStart = !chosen
                        }
                    }
                    Caption {
                        width: parent.width; wrapMode: Text.Wrap; elide: Text.ElideNone
                        text: appSettings.followError || "登录 Windows 后在后台监听。任一程序启动时打开菜单，不会启动 SteamVR 或 VRChat。"
                    }
                }
            }
            Rectangle {
                width: parent.width
                height: memoryPanel.implicitHeight + 30
                radius: 14
                color: panel.card
                Column {
                    id: memoryPanel
                    x: 16; y: 15
                    width: parent.width - 32
                    spacing: 9
                    Heading { text: "模型参数记忆" }
                    Caption {
                        width: parent.width
                        text: panel.identified ? "点击名称修改，留空恢复默认。保存和应用请在圆盘中操作。"
                                               : "等待 VRChat 识别模型后即可重命名配置。"
                        wrapMode: Text.Wrap
                    }
                    Grid {
                        width: parent.width
                        columns: 2
                        spacing: 6
                        Repeater {
                            model: navigator.memoryNames
                            delegate: ActionButton {
                                required property int index
                                required property string modelData
                                width: (memoryPanel.width - 6) / 2
                                enabled: panel.identified
                                text: modelData
                                onClicked: {
                                    renameSlot.slotIndex = index
                                    renameSlot.avatar = avatarBindings.avatarId
                                    slotName.text = modelData
                                    renameSlot.open()
                                }
                            }
                        }
                    }
                }
            }
            Rectangle {
                id: appCard
                width: parent.width
                height: appList.implicitHeight + 30
                radius: 14
                color: panel.card
                Column {
                    id: appList
                    x: 16; y: 15
                    width: parent.width - 32
                    spacing: 10
                    Row {
                        spacing: 8
                        Heading { text: "应用启动"; width: appList.width - addApp.width - 8; anchors.verticalCenter: parent.verticalCenter }
                        ActionButton {
                            id: addApp
                            text: "＋ 添加应用"
                            chosen: true
                            onClicked: { appFile.row = -1; appFile.open() }
                        }
                    }
                    Caption { text: "点击圆盘中的应用图标启动。移除启动项不会卸载应用。" }
                    Repeater {
                        model: appSettings.apps
                        delegate: Row {
                            id: appRow
                            required property var modelData
                            required property int index
                            spacing: 7
                            width: appList.width
                            Image {
                                width: 32; height: 32
                                anchors.verticalCenter: parent.verticalCenter
                                source: appRow.modelData.image || "qrc:/icons/Tool_Click.png"
                                fillMode: Image.PreserveAspectFit
                            }
                            Column {
                                width: appRow.width - 32 - 21 - pathButton.width - deleteButton.width
                                Heading { text: appRow.modelData.name; width: parent.width }
                                Caption {
                                    width: parent.width
                                    elide: Text.ElideMiddle
                                    text: appRow.modelData.path || "未找到应用，请选择路径"
                                    color: appRow.modelData.ready ? panel.muted : panel.warning
                                    ToolTip.visible: pathHover.hovered
                                    ToolTip.text: text
                                    HoverHandler { id: pathHover }
                                }
                            }
                            ActionButton {
                                id: pathButton
                                text: appRow.modelData.ready ? "更改路径" : "选择路径"
                                onClicked: { appFile.row = appRow.index; appFile.open() }
                            }
                            ActionButton {
                                id: deleteButton
                                text: "移除"; danger: true
                                onClicked: {
                                    removeApp.row = appRow.index
                                    removeApp.title = "移除 " + appRow.modelData.name + "？"
                                    removeApp.open()
                                }
                            }
                        }
                    }
                    Caption { id: appError; visible: !!text; color: panel.warning }
                }
            }
            Rectangle {
                width: parent.width
                height: connection.implicitHeight + 32
                radius: 14
                color: panel.card
                Column {
                    id: connection
                    x: 16; y: 16
                    width: parent.width - 32
                    spacing: 10
                    Heading { text: "OSC 与 SteamVR" }
                    Caption {
                        text: (oscQuery.connected ? "OSCQuery 已连接 · 200 ms" : "等待 OSCQuery")
                              + (oscReceiver.listening ? "    UDP 9001 已监听" : "    UDP 9001 未监听")
                    }
                    Row {
                        spacing: 10
                        Caption { text: "OSC 目标地址"; anchors.verticalCenter: parent.verticalCenter }
                        EditBox {
                            width: 240
                            text: appSettings.oscTarget
                            onEditingFinished: {
                                oscSender.target = text
                                appSettings.oscTarget = oscSender.target
                                text = Qt.binding(function() { return appSettings.oscTarget })
                            }
                        }
                    }
                    Row {
                        spacing: 6
                        ActionButton { text: vrOverlay.connecting ? "取消连接" : vrOverlay.active ? "断开 VR" : "连接 VR"; chosen: vrOverlay.active; onClicked: (vrOverlay.active || vrOverlay.connecting) ? vrOverlay.stop() : vrOverlay.start() }
                        ActionButton { text: "自动连接"; chosen: appSettings.vrAutoStart; onClicked: appSettings.vrAutoStart = !chosen }
                        ActionButton { text: "调试"; chosen: appSettings.vrDebug; onClicked: appSettings.vrDebug = !chosen }
                        ActionButton { text: "上下翻转"; chosen: appSettings.vrFlipVertical; onClicked: appSettings.vrFlipVertical = !chosen }
                    }
                    Caption { text: "纹理模式 · 下次连接 VR 时生效" }
                    Row {
                        spacing: 6
                        Repeater {
                            model: ["标准", "D3D11", "共享句柄"]
                            ActionButton {
                                required property string modelData
                                required property int index
                                text: modelData
                                chosen: appSettings.vrTextureMode === index
                                onClicked: appSettings.vrTextureMode = index
                            }
                        }
                    }
                    Caption { visible: !!text; width: parent.width; text: vrOverlay.status; wrapMode: Text.Wrap; elide: Text.ElideNone }
                    Caption { text: trayController.available ? "单击托盘图标恢复圆盘，右键选择「退出程序」" : "托盘不可用 · 可从任务栏或连按两次 Ctrl+R 恢复" }
                }
            }
        }
    }

    Row {
        visible: !panel.libraryOpen
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 40
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 12
        ActionButton { text: trayController.available ? "收起到托盘" : "最小化"; onClicked: { panel.hide(); trayController.minimize() } }
        ActionButton { text: "完成"; chosen: true; width: 108; onClicked: panel.hide() }
    }
    Button {
        id: signature
        objectName: "signature"
        visible: !panel.libraryOpen
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 3
        height: 34
        text: updates.available ? "发现新版本 · 点击更新" : "by:Autumn零二"
        hoverEnabled: true
        background: Item {}
        contentItem: Text {
            text: signature.text
            font.pixelSize: 13
            font.underline: signature.hovered || signature.visualFocus
            color: updates.available || signature.hovered || signature.visualFocus ? panel.accent : panel.muted
            verticalAlignment: Text.AlignVCenter
            horizontalAlignment: Text.AlignHCenter
        }
        onClicked: aboutDialog.open()
    }
    Dialog {
        id: aboutDialog
        objectName: "aboutDialog"
        width: Math.min(panel.width - 28, 420)
        height: Math.min(panel.height - 30, aboutBody.implicitHeight + 40)
        anchors.centerIn: parent
        modal: true
        padding: 18
        background: Rectangle { radius: 16; color: panel.card; border.color: panel.field }
        contentItem: ScrollView {
            id: aboutScroll
            clip: true
            contentWidth: availableWidth
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            Column {
                id: aboutBody
                width: aboutScroll.availableWidth - 4
                spacing: 12
                Row {
                    spacing: 14
                    Image { source: "qrc:/assets/VRC-MenuTool.svg"; width: 64; height: 64; sourceSize: Qt.size(128,128); smooth: true }
                    Column {
                        spacing: 4
                        Heading { text: "关于 VRC-MenuTool"; font.pixelSize: 20 }
                        Caption { text: "by:Autumn零二"; color: panel.accent }
                        Caption { text: "软件版本  " + updates.version + "     Qt  " + updates.qtVersion }
                    }
                }
                Rectangle { width: parent.width; height: 1; color: panel.field }
                Heading { text: "非商业使用许可" }
                Caption {
                    width: parent.width
                    wrapMode: Text.Wrap
                    elide: Text.ElideNone
                    lineHeight: 1.3
                    text: "© 2026 Autumn零二，保留著作权。源码公开，允许非商业使用、修改和分享。分发时须保留署名、著作权声明和许可文本，修改版须标明改动。未经书面许可，禁止商用。第三方组件遵循各自许可。"
                }
                Row {
                    spacing: 8
                    ActionButton { text: "完整许可"; onClicked: Qt.openUrlExternally(updates.repository + "/blob/main/LICENSE") }
                    ActionButton { text: "发布记录"; onClicked: Qt.openUrlExternally(updates.repository + "/releases") }
                }
                Heading { text: "GitHub 仓库" }
                Caption {
                    color: panel.accent
                    width: parent.width
                    font.underline: true
                    text: updates.repository
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: Qt.openUrlExternally(updates.repository) }
                }
                Caption {
                    width: parent.width
                    text: updates.status || "启动后及每 6 小时检查正式版。确认安装后将退出并重启。"
                    wrapMode: Text.Wrap
                    elide: Text.ElideNone
                }
                Row {
                    spacing: 8
                    ActionButton {
                        objectName: "checkUpdates"
                        chosen: true
                        enabled: !updates.busy
                        text: updates.ready ? "安装并重启" : updates.downloadable ? (updates.busy ? "下载中…" : "下载更新")
                              : updates.busy ? "检查中…" : updates.available ? "查看新版本" : "检查更新"
                        onClicked: {
                            if (updates.ready) updates.install()
                            else if (updates.downloadable) updates.download()
                            else if (updates.available) Qt.openUrlExternally(updates.repository + "/releases/latest")
                            else updates.check()
                        }
                    }
                    ActionButton { text: "关闭"; onClicked: aboutDialog.close() }
                }
            }
        }
    }
    Dialog {
        id: renameBindingDialog
        objectName: "renameBindingDialog"
        property string targetId: ""
        title: "重命名绑定"
        width: panel.width - 42
        modal: true
        anchors.centerIn: parent
        standardButtons: Dialog.Ok | Dialog.Cancel
        contentItem: Column {
            spacing: 10
            Caption { width: parent.width; text: renameBindingDialog.targetId; wrapMode: Text.WrapAnywhere; elide: Text.ElideNone }
            EditBox { id: bindingLabel; objectName: "bindingLabel"; width: parent.width; maximumLength: 48; onAccepted: renameBindingDialog.accept() }
            Caption { text: "清空后恢复显示文件名。更换菜单时会保留名称。" }
        }
        onOpened: { bindingLabel.forceActiveFocus(); bindingLabel.selectAll() }
        onAccepted: panel.feedback = avatarBindings.renameBinding(targetId, bindingLabel.text) ? "" : avatarBindings.error
    }
    Item {
        id: libraryPage
        visible: panel.libraryOpen
        anchors.fill: parent
        anchors.margins: 16
        Column {
            id: libraryHead
            width: parent.width
            spacing: 10
            Row {
                width: parent.width
                spacing: 8
                ActionButton { id: backBtn; text: "‹  返回"; onClicked: panel.libraryOpen = false }
                Heading {
                    text: "菜单绑定管理"
                    width: parent.width - 16 - backBtn.width - addButton.width
                    height: 32
                    verticalAlignment: Text.AlignVCenter
                    horizontalAlignment: Text.AlignHCenter
                }
                ActionButton {
                    id: addButton
                    text: "绑定菜单"
                    chosen: true
                    onClicked: libraryFile.pick("")
                }
            }
            Rectangle {
                width: parent.width
                height: folderBox.implicitHeight + 24
                radius: 12
                color: panel.card
                Column {
                    id: folderBox
                    x: 13; y: 12
                    width: parent.width - 26
                    spacing: 7
                    Row {
                        spacing: 6
                        width: parent.width
                        Heading {
                            text: "默认导出目录"
                            width: parent.width - chooseDir.width - rescan.width - 12
                            height: 32
                            verticalAlignment: Text.AlignVCenter
                        }
                        ActionButton { id: chooseDir; text: "更改目录"; onClicked: { exportDir.currentFolder = panel.catalog.folderUrl; exportDir.open() } }
                        ActionButton { id: rescan; text: "刷新"; onClicked: panel.catalog.refresh() }
                    }
                    Caption {
                        width: parent.width
                        text: panel.catalog.folder
                        elide: Text.ElideNone
                        wrapMode: Text.WrapAnywhere
                    }
                    Caption {
                        width: parent.width
                        color: panel.catalog.error ? panel.warning : panel.muted
                        text: panel.catalog.error || "与 Unity 共用。自动匹配蓝图 ID，已绑定的菜单不会被覆盖。"
                        wrapMode: Text.Wrap
                        elide: Text.ElideNone
                    }
                }
            }
            Row {
                spacing: 8
                width: parent.width
                ActionButton {
                    width: (parent.width - 8) / 2
                    text: "模型绑定  " + avatarBindings.records.length
                    chosen: !panel.packagesTab
                    onClicked: panel.packagesTab = false
                }
                ActionButton {
                    width: (parent.width - 8) / 2
                    text: "导出目录  " + panel.catalog.packages.length
                    chosen: panel.packagesTab
                    onClicked: panel.packagesTab = true
                }
            }
            Caption {
                visible: !!text
                width: parent.width
                text: panel.feedback
                color: panel.accent
                wrapMode: Text.WrapAnywhere
                elide: Text.ElideNone
            }
        }
        ListView {
            id: libraryRows
            anchors.top: libraryHead.bottom
            anchors.topMargin: 12
            anchors.bottom: parent.bottom
            width: parent.width
            clip: true
            spacing: 8
            ScrollBar.vertical: ScrollBar {}
            model: !panel.libraryOpen ? [] : panel.packagesTab ? panel.catalog.packages : avatarBindings.records
            delegate: Rectangle {
                required property var modelData
                readonly property var item: modelData
                readonly property bool exported: item.path !== undefined
                readonly property string targetId: exported ? item.blueprint : item.id
                readonly property bool current: !!targetId && targetId.toLowerCase() === avatarBindings.avatarId.toLowerCase()
                width: libraryRows.width - 8
                height: rowBody.implicitHeight + 24
                radius: 12
                color: panel.card
                border.color: current ? panel.accent : "transparent"
                Column {
                    id: rowBody
                    x: 14; y: 12
                    width: parent.width - 28
                    spacing: 6
                    Heading {
                        width: parent.width
                        text: item.displayName || item.name
                        elide: Text.ElideMiddle
                    }
                    Caption {
                        width: parent.width
                        visible: !!item.displayName
                        text: item.name
                        elide: Text.ElideMiddle
                    }
                    Caption {
                        width: parent.width
                        text: targetId || (item.valid ? "没有蓝图 ID，可手动指定模型" : "文件损坏或格式不支持")
                        wrapMode: Text.WrapAnywhere
                        elide: Text.ElideNone
                        color: current ? panel.accent : panel.muted
                    }
                    Row {
                        spacing: 8
                        width: parent.width
                        Caption {
                            width: parent.width - changeBtn.width - 8 - (renameBtn.visible ? renameBtn.width + 8 : 0)
                            height: 32
                            verticalAlignment: Text.AlignVCenter
                            text: (current ? "当前模型  ·  " : "") + (!exported && !item.available ? "需重新导入" : item.date)
                        }
                        ActionButton {
                            id: renameBtn
                            objectName: "renameBindingButton"
                            visible: !exported
                            text: "重命名"
                            onClicked: {
                                renameBindingDialog.targetId = targetId
                                bindingLabel.text = item.displayName || ""
                                bindingLabel.placeholderText = item.name
                                renameBindingDialog.open()
                            }
                        }
                        ActionButton {
                            id: changeBtn
                            enabled: !exported || item.valid
                            text: exported ? "指定绑定" : "更换菜单"
                            onClicked: {
                                if (exported) panel.confirmBinding(targetId || avatarBindings.avatarId, item.path, targetId)
                                else libraryFile.pick(targetId)
                            }
                        }
                    }
                }
            }
        }
        Caption {
            anchors.centerIn: libraryRows
            visible: libraryRows.count === 0
            text: panel.packagesTab ? "此目录下没有 .avtrmenu 菜单包" : "暂无绑定，点击右上角「绑定菜单」添加"
        }
    }
    Files.FolderDialog {
        id: exportDir
        title: "选择 Unity 菜单导出目录"
        onAccepted: panel.feedback = panel.catalog.chooseFolder(selectedFolder) ? "" : "目录设置保存失败"
    }
    Files.FileDialog {
        id: libraryFile
        property string targetId: ""
        function pick(id) { targetId = id; currentFolder = panel.catalog.folderUrl; open() }
        title: "选择要绑定的菜单"
        nameFilters: menuDialog.nameFilters
        onAccepted: {
            const path = menuModel.localPath(selectedFile)
            const blueprint = panel.catalog.blueprintFor(path)
            panel.confirmBinding(targetId || blueprint || avatarBindings.avatarId, path, blueprint)
        }
    }
    Dialog {
        id: bindConfirm
        objectName: "bindConfirm"
        property string path: ""
        property string blueprint: ""
        anchors.centerIn: parent
        modal: true
        width: parent.width - 40
        title: "确认菜单绑定"
        standardButtons: Dialog.Ok | Dialog.Cancel
        contentItem: Column {
            spacing: 10
            Caption { width: parent.width; text: bindConfirm.path.split("/").pop(); color: panel.accent }
            Caption { text: "目标模型蓝图 ID" }
            EditBox { id: bindingId; width: parent.width; placeholderText: "avtr_xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx" }
            Caption {
                width: parent.width
                wrapMode: Text.Wrap
                elide: Text.ElideNone
                color: panel.warning
                text: ((bindConfirm.blueprint && bindingId.text.trim().toLowerCase() !== bindConfirm.blueprint)
                        ? "与包内蓝图 ID 不一致。 " : "") + "已有绑定将被替换，模型参数记忆会保留。"
            }
        }
        onAccepted: {
            if (avatarBindings.bindFor(bindingId.text, path)) {
                panel.feedback = "已绑定 " + path.split("/").pop()
                panel.packagesTab = false
            } else panel.feedback = avatarBindings.error
        }
    }
    Dialog {
        id: unlinkConfirm
        title: "解除当前模型的菜单绑定？"
        anchors.centerIn: parent
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: avatarBindings.unbind(panel.unbinding)
    }
    Files.FolderDialog {
        id: backupDialog
        title: "选择菜单库备份目录"
        onAccepted: {
            const path = avatarBindings.backupLibrary(menuModel.localPath(selectedFolder))
            backupResult.title = path ? "菜单库已备份" : "备份失败"
            backupInfo.text = path || "请检查目录写入权限和剩余空间。"
            backupResult.open()
        }
    }
    Dialog {
        id: backupResult
        anchors.centerIn: parent
        width: parent.width - 48
        modal: true
        standardButtons: Dialog.Ok
        contentItem: Label { id: backupInfo; wrapMode: Text.WrapAnywhere; color: panel.accent }
    }
    Files.FileDialog {
        id: menuDialog
        title: panel.choosingFor ? "选择要绑定的菜单" : "载入本地菜单"
        nameFilters: ["VRChat 菜单包 (*.avtrmenu)", "旧版菜单 (*.json)"]
        onAccepted: {
            if (avatarBindings.selectMenu(panel.choosingFor, menuModel.localPath(selectedFile))) panel.hide()
        }
    }
    Files.FileDialog {
        id: imageDialog
        title: "选择圆盘背景"
        nameFilters: ["图片 (*.png *.jpg *.jpeg *.bmp *.webp)"]
        onAccepted: appSettings.diskBackground = menuModel.localPath(selectedFile)
    }
}
