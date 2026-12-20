#include "VrOverlay.h"

#include "menu/MenuModel.h"
#include "menu/MenuNavigator.h"
#include "menu/RadialMenu.h"
#include "app/AppSettings.h"
#include "audio/SoundPlayer.h"
#include "vr/OpenVrApi.h"

#include <QDateTime>
#include <QThread>
#include <memory>
#include <QDebug>
#include <QElapsedTimer>
#include <QFont>
#include <QPainter>
#include <QVariantMap>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "platform/RunningProcess.h"

#include <d3d11.h>

#include <cmath>

#include <QtMath>

#include "openvr.h"

namespace {

constexpr int kCanvasSize = RadialMenu::referenceSize;
constexpr int kFrameIntervalMs = 16;
constexpr qint64 kMinFrameIntervalMs = (1000 + 72 - 1) / 72;
constexpr qint64 kIdleRefreshMs = 250;
constexpr qint64 kMinPollDelayMs = 8;
constexpr qint64 kMaxFrameIntervalMs = 33;
constexpr qint64 kRawMinGapMs = 33;
constexpr qreal kSlowFrameWarnMs = 200.0;
constexpr int kHandRefreshTicks = 60;
constexpr qreal kScaleStep = 1.15;
constexpr qreal kMoveStep = 0.01;
constexpr qreal kMinOverlayWidth = 0.12;
constexpr qreal kMaxOverlayWidth = 0.80;

constexpr float kOffsetRight = 0.0f;
constexpr float kOffsetUp = 0.060f;
constexpr float kOffsetForward = -0.020f;
constexpr qreal kTiltDegrees = -90.0;

constexpr qreal kStickDeadZone = 0.15;
constexpr qreal kCursorSmoothTau = 0.035;
constexpr qreal kCursorOffsetRatio = 0.75;
constexpr qreal kArmedStickRatio = 0.5;
constexpr qreal kCommitStickRatio = 0.25;
constexpr qreal kTriggerThreshold = 0.55;
constexpr qint64 kToggleDoubleClickMs = 400;

constexpr quint32 kInvalidDevice = 0xFFFFFFFFu;

} // namespace

VrOverlay::VrOverlay(MenuModel *model, MenuNavigator *navigator, QObject *parent)
    : QObject(parent)
    , m_model(model)
    , m_navigator(navigator)
{
    m_menu = new RadialMenu(nullptr);
    m_menu->vrSurface = true;
    connect(navigator, &MenuNavigator::vrLayoutRequested, this, &VrOverlay::applySettingsAction);
    navigator->attachMenu(m_menu);
    connect(m_menu, &RadialMenu::rootRequested, this, [this] {
        m_pendingIndex = -1;
        m_waitForCenter = true;
    });
    m_image = QImage(kCanvasSize, kCanvasSize, QImage::Format_RGBA8888);
    m_cursor = QPointF(kCanvasSize / 2.0, kCanvasSize / 2.0);

    connect(m_navigator, &MenuNavigator::pageChanged, this, &VrOverlay::syncPage);
    connect(m_navigator, &MenuNavigator::statusChanged, this, [this]() {
        m_menu->setStatusText(m_navigator->statusText());
        m_dirty = true;
    });
    connect(m_navigator, &MenuNavigator::stateChanged, this, [this]() {
        const bool adjusting = m_menu->inPuppet();
        m_navigator->applyState(m_menu);
        if (adjusting != m_menu->inPuppet()) {
            m_pendingIndex = -1;
            m_waitForCenter = m_prevStickRatio > kCommitStickRatio;
        }
        m_dirty = true;
    });

    connect(m_menu, &RadialMenu::visualFrameChanged, this, [this] { m_dirty = true; });
    m_timer.setTimerType(Qt::PreciseTimer);
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &VrOverlay::tick);
}

VrOverlay::~VrOverlay()
{
    stop();
    delete m_menu;
    m_menu = nullptr;
}

bool VrOverlay::active() const
{
    return m_active;
}

QString VrOverlay::status() const
{
    return m_status;
}

bool VrOverlay::debugInfo() const
{
    return m_debugInfo;
}

void VrOverlay::setDebugInfo(bool value)
{
    if (m_debugInfo == value) {
        return;
    }
    m_debugInfo = value;
    m_dirty = true;
    emit debugInfoChanged();
}

bool VrOverlay::flipVertical() const
{
    return m_flipVertical;
}

void VrOverlay::setFlipVertical(bool value)
{
    if (m_flipVertical == value) {
        return;
    }
    m_flipVertical = value;
    m_dirty = true;
    emit flipVerticalChanged();
}

void VrOverlay::setStatus(const QString &text)
{
    if (m_status == text) {
        return;
    }
    m_status = text;
    qInfo().noquote() << "[VR]" << text;
    emit statusChanged();
}

