import QtQuick
import FluentUI
import VRCMenuTool 1.0

Window {
    id: window
    visible: true
    width: Math.min(860, Screen.desktopAvailableWidth)
    height: Math.min(900, Screen.desktopAvailableHeight)
    title: "VRC-MenuTool"
    color: "transparent"
    flags: Qt.Window | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
           | (appSettings.passMouse ? Qt.WindowDoesNotAcceptFocus : 0)
           | (appSettings.passMouse && !clickThrough.altHeld ? Qt.WindowTransparentForInput : 0)
    Binding { target: clickThrough; property: "enabled"; value: appSettings.passMouse }
    property bool pendingBinding: false
    property bool bindingPrompt: false

    Shortcut {
        sequence: "Escape"
        onActivated: navigator.goBack()
    }
    Shortcut {
        sequence: "Ctrl+,"
        onActivated: openDetails()
    }

    onVisibilityChanged: {
        if ((!visible || window.visibility === Window.Minimized) && menu) {
            menu.cancelInput()
            settings.hide()
        } else if (visible && pendingBinding) {
            Qt.callLater(showBinding)
        }
    }

    function showBinding() {
        pendingBinding = avatarBindings.needsBinding
        if (pendingBinding && visible && visibility !== Window.Minimized) {
            pendingBinding = false
            openDetails()
            bindingPrompt = true
        }
    }

    function openDetails() {
        bindingPrompt = false
        menu.cancelInput()
        settings.present()
    }

    function applyTheme() {
        FluTheme.darkMode = appSettings.theme === "light" ? FluThemeType.Light
                          : appSettings.theme === "system" ? FluThemeType.System : FluThemeType.Dark
    }

    RadialMenu {
        id: menu
        objectName: "desktopMenu"
        anchors.fill: parent
        anchors.margins: 10
        diskScale: appSettings.diskScale
        opacity: appSettings.diskOpacity
        diskColor: appSettings.diskColor
        backgroundImage: appSettings.diskBackground
        iconScale: appSettings.desktopIcon
        fontScale: appSettings.desktopFont
        keyboardMenu: appSettings.keyboardActive
        quickSelect: appSettings.quickSelect
        onSettingsClicked: navigator.openSettings()
        Component.onCompleted: navigator.attachMenu(menu)
    }

    Binding {
        target: clickThrough
        property: "diskRadiusRatio"
        value: ((Math.min(menu.width, menu.height) - 12) * menu.diskScale + 8)
               / Math.max(1, Math.min(window.width, window.height))
    }
    Binding {
        target: clickThrough
        property: "interactive"
        value: !menu.adjusting
    }

    onClosing: function(event) {
        event.accepted = false
        settings.hide()
        trayController.minimize()
    }

    SettingsWindow {
        id: settings
    }

    Connections {
        target: avatarBindings
        function onBindingRequested() { if (!settings.visible || !settings.libraryOpen) window.showBinding() }
        function onChanged() {
            if (!avatarBindings.needsBinding) {
                window.pendingBinding = false
                if (window.bindingPrompt && !settings.choosingMenu) settings.hide()
                window.bindingPrompt = false
            }
        }
    }
    Connections {
        target: navigator
        function onManageAppsRequested() {
            if (!window.visible || window.visibility === Window.Minimized) trayController.restore()
            window.openDetails()
            settings.showApps()
        }
        function onDetailsRequested() {
            if (!window.visible || window.visibility === Window.Minimized) trayController.restore()
            window.openDetails()
        }
        function onPageChanged() {
            menu.setPage(navigator.controls, navigator.title, navigator.isMainPage, menuModel.icons)
            navigator.applyState(menu)
            menu.statusText = navigator.statusText
        }
        function onStatusChanged() { menu.statusText = navigator.statusText }
        function onStateChanged() { navigator.applyState(menu) }
    }
    Connections {
        target: appSettings
        function onThemeChanged() { window.applyTheme() }
        function onOscTargetChanged() { oscSender.target = appSettings.oscTarget }
        function onClickVolumeChanged() { soundPlayer.volume = appSettings.clickVolume }
        function onVrDebugChanged() { vrOverlay.debugInfo = appSettings.vrDebug }
        function onVrFlipVerticalChanged() { vrOverlay.flipVertical = appSettings.vrFlipVertical }
    }
    Connections {
        target: trayController
        function onSettingsRequested() { window.openDetails() }
    }
    Component.onCompleted: {
        navigator.reset()
        window.applyTheme()
        oscSender.target = appSettings.oscTarget
        soundPlayer.volume = appSettings.clickVolume
        vrOverlay.debugInfo = appSettings.vrDebug
        vrOverlay.flipVertical = appSettings.vrFlipVertical
        appSettings.trackWindow(window, null)
        appSettings.trackWindow(settings, window)
        trayController.attach(window)
        clickThrough.attach(window, menu, settings)
    }
}
