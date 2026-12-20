#pragma once

#include "storage/MenuLibrary.h"
#include <QObject>
#include <QUrl>
#include <QWindow>
#include <QSettings>
#include <QTimer>
#include <QVariantMap>

/// 应用设置：主题、圆盘缩放、OSC 目标地址，全部落到 QSettings。
class AppSettings : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool passMouse READ passMouse WRITE setPassMouse NOTIFY passMouseChanged)
    Q_PROPERTY(bool followStart READ followStart WRITE setFollowStart NOTIFY followStartChanged)
    Q_PROPERTY(QString followError MEMBER m_followError NOTIFY followStartChanged)
    QString m_followError;
    Q_PROPERTY(bool hotkeyVrchatOnly READ hotkeyVrchatOnly WRITE setHotkeyVrchatOnly NOTIFY hotkeyVrchatOnlyChanged)
    Q_PROPERTY(bool saveFailed READ saveFailed NOTIFY saveFailedChanged)
    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY themeChanged)
    Q_PROPERTY(bool keyboardVrchatOnly READ keyboardVrchatOnly WRITE setKeyboardVrchatOnly NOTIFY keyboardRestrictionChanged)
    Q_PROPERTY(bool keyboardActive READ keyboardActive NOTIFY keyboardActiveChanged)
    bool m_chatRunning = false;
    Q_PROPERTY(bool quickSelect READ quickSelect WRITE setQuickSelect NOTIFY desktopChanged)
    Q_PROPERTY(bool keyboardMenu READ keyboardMenu WRITE setKeyboardMenu NOTIFY desktopChanged)
    Q_PROPERTY(qreal desktopFont READ desktopFont WRITE setDesktopFont NOTIFY desktopChanged)
    Q_PROPERTY(qreal desktopIcon READ desktopIcon WRITE setDesktopIcon NOTIFY desktopChanged)
    Q_PROPERTY(qreal diskScale READ diskScale WRITE setDiskScale NOTIFY diskScaleChanged)
    Q_PROPERTY(QString oscTarget READ oscTarget WRITE setOscTarget NOTIFY oscTargetChanged)
    Q_PROPERTY(qreal clickVolume READ clickVolume WRITE setClickVolume NOTIFY clickVolumeChanged)
    Q_PROPERTY(qreal diskOpacity READ diskOpacity WRITE setDiskOpacity NOTIFY diskOpacityChanged)
    Q_PROPERTY(QString diskColor READ diskColor WRITE setDiskColor NOTIFY diskColorChanged)
    Q_PROPERTY(QString diskBackground READ diskBackground WRITE setDiskBackground NOTIFY diskBackgroundChanged)
    Q_PROPERTY(bool vrDebug READ vrDebug WRITE setVrDebug NOTIFY vrDebugChanged)
    Q_PROPERTY(bool vrFlipVertical READ vrFlipVertical WRITE setVrFlipVertical NOTIFY vrFlipVerticalChanged)
    Q_PROPERTY(int vrTextureMode READ vrTextureMode WRITE setVrTextureMode NOTIFY vrTextureModeChanged)
    Q_PROPERTY(bool vrAutoStart READ vrAutoStart WRITE setVrAutoStart NOTIFY vrAutoStartChanged)
    Q_PROPERTY(qreal vrOverlayWidth READ vrOverlayWidth WRITE setVrOverlayWidth NOTIFY vrOverlayWidthChanged)
    Q_PROPERTY(qreal vrOffsetRight READ vrOffsetRight WRITE setVrOffsetRight NOTIFY vrOffsetRightChanged)
    Q_PROPERTY(qreal vrOffsetUp READ vrOffsetUp WRITE setVrOffsetUp NOTIFY vrOffsetUpChanged)
    Q_PROPERTY(qreal vrOffsetForward READ vrOffsetForward WRITE setVrOffsetForward NOTIFY vrOffsetForwardChanged)
    Q_PROPERTY(qreal vrIconScale READ vrIconScale WRITE setVrIconScale NOTIFY vrIconScaleChanged)
    Q_PROPERTY(qreal vrFontScale READ vrFontScale WRITE setVrFontScale NOTIFY vrFontScaleChanged)

    Q_PROPERTY(QVariantList apps READ apps NOTIFY appsChanged)