bool VrOverlay::start()
{
    if (m_active || m_connecting) {
        return true;
    }
    if (!runningInSession(L"vrserver.exe")) {
        setStatus(QStringLiteral("未检测到 SteamVR，请先自行启动 SteamVR，再点连接 VR"));
        return false;
    }
    if (m_appSettings) setTextureMode(m_appSettings->vrTextureMode());
    if (!OpenVrApi::ensureLoaded()) {
        setStatus(QStringLiteral("找不到 openvr_api.dll（请把 SteamVR 的 openvr_api.dll 放到程序目录）"));
        return false;
    }
    setStatus(QStringLiteral("正在初始化 openvr：%1").arg(OpenVrApi::dllPath()));

    // VR_Init can wait indefinitely for SteamVR_Namespace. Never wait on the UI thread.
    auto failure = std::make_shared<QString>();
    auto *worker = QThread::create([failure] {
        vr::EVRInitError error = vr::VRInitError_None;
        if (!vr::VR_Init(&error, vr::VRApplication_Background))
            *failure = QString::fromUtf8(vr::VR_GetVRInitErrorAsSymbol(error));
    });
    m_cancelStart = false;
    m_connecting = worker;
    emit connectingChanged();
    connect(worker, &QThread::finished, this, [this, failure] {
        m_connecting = nullptr;
        if (m_cancelStart) {
            if (failure->isEmpty()) vr::VR_Shutdown();
            setStatus(QStringLiteral("VR 连接已取消"));
        } else if (!failure->isEmpty())
            setStatus(QStringLiteral("OpenVR 初始化失败：%1").arg(*failure));
        else
            finishStart();
        emit connectingChanged();
    });
    connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    QTimer::singleShot(5000, worker, [this, guard = QPointer<VrOverlay>(this)] {
        if (guard && m_connecting && !m_cancelStart)
            setStatus(QStringLiteral("等待 SteamVR 响应超过 5 秒，仍在后台连接。请检查 SteamVR 和串流连接。"));
    });
    worker->start();
    return true;
}

bool VrOverlay::finishStart()
{
    vr::IVROverlay *overlay = vr::VROverlay();
    if (overlay == nullptr) {
        vr::VR_Shutdown();
        setStatus(QStringLiteral("拿不到 IVROverlay 接口"));
        return false;
    }

    vr::VROverlayHandle_t handle = vr::k_ulOverlayHandleInvalid;
    const vr::EVROverlayError overlayError =
        overlay->CreateOverlay("vrchattool.radialmenu", "VRC-MenuTool", &handle);
    if (overlayError != vr::VROverlayError_None) {
        vr::VR_Shutdown();
        setStatus(QStringLiteral("创建 overlay 失败：%1").arg(static_cast<int>(overlayError)));
        return false;
    }

    m_handle = handle;
    m_useD3d = m_textureMode != 0 && initD3dResources();
    qInfo().noquote() << "[VR] 纹理模式："
                      << (m_useD3d ? (m_textureMode == 2 ? "D3D11 共享句柄" : "D3D11 纹理")
                                   : "SetOverlayRaw");
    overlay->SetOverlayAlpha(handle, static_cast<float>(m_menu->opacity()));

    m_trackingState = m_leftReadable = m_reportedVisible = m_rawError = -1;
    m_active = true;
    refreshHandIndex();
    attachToHand();

    m_overlayVisible = false;
    syncPage();
    renderToImage();
    uploadTexture();
    m_dirty = false;

    m_frameClock.start();
    m_lastTickMs = 0;
    m_frameMs = 0;
    m_timer.start(kFrameIntervalMs);
    emit activeChanged();
    setStatus(m_handIndex == kInvalidDevice || m_leftHandIndex == kInvalidDevice
                  ? QStringLiteral("VR 已启动，等待左右手柄连接")
                  : QStringLiteral("VR 已启动（菜单隐藏，左扳机按住 + 右扳机双击唤出）"));
    return true;
}

void VrOverlay::resetInput()
{
    m_menu->stopBack(RadialMenu::BackInput::Trigger);
    m_menu->stopBack(RadialMenu::BackInput::Stick);
    m_triggerHeld = m_leftTriggerHeld = false;
    m_lastToggleTriggerMs = 0;
    m_prevStickRatio = 0;
    m_pendingIndex = -1;
    m_menu->setArmedIndex(-1);
    m_navigator->releaseButton(m_menu);
    m_menu->exitPuppet();
}

void VrOverlay::stop()
{
    if (m_connecting) {
        m_cancelStart = true;
        setStatus(QStringLiteral("已取消启动，等待后台 OpenVR 调用返回"));
        return;
    }
    if (!m_active) {
        return;
    }
    resetInput();
    m_timer.stop();
    if (vr::IVROverlay *overlay = vr::VROverlay()) {
        if (m_handle != vr::k_ulOverlayHandleInvalid) {
            overlay->DestroyOverlay(m_handle);
        }
    }
    m_handle = 0;
    m_handIndex = m_leftHandIndex = kInvalidDevice;
    m_overlayVisible = false;
    releaseD3dTexture();
    vr::VR_Shutdown();
    m_active = false;
    emit activeChanged();
    setStatus(QStringLiteral("VR 已停止"));
}

