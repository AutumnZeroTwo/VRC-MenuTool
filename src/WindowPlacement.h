#pragma once

#include <QPointer>
#include <QTimer>
#include <QWindow>

class AppSettings;

class WindowPlacement : public QObject
{
public:
    WindowPlacement(AppSettings *settings, QWindow *window, QWindow *anchor);
    static QPoint position(const QRect &saved, const QRect &oldArea, const QRect &area,
                           const QSize &size, bool sameScreen, bool disk);

private:
    void watchScreen(QScreen *screen);
    void restore();
    void remember();
    void scheduleRestore();

    AppSettings *m_settings;
    QWindow *m_window;
    QPointer<QWindow> m_anchor;
    QString m_key;
    QTimer m_layoutTimer;
    bool m_restoring = false;
    bool m_ready = false;
};
