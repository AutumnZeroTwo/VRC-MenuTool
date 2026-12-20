#include "GlobalHotkey.h"

#include <QApplication>
#include <qt_windows.h>

bool DoubleCtrlRDetector::sample(bool down, bool ctrl, quint32 nowMs)
{
    if (down == m_down) return false;
    m_down = down;
    if (!down) return false;
    if (!ctrl) {
        m_waiting = false;
        return false;
    }
    // Unsigned subtraction also works when the Windows message clock wraps.
    if (m_waiting && nowMs - m_first <= 400) {
        m_waiting = false;
        return true;
    }
    m_waiting = true;
    m_first = nowMs;
    return false;
}

GlobalHotkey::GlobalHotkey(bool enabled)
{
    if (QGuiApplication::platformName() != "windows") return;
    const auto hwnd = reinterpret_cast<HWND>(winId());
    // Windows permits one recipient per usage per process. Share it with the shortcut fallback.
    RAWINPUTDEVICE devices[] = {{1, 6, RIDEV_INPUTSINK, hwnd}, {1, 2, RIDEV_INPUTSINK, hwnd}};
    m_registered = RegisterRawInputDevices(devices, 2, sizeof(RAWINPUTDEVICE));
    if (!m_registered) {
        const auto error = GetLastError();
        qWarning() << "[input] Raw Input registration failed" << error << "using polling";
    } else {
        qInfo() << "[input] Raw Input INPUTSINK keyboard + mouse registered";
    }
    qApp->installNativeEventFilter(this);
    m_fallback.setTimerType(Qt::PreciseTimer);
    connect(&m_fallback, &QTimer::timeout, this, [this] {
        m_leftCtrl = (GetAsyncKeyState(VK_LCONTROL) & 0x8000) != 0;
        m_rightCtrl = (GetAsyncKeyState(VK_RCONTROL) & 0x8000) != 0;
        handleKey('R', (GetAsyncKeyState('R') & 0x8000) != 0, GetTickCount());
    });
    setShortcutEnabled(enabled);
}

void GlobalHotkey::setShortcutEnabled(bool enabled)
{
    if (m_shortcutEnabled == enabled || QGuiApplication::platformName() != "windows") return;
    m_shortcutEnabled = enabled;
    m_detector = DoubleCtrlRDetector();
    m_leftCtrl = m_rightCtrl = false;
    const auto hwnd = reinterpret_cast<HWND>(winId());
    if (!enabled) {
        if (m_systemHotkey) UnregisterHotKey(hwnd, hotkeyId);
        m_systemHotkey = false;
        m_fallback.stop();
        qInfo() << "[hotkey] released Ctrl+R";
        return;
    }
    m_systemHotkey = RegisterHotKey(hwnd, hotkeyId, MOD_CONTROL | MOD_NOREPEAT, 'R');
    if (m_systemHotkey) qInfo() << "[hotkey] Ctrl+R registered via RegisterHotKey";
    else {
        const auto error = GetLastError();
        qWarning() << "[hotkey] RegisterHotKey failed" << error
                   << (m_registered ? "using Raw Input" : "using polling");
        if (!m_registered) m_fallback.start(8);
    }
}

GlobalHotkey::~GlobalHotkey()
{
    qApp->removeNativeEventFilter(this);
    if (m_systemHotkey) UnregisterHotKey(reinterpret_cast<HWND>(winId()), hotkeyId);
    if (m_registered) {
        RAWINPUTDEVICE devices[] = {{1, 6, RIDEV_REMOVE, nullptr}, {1, 2, RIDEV_REMOVE, nullptr}};
        RegisterRawInputDevices(devices, 2, sizeof(RAWINPUTDEVICE));
    }
}

