#include "TrayController.h"

#include <QApplication>
#include <QScreen>
#include <qt_windows.h>
#include <shellapi.h>

namespace {
constexpr UINT kTrayMessage = WM_APP + 37;
NOTIFYICONDATAW trayData(WId id)
{
    NOTIFYICONDATAW data{};
    data.cbSize = sizeof(data);
    data.hWnd = reinterpret_cast<HWND>(id);
    data.uID = 1;
    return data;
}
}

void TrayController::notifyUpdate(const QString &version)
{
    if (!m_registered) return;
    auto data = trayData(winId());
    data.uFlags = NIF_INFO;
    data.dwInfoFlags = NIIF_INFO | NIIF_NOSOUND;
    const auto title = tr("VRC-MenuTool 发现新版本 %1").arg(version);
    const auto text = tr("打开详细设置，点击底部的更新提示即可下载。");
    lstrcpynW(data.szInfoTitle, reinterpret_cast<LPCWSTR>(title.utf16()), 64);
    lstrcpynW(data.szInfo, reinterpret_cast<LPCWSTR>(text.utf16()), 256);
    Shell_NotifyIconW(NIM_MODIFY, &data);
}

TrayController::TrayController()
{
    m_retry.setInterval(3000);
    connect(&m_retry, &QTimer::timeout, this, &TrayController::syncIcon);
    m_toggle = m_menu.addAction(QString(), this, &TrayController::toggle);
    m_menu.setDefaultAction(m_toggle);
    m_menu.addAction(tr("打开设置"), this, [this] {
        restore();
        emit settingsRequested();
    });
    m_menu.addAction(tr("将圆盘移到屏幕中央"), this, [this] { restore(true); });
    m_menu.addSeparator();
    m_menu.addAction(tr("退出程序"), this, &TrayController::quitRequested);

    connect(qApp, &QCoreApplication::aboutToQuit, this, &TrayController::removeIcon);
}

TrayController::~TrayController()
{
    removeIcon();
}

bool TrayController::available() const
{
    return m_registered;
}

void TrayController::removeIcon()
{
    m_retry.stop();
    if (!m_registered) return;
    auto data = trayData(winId());
    Shell_NotifyIconW(NIM_DELETE, &data);
    m_registered = false;
    emit availableChanged();
}

void TrayController::syncIcon()
{
    if (!m_window || QGuiApplication::platformName() != "windows") return;
    auto data = trayData(winId());
    data.uFlags = NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP | NIF_ICON;
    data.uCallbackMessage = kTrayMessage;
    const auto tip = isShown() ? L"VRC-MenuTool · 右键打开菜单" : L"VRC-MenuTool · 单击恢复";
    lstrcpynW(data.szTip, tip, ARRAYSIZE(data.szTip));
    const int size = GetSystemMetrics(SM_CXSMICON);
    data.hIcon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1),
                                               IMAGE_ICON, size, size, LR_DEFAULTCOLOR));
    if (!data.hIcon)
        data.hIcon = QApplication::windowIcon().pixmap(size).toImage().toHICON();

    const bool previous = m_registered;
    bool ok = previous && data.hIcon && Shell_NotifyIconW(NIM_MODIFY, &data);
    if (!ok && data.hIcon) {
        SetLastError(ERROR_SUCCESS);
        ok = Shell_NotifyIconW(NIM_ADD, &data);
        if (!ok && !m_retry.isActive()) {
            const auto error = GetLastError();
            qWarning() << "[托盘] NIM_ADD error" << error << "shell"
                       << bool(FindWindowW(L"Shell_TrayWnd", nullptr)) << "hwnd" << IsWindow(data.hWnd);
        }
        if (ok) {
            data.uVersion = NOTIFYICON_VERSION_4;
            m_version4 = Shell_NotifyIconW(NIM_SETVERSION, &data);
            qInfo() << "[托盘] Windows 已注册 VRC-MenuTool" << "v4" << m_version4;
        }
    }
    if (data.hIcon) DestroyIcon(data.hIcon);
    m_registered = ok;
    if (ok) m_retry.stop();
    else if (!m_retry.isActive()) {
        qWarning() << "[托盘] 注册失败，暂时使用任务栏，稍后重试";
        m_retry.start();
    }
    if (previous != ok) {
        emit availableChanged();
        // Explorer 重启期间如果图标丢失，让已隐藏的圆盘回到任务栏。
        if (!ok && m_window && !m_window->isVisible()) m_window->showMinimized();
    }
}

