#pragma once

#include <QMenu>
#include <QPointer>
#include <QTimer>
#include <QWindow>

// 隐藏的顶层窗口负责接收 Windows 托盘回调及 TaskbarCreated 广播。
class TrayController : public QWidget
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)

public:
    TrayController();
    ~TrayController() override;

    bool available() const;
    Q_INVOKABLE void restore(bool center = false);
    Q_INVOKABLE void attach(QWindow *window);
    Q_INVOKABLE void minimize();
    Q_INVOKABLE void toggle();
    void toggleFromHotkey();
    void notifyUpdate(const QString &version);

signals:
    void availableChanged();
    void settingsRequested();
    void quitRequested();

private:
    friend class MenuTests;
    bool nativeEvent(const QByteArray &type, void *message, qintptr *result) override;
    void syncIcon();
    void removeIcon();
    bool isShown() const;
    void updateMenu();

    QPointer<QWindow> m_window;
    QMenu m_menu;
    QTimer m_retry;
    bool m_registered = false;
    bool m_version4 = false;
    unsigned int m_taskbarCreated = 0;
    QAction *m_toggle;
};