bool GlobalHotkey::nativeEventFilter(const QByteArray &type, void *message, qintptr *)
{
    if (type != "windows_generic_MSG") return false;
    const auto *msg = static_cast<const MSG *>(message);
    if (m_systemHotkey && msg->message == WM_HOTKEY && msg->wParam == hotkeyId
        && msg->hwnd == reinterpret_cast<HWND>(winId())) {
        // MOD_NOREPEAT delivers one message per press, without a key-up.
        const bool twice = m_detector.sample(true, true, msg->time);
        m_detector.sample(false, true, msg->time);
        if (twice) QMetaObject::invokeMethod(this, &GlobalHotkey::doublePressed, Qt::QueuedConnection);
        return true;
    }
    if (m_registered && msg->message == WM_INPUT && msg->hwnd == reinterpret_cast<HWND>(winId())) {
        RAWINPUT input{};
        UINT bytes = sizeof(input);
        const UINT count = GetRawInputData(reinterpret_cast<HRAWINPUT>(msg->lParam),
                                           RID_INPUT, &input, &bytes, sizeof(RAWINPUTHEADER));
        if (count != UINT(-1) && count >= sizeof(RAWINPUTHEADER) + sizeof(RAWKEYBOARD)
            && input.header.dwType == RIM_TYPEKEYBOARD) {
            const auto &kb = input.data.keyboard;
            const auto key = kb.VKey == VK_CONTROL
                ? ((kb.Flags & RI_KEY_E0) ? VK_RCONTROL : VK_LCONTROL) : kb.VKey;
            const bool down = !(kb.Flags & RI_KEY_BREAK);
            const int menuCode = key >= '0' && key <= '9' ? key - '0'
                            : key >= VK_NUMPAD0 && key <= VK_NUMPAD9 ? key - VK_NUMPAD0
                            : key == VK_RETURN ? 10
                            : key >= VK_LEFT && key <= VK_DOWN ? 11 + key - VK_LEFT : -1;
            const bool modified = (GetAsyncKeyState(VK_CONTROL) | GetAsyncKeyState(VK_MENU)
                        | GetAsyncKeyState(VK_SHIFT) | GetAsyncKeyState(VK_LWIN)
                        | GetAsyncKeyState(VK_RWIN)) & 0x8000;
            if (menuCode >= 0 && m_menuKeys[menuCode] != down) {
                m_menuKeys[menuCode] = down;
                if (!down || !modified)
                    emit menuKey(menuCode, down);
            }
            if (key == VK_MENU || key == VK_LMENU || key == VK_RMENU) {
                const bool right = key == VK_RMENU || (key == VK_MENU && (kb.Flags & RI_KEY_E0));
                auto &held = right ? m_rightAlt : m_leftAlt;
                if (held != down) {
                    held = down;
                    emit altInput(m_leftAlt || m_rightAlt);
                }
            } else if (m_shortcutEnabled && !m_systemHotkey
                       && (key == VK_LCONTROL || key == VK_RCONTROL || key == 'R')) {
                handleKey(key, down, msg->time);
            }
        } else if (count != UINT(-1) && count >= sizeof(RAWINPUTHEADER) + sizeof(RAWMOUSE)
                   && input.header.dwType == RIM_TYPEMOUSE) {
            const auto flags = input.data.mouse.usButtonFlags;
            if (!(flags & (RI_MOUSE_LEFT_BUTTON_DOWN | RI_MOUSE_LEFT_BUTTON_UP |
                           RI_MOUSE_RIGHT_BUTTON_DOWN | RI_MOUSE_RIGHT_BUTTON_UP))) {
                // Coalesce high polling-rate mice without delaying button edges.
                if (quint32(msg->time - m_lastMotion) >= 8) {
                    m_lastMotion = msg->time;
                    emit pointerMoved(QPoint(msg->pt.x, msg->pt.y));
                }
                return false;
            }
            const bool swap = GetSystemMetrics(SM_SWAPBUTTON);
            const auto left = swap ? Qt::RightButton : Qt::LeftButton;
            const auto right = swap ? Qt::LeftButton : Qt::RightButton;
            const QPoint pos(msg->pt.x, msg->pt.y);
            const auto change = [&](Qt::MouseButton button, bool down) {
                // Forward fresh edges even after a native loop swallowed a release.
                m_buttons.setFlag(button, down);
                emit pointerInput(m_buttons, pos);
            };
            if (flags & RI_MOUSE_LEFT_BUTTON_DOWN) change(left, true);
            if (flags & RI_MOUSE_LEFT_BUTTON_UP) change(left, false);
            if (flags & RI_MOUSE_RIGHT_BUTTON_DOWN) change(right, true);
            if (flags & RI_MOUSE_RIGHT_BUTTON_UP) change(right, false);
        }
    }
    // Let DefWindowProc perform the required WM_INPUT cleanup.
    return false;
}

void GlobalHotkey::handleKey(unsigned short key, bool down, quint32 time)
{
    if (key == VK_LCONTROL) m_leftCtrl = down;
    else if (key == VK_RCONTROL) m_rightCtrl = down;
    else if (key == 'R' && m_detector.sample(down, m_leftCtrl || m_rightCtrl, time))
        QMetaObject::invokeMethod(this, &GlobalHotkey::doublePressed, Qt::QueuedConnection);
}