void VrOverlay::refreshHandIndex()
{
    vr::IVRSystem *system = vr::VRSystem();
    if (system == nullptr) {
        return;
    }
    const auto oldLeft = m_leftHandIndex;
    m_leftHandIndex =
        system->GetTrackedDeviceIndexForControllerRole(vr::TrackedControllerRole_LeftHand);
    quint32 index =
        system->GetTrackedDeviceIndexForControllerRole(vr::TrackedControllerRole_RightHand);
    if (index != m_handIndex || oldLeft != m_leftHandIndex) {
        resetInput();
        m_trackingState = m_leftReadable = -1;
        if (index != m_handIndex && m_overlayVisible)
            toggleOverlayVisible();
        qInfo() << "[VR] left/right" << m_leftHandIndex << index;
        m_handIndex = index;
        attachToHand();
        setStatus(index == kInvalidDevice
                      ? QStringLiteral("等待右手柄连接")
                      : m_leftHandIndex == kInvalidDevice ? QStringLiteral("等待左手柄连接")
                      : QStringLiteral("双手柄已连接，按住左扳机并双击右扳机"));
    }
}

void VrOverlay::syncPage()
{
    m_menu->setPage(m_navigator->controls(), m_navigator->title(), m_navigator->isMainPage(),
                    m_model->icons());
    m_navigator->applyState(m_menu);
    m_menu->setStatusText(m_navigator->statusText());
    m_cursor = QPointF(m_image.width() / 2.0, m_image.height() / 2.0);
    m_pendingIndex = -1;
    m_prevStickRatio = 0.0;
    m_menu->setArmedIndex(-1);
    m_dirty = true;
    if (m_active) {
        qInfo().noquote() << "[VR] 同步页面：" << m_navigator->title() << "控件"
                          << m_navigator->controls().size() << "深度" << m_navigator->depth();
    }
}

bool VrOverlay::frameDue(qint64 elapsedMs) const
{
    if (!m_overlayVisible || elapsedMs < (m_useD3d ? kMinFrameIntervalMs : kRawMinGapMs))
        return false;
    // Compare against the last painted position so small movements accumulate.
    return m_dirty || m_debugInfo || elapsedMs >= kIdleRefreshMs
           || (m_cursor - m_renderedCursor).manhattanLength() >= 0.25;
}

void VrOverlay::tick()
{
    if (!m_active) {
        return;
    }
    if (vr::VRSystem() == nullptr || vr::VROverlay() == nullptr) {
        setStatus(QStringLiteral("SteamVR 已断开"));
        m_timer.stop();
        stop();
        return;
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qreal seconds =
        m_lastTickMs > 0 ? (now - m_lastTickMs) / 1000.0 : kFrameIntervalMs / 1000.0;
    m_lastTickMs = now;

    ++m_frameCounter;
    pollController(seconds);
    if (m_reportedVisible < 0 || m_frameCounter % 30 == 0) {
        const bool visible = vr::VROverlay()->IsOverlayVisible(m_handle);
        if (m_reportedVisible != int(visible)) {
            m_reportedVisible = visible;
            qInfo() << "[VR] requestedVisible" << m_overlayVisible
                    << "IsOverlayVisible" << visible << "trackingState" << m_trackingState;
        }
    }

    const bool paint = frameDue(m_frameClock.elapsed());
    if (paint) {
        const int hover = m_menu->hitTestAt(m_cursor, m_image.size());
        m_menu->setHoverIndex(!m_menu->inPuppet() && hover >= 0 ? hover : -1);
        QElapsedTimer frameTimer;
        frameTimer.start();
        m_dirty = false;
        renderToImage();
        m_frameClock.restart();
        uploadTexture();
        m_frameMs = frameTimer.nsecsElapsed() / 1000000.0;
        ++m_uploadCount;

        if (m_frameMs > kSlowFrameWarnMs) {
            if (++m_slowFrames == 5) {
                qWarning().noquote() << "[VR] 单帧耗时持续偏高：" << m_frameMs
                                     << "ms，已压到帧率下限";
            }
        } else {
            m_slowFrames = 0;
        }
    }

    // Keep polling even when hidden. Do not inherit a slow frame's delay while idle.
    const qint64 next = paint
        ? qBound(kMinPollDelayMs, qMax(kMinFrameIntervalMs - m_frameClock.elapsed(),
                                      static_cast<qint64>(m_frameMs * 1.5) + 2), kMaxFrameIntervalMs)
        : kMinFrameIntervalMs;
    m_timer.start(static_cast<int>(next));
}

void VrOverlay::pollController(qreal seconds)
{
    vr::IVRSystem *system = vr::VRSystem();
    if (system == nullptr) {
        return;
    }
    if (++m_pollCounter % kHandRefreshTicks == 0) {
        refreshHandIndex();
    }
    if (m_handIndex == kInvalidDevice) {
        return;
    }

    vr::VRControllerState_t state{};
    vr::TrackedDevicePose_t pose{};
    const bool readable = system->GetControllerStateWithPose(vr::TrackingUniverseStanding, m_handIndex, &state,
                                            sizeof(state), &pose);
    const int tracking = !readable ? 0 : !pose.bDeviceIsConnected ? 1 : !pose.bPoseIsValid ? 2 : 3;
    if (tracking != m_trackingState) {
        qInfo() << "[VR] right readable/connected/pose" << readable
                << pose.bDeviceIsConnected << pose.bPoseIsValid;
        m_trackingState = tracking;
        if (tracking != 3) {
            resetInput();
            if (tracking == 1 && m_overlayVisible) toggleOverlayVisible();
            setStatus(QStringLiteral("等待右手柄状态和跟踪恢复"));
        } else {
            attachToHand();
            setStatus(m_overlayVisible ? QStringLiteral("右手跟踪正常，菜单已请求显示")
                                       : QStringLiteral("右手跟踪正常，按住左扳机并双击右扳机"));
        }
    }
    if (tracking != 3) {
        return;
    }

    m_debugHand = static_cast<int>(m_handIndex);
    m_debugTracked = pose.bPoseIsValid;

    const qreal axisX = state.rAxis[0].x;
    const qreal axisY = state.rAxis[0].y;
    const qreal triggerValue = state.rAxis[1].x;
    m_debugStickX = axisX;
    m_debugStickY = axisY;
    m_debugTrigger = triggerValue;

    const bool stickActive =
        std::abs(axisX) > kStickDeadZone || std::abs(axisY) > kStickDeadZone;
    const qreal stickRatio =
        stickActive ? std::min<qreal>(1.0, std::hypot(axisX, axisY)) : 0.0;
    const qreal offsetX = stickActive ? axisX : 0.0;
    const qreal offsetY = stickActive ? axisY : 0.0;
    const qreal half = m_image.width() / 2.0;
    const QPointF center(half, m_image.height() / 2.0);
    const qreal radius = half * kCursorOffsetRatio * m_menu->diskScale();
    const QPointF target(center.x() + offsetX * radius, center.y() - offsetY * radius);
    const qreal blend = 1.0 - std::exp(-seconds / kCursorSmoothTau);
    m_cursor += (target - m_cursor) * blend;
    m_cursor.setX(qBound(0.0, m_cursor.x(), qreal(m_image.width())));
    m_cursor.setY(qBound(0.0, m_cursor.y(), qreal(m_image.height())));

    const auto pressed = [](const vr::VRControllerState_t &input, bool held) {
        return (input.ulButtonPressed & vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger))
               || input.rAxis[1].x > (held ? 0.35 : kTriggerThreshold);
    };
    bool leftTrigger = false;
    if (m_leftHandIndex != kInvalidDevice) {
        vr::VRControllerState_t leftState{};
        const bool ok = system->GetControllerState(m_leftHandIndex, &leftState, sizeof(leftState));
        if (m_leftReadable != int(ok)) {
            m_leftReadable = ok;
            qInfo() << "[VR] left readable" << ok;
        }
        if (ok) {
            leftTrigger = pressed(leftState, m_leftTriggerHeld);
        }
    }
    if (leftTrigger != m_leftTriggerHeld)
        qInfo() << "[VR] left trigger" << leftTrigger;
    m_leftTriggerHeld = leftTrigger;

    processInput(axisX, axisY, stickRatio, pressed(state, m_triggerHeld), leftTrigger);
}