bool TrayController::nativeEvent(const QByteArray &type, void *message, qintptr *result)
{
    const auto *msg = static_cast<MSG *>(message);
    if (m_taskbarCreated && msg->message == m_taskbarCreated) {
        QTimer::singleShot(0, this, &TrayController::syncIcon);
    } else if (msg->message == kTrayMessage) {
        const UINT event = LOWORD(msg->lParam);
        if (event == NIN_SELECT || event == NIN_KEYSELECT ||
            (!m_version4 && event == WM_LBUTTONUP)) {
            restore();
        } else if (event == WM_CONTEXTMENU || (!m_version4 && event == WM_RBUTTONUP)) {
            m_menu.popup(QCursor::pos());
            SetForegroundWindow(reinterpret_cast<HWND>(m_menu.winId()));
        }
        *result = 0;
        return true;
    }
    return QWidget::nativeEvent(type, message, result);
}

void TrayController::attach(QWindow *window)
{
    if (!window || m_window == window) return;
    if (m_window) disconnect(m_window, nullptr, this, nullptr);
    m_window = window;
    m_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    window->setIcon(QApplication::windowIcon());
    connect(window, &QWindow::visibilityChanged, this, &TrayController::updateMenu);
    updateMenu();
}

bool TrayController::isShown() const
{
    return m_window && m_window->isVisible() && m_window->visibility() != QWindow::Minimized;
}

void TrayController::updateMenu()
{
    m_toggle->setText(isShown() ? tr("隐藏圆盘") : tr("显示圆盘"));
    syncIcon();
}

void TrayController::restore(bool center)
{
    if (!m_window) return;
    const bool passive = QGuiApplication::platformName() == "windows"
                         && m_window->flags().testFlag(Qt::WindowDoesNotAcceptFocus);
    if (passive && m_window->isVisible()) ShowWindow(reinterpret_cast<HWND>(m_window->winId()), SW_SHOWNOACTIVATE);
    else m_window->showNormal();
    if (QGuiApplication::platformName() == "windows") {
        const auto hwnd = reinterpret_cast<HWND>(m_window->winId());
        if (!passive && IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
    }
    if (center || !QGuiApplication::screenAt(m_window->geometry().center())) {
        auto *screen = QGuiApplication::screenAt(QCursor::pos());
        if (!screen) screen = QGuiApplication::primaryScreen();
        if (screen) {
            const QRect area = screen->availableGeometry();
            m_window->setPosition(area.x() + (area.width() - m_window->width()) / 2,
                                  area.y() + qMax(0, (area.height() - m_window->height()) / 2));
        }
    }
    if (QGuiApplication::platformName() == "windows") {
        const auto hwnd = reinterpret_cast<HWND>(m_window->winId());
        if (!SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                          SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW))
            qWarning() << "[window] SetWindowPos failed" << GetLastError();
    } else {
        m_window->raise();
    }
    if (!m_window->flags().testFlag(Qt::WindowDoesNotAcceptFocus)) m_window->requestActivate();
    updateMenu();
}

void TrayController::minimize()
{
    if (!m_window) return;
    syncIcon();
    if (available()) m_window->hide();
    else m_window->showMinimized();
}

void TrayController::toggle()
{
    if (isShown()) minimize();
    else restore();
    qInfo() << "[window]" << (isShown() ? "shown" : "hidden");
}

void TrayController::toggleFromHotkey()
{
    if (!m_window) return;
    const auto target = reinterpret_cast<HWND>(m_window->winId());
    const bool native = QGuiApplication::platformName() == "windows";
    const bool show = !isShown() || (native && (IsIconic(target) || !IsWindowVisible(target)));
    const bool background = native && GetForegroundWindow() != target;
    if (show) restore();
    else if (native && m_window->flags().testFlag(Qt::WindowDoesNotAcceptFocus))
        ShowWindow(target, SW_SHOWMINNOACTIVE);
    else m_window->showMinimized();
    QTimer::singleShot(150, this, [this, show, background] {
        if (!m_window || QGuiApplication::platformName() != "windows") return;
        const auto hwnd = reinterpret_cast<HWND>(m_window->winId());
        RECT rect{};
        GetWindowRect(hwnd, &rect);
        const POINT center{(rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2};
        qInfo() << "[hotkey]" << (show ? "restore" : "minimize") << "background" << background
                << "visible" << bool(IsWindowVisible(hwnd)) << "minimized" << bool(IsIconic(hwnd))
                << "topmost" << bool(GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST)
                << "centerHit" << (WindowFromPoint(center) == hwnd);
    });
}
