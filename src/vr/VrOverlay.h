#pragma once

#include <QImage>
#include <QElapsedTimer>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QTimer>

class MenuModel;
class MenuNavigator;
class RadialMenu;
class SoundPlayer;
class AppSettings;

/// VR overlay：把圆盘画成贴图挂到右手手柄上，摇杆移光标、扳机点击；页面与 toggle 状态走共享的 MenuNavigator。
class VrOverlay : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(bool debugInfo READ debugInfo WRITE setDebugInfo NOTIFY debugInfoChanged)
    Q_PROPERTY(bool flipVertical READ flipVertical WRITE setFlipVertical NOTIFY flipVerticalChanged)

public:
    explicit VrOverlay(MenuModel *model, MenuNavigator *navigator, QObject *parent = nullptr);
    ~VrOverlay() override;

    /// overlay 是否已成功创建。
    Q_PROPERTY(bool connecting READ connecting NOTIFY connectingChanged)
    bool connecting() const { return m_connecting != nullptr; }
    bool active() const;
    /// 最近一次启动结果或运行状态描述。
    QString status() const;
    /// 是否在画面上叠加调试标记（手柄数据 + 四角 TL/TR/BL/BR）。
    bool debugInfo() const;
    void setDebugInfo(bool value);
    /// 是否把画面上下翻转（SteamVR 对行序的解释不一致时用它在设置里直接纠正）。
    bool flipVertical() const;
    void setFlipVertical(bool value);

    /// 异步请求启动，实际结果通过 active 和 status 返回。
    Q_INVOKABLE bool start();
    /// 关闭 overlay 并退出 openvr。
    Q_INVOKABLE void stop();
    /// 纹理模式：0=SetOverlayRaw（默认）、1=D3D11 纹理、2=D3D11 共享句柄；下次 start 生效。
    void setTextureMode(int mode);
    /// 界面音效播放器（与桌面共用同一个）。
    void setSoundPlayer(SoundPlayer *player);
    /// 读写 VR 菜单的尺寸与偏移设置。
    void setAppSettings(AppSettings *settings);

signals:
    void connectingChanged();
    void activeChanged();
    void statusChanged();
    void debugInfoChanged();
    void flipVerticalChanged();

private:
    friend class MenuTests;
    bool finishStart();
    bool m_cancelStart = false;
    int m_trackingState = -1;
    int m_leftReadable = -1;
    int m_reportedVisible = -1;
    int m_rawError = -1;
    void resetInput();
    QThread *m_connecting = nullptr;
    void tick();
    bool frameDue(qint64 elapsedMs) const;
    void pollController(qreal seconds);
    void refreshHandIndex();
    void attachToHand();
    void syncPage();
    void processInput(qreal x, qreal y, qreal ratio, bool trigger, bool leftTrigger);
    void handleHit(int hit);
    void toggleOverlayVisible();
    void playSound(const QString &name);
    void applySettingsAction(const QString &value);
    void saveLayout();
    bool initD3dResources();
    void releaseD3dTexture();
    bool uploadD3dTexture();
    void renderToImage();
    void uploadTexture();
    void drawDebugMarks(QPainter *painter);
    void setStatus(const QString &text);

    MenuModel *m_model = nullptr;
    MenuNavigator *m_navigator = nullptr;
    SoundPlayer *m_soundPlayer = nullptr;
    QPointer<AppSettings> m_appSettings;
    qreal m_overlayWidth = 0.257;
    qreal m_offsetRight = 0.0;
    qreal m_offsetUp = -0.01;
    qreal m_offsetForward = -0.07;
    qreal m_iconScale = 2.17;
    qreal m_fontScale = 1.18;
    RadialMenu *m_menu = nullptr;
    QTimer m_timer;
    QImage m_image;
    QPointF m_cursor;
    bool m_waitForCenter = false;
    bool m_triggerHeld = false;
    bool m_leftTriggerHeld = false;
    bool m_overlayVisible = true;
    qint64 m_lastToggleTriggerMs = 0;
    int m_pendingIndex = -1;
    qreal m_prevStickRatio = 0.0;
    bool m_dirty = true;
    int m_frameCounter = 0;
    int m_pollCounter = 0;
    bool m_active = false;
    bool m_debugInfo = false;
    bool m_flipVertical = false;
    QString m_status;
    quint64 m_handle = 0;
    quint32 m_handIndex = 0xFFFFFFFFu;
    quint32 m_leftHandIndex = 0xFFFFFFFFu;

    void *m_d3dDevice = nullptr;
    void *m_d3dContext = nullptr;
    void *m_d3dTexture = nullptr;
    void *m_d3dStaging = nullptr;
    void *m_d3dSharedHandle = nullptr;
    bool m_useD3d = false;
    int m_textureMode = 1;
    int m_d3dUploadCount = 0;
    int m_uploadCount = 0;
    QElapsedTimer m_frameClock;
    QPointF m_renderedCursor;
    qint64 m_lastTickMs = 0;
    int m_slowFrames = 0;
    qreal m_frameMs = 0.0;
    int m_debugHand = -1;
    qreal m_debugStickX = 0.0;
    qreal m_debugStickY = 0.0;
    qreal m_debugTrigger = 0.0;
    bool m_debugTracked = false;
};