void VrOverlay::processInput(qreal x, qreal y, qreal ratio, bool trigger, bool leftTrigger)
{
    if (!trigger && m_triggerHeld) {
        m_menu->stopBack(RadialMenu::BackInput::Trigger, !leftTrigger && m_overlayVisible);
        m_navigator->releaseButton(m_menu);
    }
    const bool clicked = trigger && !m_triggerHeld;
    m_triggerHeld = trigger;
    const bool centered = ratio <= kCommitStickRatio;
    const bool released = m_prevStickRatio > kCommitStickRatio && centered;
    m_prevStickRatio = ratio;

    const auto aimedSector = [&]() {
        const QPointF center(m_image.width() / 2., m_image.height() / 2.);
        const QPointF aim = center + QPointF(x, -y) * (center.x() * kCursorOffsetRatio * m_menu->diskScale());
        return qMax(-1, m_menu->hitTestAt(aim, m_image.size()));
    };
    if (leftTrigger) {
        if (clicked) {
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            qInfo() << "[VR] right trigger interval ms" << (m_lastToggleTriggerMs ? now - m_lastToggleTriggerMs : -1);
            if (now - m_lastToggleTriggerMs <= kToggleDoubleClickMs) {
                m_lastToggleTriggerMs = 0;
                toggleOverlayVisible();
            } else {
                m_lastToggleTriggerMs = now;
            }
        }
        m_waitForCenter = !centered;
        m_pendingIndex = -1;
    } else if (m_overlayVisible && m_waitForCenter && clicked
               && !m_menu->inPuppet() && ratio > kArmedStickRatio) {
        const auto hit = aimedSector();
        if (m_menu->pageControls().value(hit).toMap().value("type") == "button") handleHit(hit);
    } else if (!m_overlayVisible || m_waitForCenter) {
        m_waitForCenter = !centered;
        m_pendingIndex = -1;
    } else if (m_menu->inPuppet()) {
        m_pendingIndex = -1;
        if (clicked) {
            m_navigator->goBack();
            m_waitForCenter = !centered;
        } else {
            m_menu->moveStick(x, y);
        }
    } else if (m_triggerHeld && !clicked) {
        m_pendingIndex = -1;
    } else if (clicked || (released && m_pendingIndex >= 0)) {
        // A trigger press consumes the stick selection, including the subsequent return.
        const int hit = clicked && ratio > kArmedStickRatio ? aimedSector()
                        : m_pendingIndex >= 0 ? m_pendingIndex
                                              : m_menu->hitTestAt(m_cursor, m_image.size());
        m_pendingIndex = -1;
        m_waitForCenter = !centered;
        handleHit(hit);
    } else if (ratio > kArmedStickRatio) {
        m_pendingIndex = aimedSector();
    }
    if (m_pendingIndex == 0 && m_menu->pageControls().value(0).toMap().value("action") == "back")
        m_menu->startBack(RadialMenu::BackInput::Stick);
    else
        m_menu->stopBack(RadialMenu::BackInput::Stick);
    m_menu->setArmedIndex(m_pendingIndex);
}

