#include "ClickThrough.h"
#include <QRegion>
#include <QGuiApplication>
#include <QQuickWindow>
#include <qt_windows.h>
#include "menu/RadialMenu.h"
#include "input/GlobalHotkey.h"

void ClickThrough::setDiskRadiusRatio(qreal ratio)
{
    ratio = qBound(0., ratio, 1.);
    if (qFuzzyCompare(m_ratio, ratio)) return;
    m_ratio = ratio;
    updateMask();
    emit changed();
}

void ClickThrough::setInteractive(bool value)
{
    if (m_interactive == value) return;
    m_interactive = value;
    updateMask();
    emit changed();
}

void ClickThrough::setEnabled(bool enabled)
{
    if (enabled == m_enabled) return;
    m_enabled = enabled;
    updatePolling();
    emit enabledChanged();
}

void ClickThrough::updatePolling()
{
    if (!m_window || QGuiApplication::platformName() != "windows") return;
    if (m_enabled && m_window->isVisible() && m_window->visibility() != QWindow::Minimized)
        m_timer.start();
    else
        m_timer.stop();
    sample();
}

void ClickThrough::bindInput(GlobalHotkey *input)
{
    m_raw = input->rawAvailable();
    connect(input, &GlobalHotkey::menuKey, this, [this](int number, bool down) {
        if (!m_window || !m_menu) return;
        if (down && (!m_window->isVisible() || m_window->visibility() == QWindow::Minimized
                     || (m_settings && m_settings->isVisible()))) return;
        m_menu->menuKey(number, down);
    }, Qt::QueuedConnection);
    connect(input, &GlobalHotkey::altInput, this, [this](bool held) {
        m_altMismatch = 0;
        m_rawAlt = held;
        sample();
    });
    connect(input, &GlobalHotkey::pointerMoved, this, [this](QPoint pos) {
        if (m_enabled && !m_alt) route(&pos);
    });
    connect(input, &GlobalHotkey::pointerInput, this, [this](Qt::MouseButtons buttons, QPoint pos) {
        m_buttonMismatch = 0;
        m_rawButtons = buttons;
        if (m_enabled) route(&pos);
    });
}

void ClickThrough::sample()
{
    route(nullptr);
}