public:
    QVariantMap memory(const QString &avatar, int slot) const;
    bool saveMemory(const QString &avatar, int slot, const QVariantMap &data);
    QVariantList apps() const;
    Q_INVOKABLE bool chooseApp(int index, const QUrl &file);
    Q_INVOKABLE void removeApp(int index);
    Q_INVOKABLE bool launchApp(int index) const;
    explicit AppSettings(const QString &file = {}, QObject *parent = nullptr);
    Q_INVOKABLE void trackWindow(QWindow *window, QWindow *anchor);
    bool passMouse() const { return m_values.value("passMouse", true).toBool(); }
    bool followStart() const;
    bool wantsFollowStart() const { return m_values.value("followStartEnabled", true).toBool(); }
    void setFollowStart(bool enabled);
    bool hotkeyVrchatOnly() const { return m_values.value("hotkeyVrchatOnly", false).toBool(); }
    void setPassMouse(bool value);
    void setHotkeyVrchatOnly(bool value);
    bool saveFailed() const { return m_saveFailed; }

    /// 主题：dark / light / system。
    QString theme() const;
    void setTheme(const QString &value);

    /// 圆盘缩放比例（0.6 ~ 1.0）。
    Q_INVOKABLE void resetDesktopSize() {
        setDiskScale(.6);
        setDesktopFont(1.);
        setDesktopIcon(1.35);
    }
    bool quickSelect() const { return m_values.value("quickSelect", false).toBool(); }
    void setQuickSelect(bool v) { store("quickSelect", v); emit desktopChanged(); }
    bool keyboardMenu() const { return m_values.value("keyboardMenu", true).toBool(); }
    bool keyboardVrchatOnly() const { return m_values.value("keyboardVrchatOnly", false).toBool(); }
    bool keyboardActive() const { return keyboardMenu() && (!keyboardVrchatOnly() || m_chatRunning); }
    void setChatRunning(bool running) {
        if (m_chatRunning == running) return;
        m_chatRunning = running;
        emit keyboardActiveChanged();
    }
    void setKeyboardVrchatOnly(bool v) {
        store("keyboardVrchatOnly", v);
        emit keyboardRestrictionChanged();
        emit keyboardActiveChanged();
    }
    void setKeyboardMenu(bool v) {
        store("keyboardMenu", v);
        emit desktopChanged();
        emit keyboardActiveChanged();
    }
    qreal desktopFont() const { return m_values.value("desktopFont", 1.).toReal(); }
    qreal desktopIcon() const { return m_values.value("desktopIcon", 1.35).toReal(); }
    void setDesktopFont(qreal v) { store("desktopFont", v); emit desktopChanged(); }
    void setDesktopIcon(qreal v) { store("desktopIcon", v); emit desktopChanged(); }
    qreal vrDiskScale() const { return m_values.value("vrDiskScale", 1.).toReal(); }
    void setVrDiskScale(qreal v)
    {
        v = qBound(.6, v, 1.);
        if (m_values.contains("vrDiskScale") && qFuzzyCompare(vrDiskScale(), v)) return;
        store("vrDiskScale", v);
        emit vrDiskScaleChanged();
    }
    qreal diskScale() const;
    void setDiskScale(qreal value);

    /// OSC 目标地址（ip:port）。
    QString oscTarget() const;
    void setOscTarget(const QString &value);

    /// 界面音效音量（0 ~ 1），0 表示静音。
    qreal clickVolume() const;
    void setClickVolume(qreal value);

    /// 圆盘菜单不透明度（0.3 ~ 1.0），低于 0.3 会看不清文字。
    qreal diskOpacity() const;
    void setDiskOpacity(qreal value);

    /// 扇区与中心圆的底色（#RRGGBB）。
    QString diskColor() const;
    void setDiskColor(const QString &value);

    /// 圆盘内部背景图片的绝对路径，空串表示不显示。
    QString diskBackground() const;
    void setDiskBackground(const QString &value);

    /// VR 画面是否叠加调试标记（手柄数据 + 四角方向标记）。
    bool vrDebug() const;
    void setVrDebug(bool value);

    /// VR 画面是否上下翻转。
    bool vrFlipVertical() const;
    int vrTextureMode() const;
    bool vrAutoStart() const;
    qreal vrOverlayWidth() const;
    qreal vrOffsetRight() const;
    qreal vrOffsetUp() const;
    qreal vrOffsetForward() const;
    qreal vrIconScale() const;
    qreal vrFontScale() const;
    void setVrFlipVertical(bool value);
    void setVrTextureMode(int value);
    void setVrAutoStart(bool value);
    void setVrOverlayWidth(qreal value);
    void setVrOffsetRight(qreal value);
    void setVrOffsetUp(qreal value);
    void setVrOffsetForward(qreal value);
    void setVrIconScale(qreal value);
    void setVrFontScale(qreal value);

signals:
    void passMouseChanged();
    void keyboardRestrictionChanged();
    void keyboardActiveChanged();
    void followStartChanged();
    void hotkeyVrchatOnlyChanged();
    void appsChanged();
    void saveFailedChanged();
    void themeChanged();
    void desktopChanged();
    void vrDiskScaleChanged();
    void diskScaleChanged();
    void oscTargetChanged();
    void clickVolumeChanged();
    void diskOpacityChanged();
    void diskColorChanged();
    void diskBackgroundChanged();
    void vrDebugChanged();
    void vrFlipVerticalChanged();
    void vrTextureModeChanged();
    void vrAutoStartChanged();
    void vrOverlayWidthChanged();
    void vrOffsetRightChanged();
    void vrOffsetUpChanged();
    void vrOffsetForwardChanged();
    void vrIconScaleChanged();
    void vrFontScaleChanged();

private:
    friend class WindowPlacement;
    mutable QVariantList m_apps;
    mutable bool m_appsLoaded = false;
    void saveApps();
    void store(const QString &key, const QVariant &value);
    void flush();
    QVariantMap m_values;
    QSettings m_disk;
    MenuLibrary m_library;
    bool m_libraryReady = false;
    QTimer m_saveTimer;
    bool m_saveFailed = false;
};