void VrOverlay::handleHit(int hit)
{

    if (hit == -2) {
        m_navigator->goBack();
        return;
    }
    const QVariantList controls = m_menu->pageControls();
    if (hit < 0 || hit >= controls.size()) {
        return;
    }
    const QVariantMap control = controls.at(hit).toMap();
    const QString action = control.value(QStringLiteral("action")).toString();
    if (action == QLatin1String("back")) {
        if (m_triggerHeld) m_menu->startBack(RadialMenu::BackInput::Trigger);
        else m_navigator->goBack();
        return;
    }
    if (action == QLatin1String("settings")) {
        m_navigator->openSettings();
        return;
    }
    const auto type = control.value("type").toString();
    if (type == "radial" || type == "twoaxis" || type == "fouraxis") {
        m_menu->enterPuppet(control);
        return;
    }
    if (type == "button") {
        if (m_triggerHeld) m_navigator->pressButton(m_menu, control);
        return;
    }
    m_navigator->activateFrom(control, true);
}

/// 把手柄挂载成固定相对变换（随手柄一起转），让面板正面（+Z）朝手柄上方。
void VrOverlay::attachToHand()
{
    vr::IVROverlay *overlay = vr::VROverlay();
    if (overlay == nullptr || m_handle == vr::k_ulOverlayHandleInvalid
        || m_handIndex == kInvalidDevice) {
        return;
    }

    const qreal tilt = qDegreesToRadians(kTiltDegrees);
    const float cosTilt = static_cast<float>(std::cos(tilt));
    const float sinTilt = static_cast<float>(std::sin(tilt));

    vr::HmdMatrix34_t transform{};
    transform.m[0][0] = 1.0f;
    transform.m[1][1] = cosTilt;
    transform.m[1][2] = -sinTilt;
    transform.m[2][1] = sinTilt;
    transform.m[2][2] = cosTilt;
    transform.m[0][3] = static_cast<float>(m_offsetRight);
    transform.m[1][3] = static_cast<float>(m_offsetUp);
    transform.m[2][3] = static_cast<float>(m_offsetForward);

    const auto widthError = overlay->SetOverlayWidthInMeters(m_handle, static_cast<float>(m_overlayWidth));
    const auto poseError = overlay->SetOverlayTransformTrackedDeviceRelative(m_handle, m_handIndex, &transform);
    if (widthError || poseError)
        qWarning() << "[VR] width/transform errors" << int(widthError) << int(poseError);
}

