#include "WindowPlacement.h"
#include "app/AppSettings.h"

#include <QGuiApplication>
#include <QScreen>
#include <QScopedValueRollback>

namespace {
QString screenId(QScreen *screen)
{
    const auto serial = screen->serialNumber().trimmed();
    return serial.isEmpty() || serial == "0" ? screen->name()
        : screen->manufacturer() + "/" + screen->model() + "/" + serial;
}

QPoint fit(QPoint point, const QSize &size, const QRect &area)
{
    const auto space = area.size() - size;
    return {qBound(area.x(), point.x(), area.x() + qMax(0, space.width())),
            qBound(area.y(), point.y(), area.y() + qMax(0, space.height()))};
}
}

QPoint WindowPlacement::position(const QRect &saved, const QRect &oldArea, const QRect &area,
                                 const QSize &size, bool sameScreen, bool disk)
{
    if (!sameScreen || !oldArea.isValid() || !saved.isValid())
        return fit(area.center() - QRect(QPoint(), size).center(), size, area);

    // Keep the exact logical position on an unchanged screen. The disk has transparent
    // margins, so let the user park it near an edge as long as its hub is accessible.
    if (oldArea == area) {
        if (disk && area.adjusted(32, 32, -32, -32).contains(saved.center()))
            return saved.topLeft();
        return fit(saved.topLeft(), size, area);
    }
    const auto mapAxis = [](int offset, int oldLength, int oldSize, int length, int newSize) {
        const double ratio = oldLength > oldSize ? double(offset) / (oldLength - oldSize) : .5;
        return qRound(qBound(0., ratio, 1.) * qMax(0, length - newSize));
    };
    const QPoint delta = saved.topLeft() - oldArea.topLeft();
    return area.topLeft() + QPoint(
        mapAxis(delta.x(), oldArea.width(), saved.width(), area.width(), size.width()),
        mapAxis(delta.y(), oldArea.height(), saved.height(), area.height(), size.height()));
}

void AppSettings::trackWindow(QWindow *window, QWindow *anchor)
{
    if (window) new WindowPlacement(this, window, anchor);
}

WindowPlacement::WindowPlacement(AppSettings *settings, QWindow *window, QWindow *anchor)
    : QObject(window), m_settings(settings), m_window(window), m_anchor(anchor),
      m_key(anchor ? "windows/settings/" : "windows/disk/")
{
    m_layoutTimer.setSingleShot(true);
    connect(&m_layoutTimer, &QTimer::timeout, this, &WindowPlacement::restore);
    connect(window, &QWindow::xChanged, this, &WindowPlacement::remember);
    connect(window, &QWindow::yChanged, this, &WindowPlacement::remember);
    connect(window, &QWindow::visibilityChanged, this, [this](QWindow::Visibility v) {
        if (v == QWindow::Hidden) remember();
        m_ready = false;
        if (v == QWindow::Windowed) restore();
    });
    for (auto *screen : QGuiApplication::screens()) watchScreen(screen);
    connect(qGuiApp, &QGuiApplication::screenAdded, this, [this](QScreen *screen) {
        watchScreen(screen);
        scheduleRestore();
    });
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, &WindowPlacement::scheduleRestore);
    connect(qGuiApp, &QGuiApplication::primaryScreenChanged, this, &WindowPlacement::scheduleRestore);
    connect(qGuiApp, &QCoreApplication::aboutToQuit, this, &WindowPlacement::remember);
    restore();
}

void WindowPlacement::watchScreen(QScreen *screen)
{
    connect(screen, &QScreen::availableGeometryChanged, this, &WindowPlacement::scheduleRestore);
    connect(screen, &QScreen::geometryChanged, this, &WindowPlacement::scheduleRestore);
    connect(screen, &QScreen::logicalDotsPerInchChanged, this, &WindowPlacement::scheduleRestore);
}

void WindowPlacement::scheduleRestore()
{
    // Windows sends multiple display and geometry changes while unplugging a monitor.
    m_layoutTimer.start(180);
}

void WindowPlacement::remember()
{
    if (!m_ready || m_restoring || m_layoutTimer.isActive()
        || m_window->visibility() == QWindow::Minimized) return;
    const auto frame = m_window->frameGeometry();
    auto *screen = QGuiApplication::screenAt(frame.center());
    if (!screen || !frame.isValid()) return;
    m_settings->store(m_key + "screen", screenId(screen));
    m_settings->store(m_key + "area", screen->availableGeometry());
    m_settings->store(m_key + "frame", frame);
}

void WindowPlacement::restore()
{
    if (m_restoring || m_window->visibility() != QWindow::Windowed) return;
    QScopedValueRollback<bool> guard(m_restoring, true);
    const auto &values = m_settings->m_values;
    const auto id = values.value(m_key + "screen").toString();
    const auto oldArea = values.value(m_key + "area").toRect();
    const auto saved = values.value(m_key + "frame").toRect();
    QScreen *target = nullptr;
    for (auto *screen : QGuiApplication::screens()) {
        if (screenId(screen) != id) continue;
        target = screen;
        if (screen->availableGeometry() == oldArea) break;
    }
    const bool same = target != nullptr;
    if (!target && m_anchor) target = m_anchor->screen();
    if (!target) target = QGuiApplication::primaryScreen();
    if (!target) return;

    const auto area = target->availableGeometry();
    if (!area.isValid()) return;
    if (m_window->screen() != target) m_window->setScreen(target);
    const auto margins = m_window->frameMargins();
    const auto limit = area.marginsRemoved(margins).size();
    if (limit.isValid()) m_window->resize(m_window->size().boundedTo(limit));
    const auto size = m_window->frameGeometry().size();
    auto point = position(saved, oldArea, area, size, same, !m_anchor);
    if (m_anchor && !same) {
        const auto host = m_anchor->frameGeometry();
        const int left = host.left() - size.width() - 8;
        const int right = host.right() + 9;
        point = fit({right + size.width() <= area.right() + 1 ? right : left,
                     host.center().y() - size.height()/2}, size, area);
    }
    m_window->setFramePosition(point);
    m_ready = true;
}
