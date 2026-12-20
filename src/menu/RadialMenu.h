#pragma once

#include <QColor>
#include <QHash>
#include <QSet>
#include <QPixmap>
#include <QQuickPaintedItem>
#include <QSizeF>
#include <QTimer>
#include <QElapsedTimer>
#include <QVariantList>
#include <QVariantMap>

/// 圆盘菜单控件：绘制扇区、处理鼠标交互、维护 puppet 摇杆状态。
class RadialMenu : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(bool quickSelect MEMBER m_quickSelect)
    Q_PROPERTY(bool keyboardMenu READ keyboardMenu WRITE setKeyboardMenu NOTIFY keyboardChanged)
    Q_PROPERTY(bool adjusting READ inPuppet NOTIFY adjustingChanged)
    Q_PROPERTY(qreal iconScale READ iconScale WRITE setIconScale NOTIFY iconScaleChanged)
    Q_PROPERTY(qreal fontScale READ fontScale WRITE setFontScale NOTIFY fontScaleChanged)
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged)
    Q_PROPERTY(qreal diskScale READ diskScale WRITE setDiskScale NOTIFY diskScaleChanged)
    Q_PROPERTY(QString statusText READ statusText WRITE setStatusText NOTIFY statusTextChanged)
    Q_PROPERTY(QColor diskColor READ diskColor WRITE setDiskColor NOTIFY diskColorChanged)
    Q_PROPERTY(QString backgroundImage READ backgroundImage WRITE setBackgroundImage NOTIFY backgroundImageChanged)

public:
    bool vrSurface = false;
    bool keyboardMenu() const { return m_keyboard; }
    void setKeyboardMenu(bool enabled);
    void menuKey(int number, bool down);
    void clearKeyboard();
    enum class BackInput { None, Mouse, Zero, Trigger, Stick };
    void startBack(BackInput source);
    void stopBack(BackInput source, bool activate = false);
    static constexpr int referenceSize = 640;
    explicit RadialMenu(QQuickItem *parent = nullptr);

    void paint(QPainter *painter) override;

    /// 当前页标题（显示在中心圆）。
    QString title() const;
    void setTitle(const QString &title);

    /// 圆盘缩放比例（0.6 ~ 1.0）。
    qreal diskScale() const;
    void setDiskScale(qreal value);

    /// 中心圆显示的运行状态文字。
    QString statusText() const;
    void setStatusText(const QString &value);

    /// 扇区与中心圆的底色。
    QColor diskColor() const;
    void setDiskColor(const QColor &color);

    /// 圆盘内部的背景图片路径，空串表示不显示。
    QString backgroundImage() const;
    void setBackgroundImage(const QString &path);

    /// 设置当前页：自动插入「返回」与（主菜单时的）「设置」两个固定扇区。
    Q_INVOKABLE void setPage(const QVariantList &controls, const QString &title,
                             bool isMain, const QVariantMap &icons);
    /// 菜单项图标缩放倍率（1 为原始大小）。
    qreal iconScale() const;
    void setIconScale(qreal value);
    /// 菜单项文字缩放倍率（1 为原始大小）。
    qreal fontScale() const;
    void setFontScale(qreal value);
    /// VR 侧按光圈位置设置高亮扇区（-1 表示无高亮），效果与桌面 hover 一致。
    void setHoverIndex(int index);
    /// VR 摇杆直选：待选中扇区（-1 表示无），绘制比 hover 更亮以示「松手即选中」。
    void setArmedIndex(int index);
    /// 读取某个 radial 参数的当前值。
    Q_INVOKABLE qreal valueOf(const QString &parameter) const;
    /// 当前页的扇区列表（含自动插入的返回 / 设置）。
    QVariantList pageControls() const;

    /// VR 离屏渲染：按指定尺寸把当前页画到 painter 上（复用桌面同一套绘制）。
    void renderTo(QPainter *painter, const QSize &size);
    /// VR 命中测试：按指定尺寸判断点落在哪个扇区（-2 中心 / -1 外部 / 其余为扇区序号）。
    int hitTestAt(const QPointF &pos, const QSize &size) const;
    static QString axisParameter(const QVariantMap &item);
    void setStateValues(const QHash<QString, double> &values, const QSet<int> &selected,
                        const QVariantMap &puppet, bool owner);
    bool inPuppet() const { return !m_puppetControl.isEmpty(); }
    bool ownsPuppet() const { return m_ownsPuppet; }
    void enterPuppet(const QVariantMap &control);
    void moveStick(qreal x, qreal y);
    Q_INVOKABLE void exitPuppet();
    Q_INVOKABLE void cancelInput();
    void finishWindowDrag();
    void observePointer(const QPointF &pos, Qt::MouseButtons buttons, Qt::MouseButtons previous);
    QPointF puppetCenter(qreal &radius) const;
    void setStickCursor(const QPointF &point) { m_cursorPos = point; m_cursorValid = true; }