void VrOverlay::renderToImage()
{
    m_image.fill(Qt::transparent);
    QPainter painter(&m_image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    m_renderedCursor = m_cursor;
    m_menu->setStickCursor(m_cursor);
    m_menu->renderTo(&painter, m_image.size());

    if (m_debugInfo) {
        drawDebugMarks(&painter);
    }
    painter.end();

    if (m_flipVertical) {
        m_image = m_image.mirrored(false, true);
    }
}

void VrOverlay::drawDebugMarks(QPainter *painter)
{
    QFont cornerFont;
    cornerFont.setPointSize(15);
    cornerFont.setBold(true);
    painter->setFont(cornerFont);
    painter->setPen(QColor(255, 214, 60));
    painter->drawText(QRectF(10, 4, 120, 26), Qt::AlignLeft | Qt::AlignVCenter,
                      QStringLiteral("TL"));
    painter->drawText(QRectF(kCanvasSize - 130, 4, 120, 26), Qt::AlignRight | Qt::AlignVCenter,
                      QStringLiteral("TR"));
    painter->drawText(QRectF(10, kCanvasSize - 30, 120, 26), Qt::AlignLeft | Qt::AlignVCenter,
                      QStringLiteral("BL"));
    painter->drawText(QRectF(kCanvasSize - 130, kCanvasSize - 30, 120, 26),
                      Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("BR"));

    QFont infoFont;
    infoFont.setPointSize(11);
    painter->setFont(infoFont);
    painter->setPen(QColor(255, 232, 130));
    const QString info =
        QStringLiteral("手柄 %1 %2\n摇杆 %3 , %4\n扳机 %5 左扳机 %12\n光标 %6 , %7\n帧 %8 上传 %9 耗时 %10ms\n纹理 %11 %13")
            .arg(m_debugHand)
            .arg(m_debugTracked ? QStringLiteral("追踪中") : QStringLiteral("未追踪"))
            .arg(m_debugStickX, 0, 'f', 2)
            .arg(m_debugStickY, 0, 'f', 2)
            .arg(m_debugTrigger, 0, 'f', 2)
            .arg(qRound(m_cursor.x()))
            .arg(qRound(m_cursor.y()))
            .arg(m_frameCounter)
            .arg(m_uploadCount)
            .arg(m_frameMs, 0, 'f', 1)
            .arg(m_useD3d ? (m_textureMode == 2 ? QStringLiteral("D3D11 共享句柄")
                                                   : QStringLiteral("D3D11 纹理"))
                             : QStringLiteral("SetOverlayRaw"))
            .arg(m_leftTriggerHeld ? QStringLiteral("按住") : QStringLiteral("松开"))
            .arg(m_overlayVisible ? QStringLiteral("显示中") : QStringLiteral("已隐藏"));
    painter->drawText(QRectF(10, 34, 500, 130), Qt::AlignLeft | Qt::AlignTop, info);
}

/// 设置纹理模式：0=SetOverlayRaw（默认，最稳）、1=D3D11 纹理、2=D3D11 共享句柄（下次 start 生效）。
void VrOverlay::setTextureMode(int mode)
{
    m_textureMode = mode;
}

/// 与桌面共用同一个音效播放器，VR 里点击也能出声。
void VrOverlay::setSoundPlayer(SoundPlayer *player)
{
    m_soundPlayer = player;
}

void VrOverlay::playSound(const QString &name)
{
    if (m_soundPlayer != nullptr) {
        m_soundPlayer->play(name);
    }
}

/// 接管 VR 菜单的尺寸与偏移设置，并在启动时读回上次的值。
void VrOverlay::setAppSettings(AppSettings *settings)
{
    if (m_appSettings) disconnect(m_appSettings, nullptr, this, nullptr);
    m_appSettings = settings;
    if (settings == nullptr) {
        return;
    }
    auto syncOpacity = [this, settings] {
        // renderTo 直接使用 QPainter，单独设置合成后的整张贴图透明度。
        m_menu->setOpacity(settings->diskOpacity());
        if (m_active && m_handle != vr::k_ulOverlayHandleInvalid) {
            if (auto *overlay = vr::VROverlay())
                overlay->SetOverlayAlpha(m_handle, static_cast<float>(m_menu->opacity()));
        }
    };
    connect(settings, &AppSettings::diskOpacityChanged, this, syncOpacity);
    syncOpacity();
    auto syncAppearance = [this, settings] {
        m_menu->setDiskScale(settings->vrDiskScale());
        m_menu->setDiskColor(QColor(settings->diskColor()));
        m_menu->setBackgroundImage(settings->diskBackground());
        m_iconScale = settings->vrIconScale();
        m_fontScale = settings->vrFontScale();
        m_menu->setIconScale(m_iconScale);
        m_menu->setFontScale(m_fontScale);
        m_dirty = true;
    };
    connect(settings, &AppSettings::vrDiskScaleChanged, this, syncAppearance);
    connect(settings, &AppSettings::diskColorChanged, this, syncAppearance);
    connect(settings, &AppSettings::diskBackgroundChanged, this, syncAppearance);
    connect(settings, &AppSettings::vrIconScaleChanged, this, syncAppearance);
    connect(settings, &AppSettings::vrFontScaleChanged, this, syncAppearance);
    syncAppearance();
    m_overlayWidth = settings->vrOverlayWidth();
    m_offsetRight = settings->vrOffsetRight();
    m_offsetUp = settings->vrOffsetUp();
    m_offsetForward = settings->vrOffsetForward();

}

void VrOverlay::saveLayout()
{
    if (m_appSettings == nullptr) {
        return;
    }
    m_appSettings->setVrOverlayWidth(m_overlayWidth);
    m_appSettings->setVrOffsetRight(m_offsetRight);
    m_appSettings->setVrOffsetUp(m_offsetUp);
    m_appSettings->setVrOffsetForward(m_offsetForward);
}

/// 执行设置页里的一项动作（缩放与位移会立即存盘并重新挂载 overlay）。
void VrOverlay::applySettingsAction(const QString &value)
{
    if (value == QLatin1String("hide")) {
        if (m_overlayVisible) toggleOverlayVisible();
        return;
    }

    if (value == QLatin1String("scaleup")) {
        m_overlayWidth = qMin(m_overlayWidth * kScaleStep, kMaxOverlayWidth);
    } else if (value == QLatin1String("scaledown")) {
        m_overlayWidth = qMax(m_overlayWidth / kScaleStep, kMinOverlayWidth);
    } else if (value == QLatin1String("forward")) {
        m_offsetForward += kMoveStep;
    } else if (value == QLatin1String("backward")) {
        m_offsetForward -= kMoveStep;
    } else if (value == QLatin1String("left")) {
        m_offsetRight -= kMoveStep;
    } else if (value == QLatin1String("right")) {
        m_offsetRight += kMoveStep;
    } else if (value == QLatin1String("up")) {
        m_offsetUp += kMoveStep;
    } else if (value == QLatin1String("down")) {
        m_offsetUp -= kMoveStep;
    } else {
        return;
    }

    if (m_active) attachToHand();
    saveLayout();
    m_dirty = true;
    setStatus(QStringLiteral("菜单 %1 米，偏移 右%2 上%3 前%4，图标 ×%5 字体 ×%6")
                  .arg(m_overlayWidth, 0, 'f', 2)
                  .arg(m_offsetRight, 0, 'f', 2)
                  .arg(m_offsetUp, 0, 'f', 2)
                  .arg(m_offsetForward, 0, 'f', 2)
                  .arg(m_iconScale, 0, 'f', 2)
                  .arg(m_fontScale, 0, 'f', 2));
}

/// 左手扳机按住 + 右手扳机双击：切换菜单显隐。
void VrOverlay::toggleOverlayVisible()
{
    vr::IVROverlay *overlay = vr::VROverlay();
    if (overlay == nullptr || m_handle == vr::k_ulOverlayHandleInvalid) {
        return;
    }
    const auto result = m_overlayVisible ? overlay->HideOverlay(m_handle) : overlay->ShowOverlay(m_handle);
    if (result != vr::VROverlayError_None) {
        setStatus(QStringLiteral("SteamVR 切换菜单失败：%1").arg(int(result)));
        return;
    }
    m_reportedVisible = -1;
    m_overlayVisible = !m_overlayVisible;
    m_pendingIndex = -1;
    m_menu->setArmedIndex(-1);
    if (m_overlayVisible) {
        m_cursor = QPointF(m_image.width() / 2.0, m_image.height() / 2.0);
        m_prevStickRatio = 0.0;
        m_dirty = true;
        setStatus(QStringLiteral("SteamVR 已接受菜单显示请求"));
    } else {
        m_menu->stopBack(RadialMenu::BackInput::Trigger);
        m_menu->stopBack(RadialMenu::BackInput::Stick);
        m_navigator->releaseButton(m_menu);
        m_menu->exitPuppet();
        setStatus(QStringLiteral("SteamVR 已接受菜单隐藏请求（左扳机按住 + 右扳机双击恢复）"));
    }
    playSound(QStringLiteral("click"));
}

/// 建一块 D3D11 持久纹理：之后每帧只更新内容，SteamVR 不再重建纹理。
/// 按当前纹理模式准备 D3D11 资源：设备建在 compositor 的 adapter 上，纹理共享给 SteamVR。
bool VrOverlay::initD3dResources()
{
    IDXGIAdapter1 *adapter = nullptr;
    uint64_t compositorLuid = 0;
    vr::IVRSystem *system = vr::VRSystem();
    if (system != nullptr) {
        system->GetOutputDevice(&compositorLuid, vr::TextureType_DirectX);
    }
    if (compositorLuid != 0) {
        IDXGIFactory1 *factory = nullptr;
        if (SUCCEEDED(CreateDXGIFactory1(__uuidof(IDXGIFactory1),
                                         reinterpret_cast<void **>(&factory)))
            && factory != nullptr) {
            IDXGIAdapter1 *candidate = nullptr;
            for (UINT index = 0; factory->EnumAdapters1(index, &candidate) != DXGI_ERROR_NOT_FOUND;
                 ++index) {
                DXGI_ADAPTER_DESC1 desc{};
                candidate->GetDesc1(&desc);
                const uint64_t luid =
                    (static_cast<uint64_t>(desc.AdapterLuid.HighPart) << 32)
                    | desc.AdapterLuid.LowPart;
                if (luid == compositorLuid) {
                    adapter = candidate;
                    break;
                }
                candidate->Release();
            }
            factory->Release();
        }
    }
    qInfo().noquote() << "[VR] compositor adapter LUID："
                      << QString::number(static_cast<qulonglong>(compositorLuid), 16)
                      << (adapter != nullptr ? "已匹配" : "未匹配（退回默认 HARDWARE）");

    ID3D11Device *device = nullptr;
    ID3D11DeviceContext *context = nullptr;
    const D3D_DRIVER_TYPE driverType =
        adapter != nullptr ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE;
    const HRESULT hr = D3D11CreateDevice(adapter, driverType, nullptr, 0, nullptr, 0,
                                         D3D11_SDK_VERSION, &device, nullptr, &context);
    if (FAILED(hr) || device == nullptr || context == nullptr) {
        qWarning() << "[VR] D3D11CreateDevice 失败，回退 SetOverlayRaw";
        if (adapter != nullptr) {
            adapter->Release();
        }
        return false;
    }

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(m_image.width());
    desc.Height = static_cast<UINT>(m_image.height());
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    desc.CPUAccessFlags = 0;
    desc.MiscFlags = D3D11_RESOURCE_MISC_SHARED;

    ID3D11Texture2D *texture = nullptr;
    HRESULT textureResult = device->CreateTexture2D(&desc, nullptr, &texture);
    if (FAILED(textureResult)) {
        desc.MiscFlags = 0;
        textureResult = device->CreateTexture2D(&desc, nullptr, &texture);
    }
    if (FAILED(textureResult) || texture == nullptr) {
        qWarning() << "[VR] CreateTexture2D 失败，回退 SetOverlayRaw";
        context->Release();
        device->Release();
        if (adapter != nullptr) {
            adapter->Release();
        }
        return false;
    }

    ID3D11Texture2D *staging = nullptr;
    if (m_textureMode == 2) {
        IDXGIResource *resource = nullptr;
        if (SUCCEEDED(texture->QueryInterface(__uuidof(IDXGIResource),
                                              reinterpret_cast<void **>(&resource)))
            && resource != nullptr) {
            HANDLE shared = nullptr;
            if (SUCCEEDED(resource->GetSharedHandle(&shared))) {
                m_d3dSharedHandle = shared;
            }
            resource->Release();
        }
        if (m_d3dSharedHandle == nullptr) {
            qWarning() << "[VR] GetSharedHandle 失败，回退 SetOverlayRaw";
            texture->Release();
            context->Release();
            device->Release();
            if (adapter != nullptr) {
                adapter->Release();
            }
            return false;
        }

        D3D11_TEXTURE2D_DESC stagingDesc = desc;
        stagingDesc.MiscFlags = 0;
        stagingDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(device->CreateTexture2D(&stagingDesc, nullptr, &staging))) {
            qWarning() << "[VR] 中转纹理创建失败，回退 SetOverlayRaw";
            texture->Release();
            context->Release();
            device->Release();
            if (adapter != nullptr) {
                adapter->Release();
            }
            return false;
        }
    }

    m_d3dDevice = device;
    m_d3dContext = context;
    m_d3dTexture = texture;
    m_d3dStaging = staging;
    if (adapter != nullptr) {
        adapter->Release();
    }
    return true;
}

