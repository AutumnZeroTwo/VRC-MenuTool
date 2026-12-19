#pragma once

#include <QObject>
#include <QPointer>
#include <QWindow>
#include <QTimer>
#include <QRegion>
class RadialMenu;
class GlobalHotkey;

// 仅裁剪圆盘窗口的命中区域。独立设置窗口始终由 Windows 正常分发输入。
class ClickThrough : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool altHeld READ altHeld NOTIFY altChanged)
    Q_PROPERTY(qreal diskRadiusRatio READ diskRadiusRatio WRITE setDiskRadiusRatio NOTIFY changed)
    Q_PROPERTY(bool interactive READ interactive WRITE setInteractive NOTIFY changed)
public:
    using QObject::QObject;
    qreal diskRadiusRatio() const { return m_ratio; }
    void setDiskRadiusRatio(qreal ratio);
    bool interactive() const { return m_interactive; }
    void setInteractive(bool value);
    bool enabled() const { return m_enabled; }
    bool altHeld() const { return m_alt; }
    void setEnabled(bool enabled);
    void bindInput(GlobalHotkey *input);
    Q_INVOKABLE void attach(QWindow *window, QObject *menu, QWindow *settings);
signals:
    void changed();
    void enabledChanged();
    void altChanged();
private:
    void updateMask();
    void sample();
    void route(const QPoint *nativePosition);
    QRegion m_disk;
    bool m_loggedHover = false;
    bool m_loggedPress = false;
    bool m_raw = false;
    bool m_rawAlt = false;
    int m_buttonMismatch = 0;
    int m_altMismatch = 0;
    Qt::MouseButtons m_rawButtons;
    void updatePolling();
    QTimer m_timer;
    QPointer<RadialMenu> m_menu;
    QPointer<QWindow> m_settings;
    bool m_enabled = false;
    bool m_alt = false;
    bool m_observing = false;
    Qt::MouseButtons m_buttons;
    QPoint m_last;
    QPointer<QWindow> m_window;
    qreal m_ratio = 1.;
    bool m_interactive = true;
};