void ClickThrough::route(const QPoint *nativePosition)
{
    if (!m_window || !m_menu || QGuiApplication::platformName() != "windows") return;
    const bool visible = m_enabled && m_window->isVisible() && m_window->visibility() != QWindow::Minimized;
    const bool physicalAlt = GetAsyncKeyState(VK_MENU) & 0x8000;
    // A native menu or move loop can consume the final key-up.
    if (physicalAlt || !m_rawAlt) m_altMismatch = 0;
    else if (!nativePosition && ++m_altMismatch >= 3) m_rawAlt = false;
    const bool alt = visible && (m_rawAlt || physicalAlt);
    if (m_menu->acceptHoverEvents() != (!m_enabled || alt))
        m_menu->setAcceptHoverEvents(!m_enabled || alt);
    if (alt != m_alt) {
        if (!alt) {
            // Retire Qt's gesture before enabling background clicks. A press
            // delivered to Qt must never be completed by a raw mouse release.
            const auto hwnd = reinterpret_cast<HWND>(m_window->winId());
            const bool grabbed = m_menu->window() && m_menu->window()->mouseGrabberItem() == m_menu;
            if (grabbed) m_menu->ungrabMouse();
            if (GetCapture() == hwnd) ReleaseCapture();
            m_menu->cancelInput();
            m_observing = false;
            m_buttonMismatch = 0;
            if (!nativePosition) m_buttons = m_rawButtons;
            if (grabbed) qInfo() << "[input] retired Qt mouse grab";
        }
        m_alt = alt;
        emit altChanged();
        updateMask();
        if (!alt && visible) {
            // Qt can deliver a late leave or focus change after the flag update.
            // Recheck the stationary cursor without synthesizing a button edge.
            QTimer::singleShot(0, this, [this] {
                if (!m_window || !m_menu || !m_enabled || m_alt || !m_window->isVisible()
                    || m_window->visibility() == QWindow::Minimized) return;
                if (!m_timer.isActive()) m_timer.start();
                m_last = QPoint(-10000, -10000);
                sample();
                m_window->requestUpdate();
            });
        }
        const auto hwnd = reinterpret_cast<HWND>(m_window->winId());
        m_loggedHover = m_loggedPress = false;
        qInfo() << "[input] Alt" << alt << "transparent"
                << bool(GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TRANSPARENT);
    }

    QPoint local;
    if (visible) {
        POINT pt{};
        if (nativePosition) pt = {nativePosition->x(), nativePosition->y()};
        else if (!GetCursorPos(&pt)) return;
        const auto hwnd = reinterpret_cast<HWND>(m_window->winId());
        RECT client{};
        if (!ScreenToClient(hwnd, &pt) || !GetClientRect(hwnd, &client)
            || client.right <= 0 || client.bottom <= 0) return;
        local = QPoint(qRound(double(pt.x) * m_window->width() / client.right),
                       qRound(double(pt.y) * m_window->height() / client.bottom));
    }
    const bool overSettings = visible && m_settings && m_settings->isVisible()
        && m_settings->visibility() != QWindow::Minimized
        && m_settings->frameGeometry().contains(m_window->mapToGlobal(local));
    const auto modal = QGuiApplication::modalWindow();
    if (!visible || alt || overSettings || (modal && modal->isVisible())) {
        if (m_observing) {
            m_observing = false;
            m_menu->cancelInput();
            m_menu->setHoverIndex(-1);
        }
        // Keep the baseline current even while Qt owns the pointer.
        m_buttons = m_rawButtons;
        return;
    }

    Qt::MouseButtons buttons = m_rawButtons;
    if (!nativePosition) {
        Qt::MouseButtons physical;
        const bool swap = GetSystemMetrics(SM_SWAPBUTTON);
        if (GetAsyncKeyState(swap ? VK_RBUTTON : VK_LBUTTON) & 0x8000) physical |= Qt::LeftButton;
        if (GetAsyncKeyState(swap ? VK_LBUTTON : VK_RBUTTON) & 0x8000) physical |= Qt::RightButton;
        // Let queued WM_INPUT edges arrive first. Recover if they stop after Alt.
        if (physical == buttons) m_buttonMismatch = 0;
        else if (!m_raw || ++m_buttonMismatch >= 2) {
            buttons = m_rawButtons = physical;
            m_buttonMismatch = 0;
        }
    }
    if (m_observing && local == m_last && buttons == m_buttons) return;
    const auto previous = (m_observing || nativePosition) ? m_buttons : buttons;
    m_observing = true;
    m_buttons = buttons;
    m_last = local;
    const bool inside = m_disk.contains(local);
    if (inside && !m_loggedHover) {
        m_loggedHover = true;
        qInfo() << "[input] cursor entered disk" << (nativePosition ? "raw" : "poll");
    }
    const auto pos = inside || m_menu->ownsPuppet() ? m_menu->mapFromScene(local) : QPointF(-10000,-10000);
    if (inside && (buttons & ~previous) && !m_loggedPress) {
        m_loggedPress = true;
        qInfo() << "[input] first disk press" << (nativePosition ? "raw" : "poll");
    }
    m_menu->observePointer(pos, buttons, previous);
}

void ClickThrough::attach(QWindow *window, QObject *menu, QWindow *settings)
{
    if (m_window == window) return;
    if (m_window) {
        disconnect(m_window, nullptr, this, nullptr);
        m_window->setMask({});
    }
    m_window = window;
    m_settings = settings;
    m_menu = qobject_cast<RadialMenu *>(menu);
    m_timer.setTimerType(Qt::PreciseTimer);
    m_timer.setInterval(8);
    connect(&m_timer, &QTimer::timeout, this, &ClickThrough::sample, Qt::UniqueConnection);
    m_timer.stop();
    if (!window) return;
    connect(window, &QWindow::visibilityChanged, this, &ClickThrough::updatePolling);
    connect(window, &QWindow::visibilityChanged, this, [this] {
        if (m_menu && (!m_window->isVisible() || m_window->visibility() == QWindow::Minimized))
            m_menu->clearKeyboard();
    });
    if (settings) connect(settings, &QWindow::visibleChanged, this, [this](bool visible) {
        if (visible && m_menu) m_menu->clearKeyboard();
    });
    connect(window, &QWindow::widthChanged, this, &ClickThrough::updateMask);
    connect(window, &QWindow::heightChanged, this, &ClickThrough::updateMask);
    connect(window, &QWindow::screenChanged, this, &ClickThrough::updateMask);
    updateMask();
    updatePolling();
}

void ClickThrough::updateMask()
{
    if (!m_window) return;
    const QSize size = m_window->size();
    const int d = qCeil(qMin(size.width(), size.height()) * m_ratio);
    const QRect disk((size.width()-d)/2, (size.height()-d)/2, d, d);
    m_disk = QRegion(disk, QRegion::Ellipse);
    m_window->setMask(m_interactive ? m_disk : QRegion());
}