void VrOverlay::releaseD3dTexture()
{
    if (m_d3dStaging != nullptr) {
        static_cast<ID3D11Texture2D *>(m_d3dStaging)->Release();
        m_d3dStaging = nullptr;
    }
    if (m_d3dTexture != nullptr) {
        static_cast<ID3D11Texture2D *>(m_d3dTexture)->Release();
        m_d3dTexture = nullptr;
    }
    if (m_d3dContext != nullptr) {
        static_cast<ID3D11DeviceContext *>(m_d3dContext)->Release();
        m_d3dContext = nullptr;
    }
    if (m_d3dDevice != nullptr) {
        static_cast<ID3D11Device *>(m_d3dDevice)->Release();
        m_d3dDevice = nullptr;
    }
    m_d3dSharedHandle = nullptr;
}

/// 把当前 QImage 内容推进纹理，再交给 overlay；模式 2 走 SteamVR 的 overlay 专用共享句柄。
bool VrOverlay::uploadD3dTexture()
{
    vr::IVROverlay *overlay = vr::VROverlay();
    if (overlay == nullptr || m_handle == vr::k_ulOverlayHandleInvalid || m_d3dContext == nullptr
        || m_d3dTexture == nullptr) {
        return false;
    }

    auto *context = static_cast<ID3D11DeviceContext *>(m_d3dContext);
    auto *texture = static_cast<ID3D11Texture2D *>(m_d3dTexture);
    vr::Texture_t texture_t{};
    texture_t.eColorSpace = vr::ColorSpace_Auto;

    if (m_textureMode == 2) {
        auto *staging = static_cast<ID3D11Texture2D *>(m_d3dStaging);
        if (staging == nullptr) {
            return false;
        }
        context->UpdateSubresource(staging, 0, nullptr, m_image.constBits(),
                                   static_cast<UINT>(m_image.bytesPerLine()), 0);
        context->CopyResource(texture, staging);
        context->Flush();
        texture_t.handle = m_d3dSharedHandle;
        texture_t.eType = vr::TextureType_DXGISharedHandle;
    } else {
        context->UpdateSubresource(texture, 0, nullptr, m_image.constBits(),
                                   static_cast<UINT>(m_image.bytesPerLine()), 0);
        context->Flush();
        texture_t.handle = texture;
        texture_t.eType = vr::TextureType_DirectX;
    }

    const vr::EVROverlayError error = overlay->SetOverlayTexture(m_handle, &texture_t);
    if (error != vr::VROverlayError_None) {
        qWarning() << "[VR] SetOverlayTexture 失败：" << static_cast<int>(error)
                   << "模式" << m_textureMode;
        return false;
    }
    if (m_d3dUploadCount == 0) {
        qInfo().noquote() << "[VR] D3D11 首帧已上传：模式" << m_textureMode << m_image.width() << "x"
                          << m_image.height() << "alpha 采样"
                          << static_cast<int>(m_image.pixelColor(m_image.width() / 2,
                                                                 m_image.height() / 2)
                                                  .alpha());
    }
    ++m_d3dUploadCount;
    return true;
}

void VrOverlay::uploadTexture()
{
    vr::IVROverlay *overlay = vr::VROverlay();
    if (overlay == nullptr || m_handle == vr::k_ulOverlayHandleInvalid) {
        return;
    }
    if (m_useD3d && uploadD3dTexture()) {
        return;
    }
    m_useD3d = false;
    const auto error = overlay->SetOverlayRaw(m_handle, m_image.bits(), static_cast<quint32>(m_image.width()),
                           static_cast<quint32>(m_image.height()), 4);
    if (m_rawError != int(error)) {
        m_rawError = int(error);
        qInfo() << "[VR] SetOverlayRaw result" << m_rawError;
    }
}
