#pragma once

#include <QWidget>
#include <QAbstractNativeEventFilter>
#include <QTimer>

class DoubleCtrlRDetector
{
public:
    explicit DoubleCtrlRDetector(bool initiallyDown = false) : m_down(initiallyDown) {}
    bool sample(bool down, bool ctrl, quint32 nowMs);

private:
    bool m_down;
    bool m_waiting = false;
    quint32 m_first = 0;
};

// This hidden window outlives any hide/minimize cycles of the visible menu.
class GlobalHotkey : public QWidget, public QAbstractNativeEventFilter
{
    Q_OBJECT
public:
    explicit GlobalHotkey(bool enabled = true);
    void setShortcutEnabled(bool enabled);
    bool rawAvailable() const { return m_registered; }
    ~GlobalHotkey() override;

signals:
    void menuKey(int number, bool down);
    void doublePressed();
    void altInput(bool held);
    void pointerMoved(QPoint nativePosition);
    void pointerInput(Qt::MouseButtons buttons, QPoint nativePosition);

private:
    friend class MenuTests;
    bool nativeEventFilter(const QByteArray &type, void *message, qintptr *result) override;
    void handleKey(unsigned short key, bool down, quint32 time);
    bool m_leftCtrl = false;
    bool m_rightCtrl = false;
    DoubleCtrlRDetector m_detector;
    QTimer m_fallback;
    bool m_shortcutEnabled = false;
    bool m_leftAlt = false, m_rightAlt = false;
    Qt::MouseButtons m_buttons;
    quint32 m_lastMotion = 0;
    bool m_menuKeys[15]{};
    bool m_registered = false;
    bool m_systemHotkey = false;
    static constexpr int hotkeyId = 0x4352;
};