signals:
    void visualFrameChanged();
    void keyboardChanged();
    void titleChanged();
    void diskScaleChanged();
    void statusTextChanged();
    void diskColorChanged();
    void iconScaleChanged();
    void fontScaleChanged();
    void backgroundImageChanged();
    void adjustingChanged();
    void buttonPressed(const QVariantMap &item);
    void buttonReleased();
    void activated(const QVariantMap &item);
    void soundRequested(const QString &name);
    void backClicked();
    void rootRequested();
    void settingsClicked();
    void radialChanged(const QVariantMap &item, qreal value);
    void puppetChanged(qreal x, qreal y);
    void puppetEntered(const QVariantMap &item);
    void puppetExited();

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void hoverMoveEvent(QHoverEvent *event) override;
    void hoverLeaveEvent(QHoverEvent *event) override;

private:
    /// 计算圆盘的外半径、内半径与圆心。
    void layout(qreal &outer, qreal &inner, QPointF &center) const;
    /// 当前绘制画布：VR 离屏渲染时用 m_renderSize，否则用 item 尺寸。
    QSizeF canvasSize() const;
    /// 构造某个扇区的环形路径（扇区 0 中心对齐 12 点）。
    QPainterPath sectorPath(int index, int count, qreal outer, qreal inner, QPointF center) const;
    /// 按方向命中扇区：中心返回 -2，圆盘外返回 -1。
    int hitTest(const QPointF &pos) const;
    void updatePuppet(const QPointF &pos);
    void trackPointer(const QPointF &pos);
    void moveAxis(qreal x, qreal y);
    /// 文字超宽时推进滚动相位。
    void tickScroll();
    /// 取控件图标（支持模型自带图标与通用兜底图标）。
    QPixmap iconFor(const QVariantMap &control);
    /// 载入 qrc 里的内置图标（带缓存）。
    QPixmap builtinIcon(const QString &name);
    /// 取控件显示名（保留富文本、子菜单加箭头）。
    static QString displayName(const QVariantMap &control);
    void drawSectors(QPainter *painter);
    void drawLabels(QPainter *painter);
    void drawHub(QPainter *painter);
    void drawPuppet(QPainter *painter);
    /// 在扇区下方铺一层背景图片（按圆形裁剪、等比铺满）。
    void drawBackgroundImage(QPainter *painter);

    QVariantList m_controls;
    QVariantMap m_icons;
    QHash<QString, double> m_values;
    QSet<int> m_selected;
    void stopArrows();
    void stepArrows(double seconds);
    QTimer m_arrowTimer;
    QElapsedTimer m_arrowClock;
    qint64 m_lastArrowMs = 0;
    bool m_arrows[4]{}; // left, up, right, down
    bool m_keyPreview = false;
    QPointF m_pendingAxis;
    bool m_ownsPuppet = false;
    QPointF m_pressPos;
    QPoint m_windowDragOffset;
    bool m_movingWindow = false;
    bool m_dragging = false;
    bool m_buttonDown = false;
    bool m_latched = false;
    int m_puppetIndex = -1;
    bool m_stickEngaged = false;
    bool m_overflow = false;
    QHash<QString, QPixmap> m_iconCache;
    QHash<QString, QPixmap> m_scaledIcons;
    QString m_title;
    friend class MenuTests;
    int m_hover = -1;
    double minimumFor(const QVariantMap &control) const;
    int shortcut(int index) const;
    bool m_keyboard = false, m_quickSelect = false;
    int m_keyButton = -1;
    BackInput m_backInput = BackInput::None;
    QTimer m_backTimer;
    int m_armed = -1;
    qreal m_iconScale = 1.0;
    qreal m_fontScale = 1.0;
    int m_pressed = -1;
    QPointF m_cursorPos;
    bool m_cursorValid = false;
    QVariantMap m_puppetControl;
    qreal m_puppetX = 0.0;
    qreal m_puppetY = 0.5;
    qreal m_scrollPhase = 0.0;
    qreal m_diskScale = 1.0;
    QColor m_diskColor = QColor(20, 20, 22);
    QString m_backgroundImage;
    QPixmap m_backgroundCache;
    QString m_backgroundCachePath;
    QString m_statusText;
    QTimer m_scrollTimer;
    mutable QSizeF m_renderSize;
};
