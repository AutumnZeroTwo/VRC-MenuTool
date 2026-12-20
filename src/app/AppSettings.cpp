#include <QSqlQuery>
#include <QDir>
#include "AppSettings.h"
#include "platform/FollowStart.h"
#include <QProcess>

#include <QColor>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QCoreApplication>
#include <QDebug>
#include <QtGlobal>

namespace {

/// 圆盘不透明度下限：再低文字就看不清了。
constexpr qreal kMinDiskOpacity = 0.3;

/// 圆盘默认底色。
const QString kDefaultDiskColor = QStringLiteral("#141416");

} // namespace

AppSettings::AppSettings(const QString &file, QObject *parent)
    : QObject(parent)
    , m_disk(file.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
                             + "/settings.ini" : file, QSettings::IniFormat)
{
    const auto dir = QFileInfo(m_disk.fileName()).absoluteDir();
    const auto old = QDir::homePath() + "/AppData/LocalLow/VRC-MenuTool/VRC-MenuTool";
    m_libraryReady = m_library.open(dir.filePath("menu-library.sqlite"), &m_disk,
        file.isEmpty() && QDir(old).exists() && QDir(old) != dir ? old : QString());
    if (!m_libraryReady) qWarning() << "[菜单库] 无法打开模型数据";
    m_saveTimer.setSingleShot(true);
    connect(&m_saveTimer, &QTimer::timeout, this, &AppSettings::flush);
    connect(qApp, &QCoreApplication::aboutToQuit, this, &AppSettings::flush);
    if (file.isEmpty() && !m_disk.contains("formatVersion")) {
        QSettings legacy(QSettings::NativeFormat, QSettings::UserScope, "VRChatTool", "settings");
        legacy.setFallbacksEnabled(false);
        for (const auto &key : legacy.childKeys())
            if (!m_disk.contains(key) && metaObject()->indexOfProperty(key.toUtf8().constData()) >= 0)
                m_disk.setValue(key, legacy.value(key));
        m_disk.setValue("formatVersion", 1);
        qInfo() << "[settings] migrated" << legacy.childKeys().size() << "legacy writable" << legacy.isWritable();
    }
    for (const auto &key : m_disk.allKeys())
        if (!key.startsWith("memory/")) m_values.insert(key, m_disk.value(key));
    flush();
    if (!m_values.contains("vrDiskScale")) setVrDiskScale(diskScale());
    qInfo() << "[settings]" << m_disk.fileName() << m_disk.status();
}

QVariantMap AppSettings::memory(const QString &avatar, int slot) const
{
    if (avatar.isEmpty() || slot < 0 || slot >= 8) return {};
    if (!m_libraryReady) return {};
    QSqlQuery q(m_library.db);
    q.prepare("SELECT data FROM avatar_memory WHERE avatar_id=? AND slot=?");
    q.addBindValue(avatar);
    q.addBindValue(slot);
    if (!q.exec() || !q.next()) return {};
    return QJsonDocument::fromJson(q.value(0).toByteArray()).toVariant().toMap();
}

bool AppSettings::saveMemory(const QString &avatar, int slot, const QVariantMap &data)
{
    if (!m_libraryReady || avatar.isEmpty() || slot < 0 || slot >= 8) return false;
    QSqlQuery q(m_library.db);
    q.prepare("INSERT OR REPLACE INTO avatar_memory(avatar_id,slot,data) VALUES(?,?,?)");
    q.addBindValue(avatar);
    q.addBindValue(slot);
    q.addBindValue(QJsonDocument::fromVariant(data).toJson(QJsonDocument::Compact));
    return q.exec();
}

void AppSettings::setPassMouse(bool value)
{
    if (passMouse() == value) return;
    store("passMouse", value);
    emit passMouseChanged();
}

bool AppSettings::followStart() const
{
    return FollowStart::enabled();
}

void AppSettings::setFollowStart(bool enabled)
{
    QSettings run(FollowStart::runPath, QSettings::NativeFormat);
    m_followError.clear();
    if (enabled && !QFileInfo::exists(FollowStart::program())) {
        m_followError = tr("缺少 VRC-MenuTool-Watcher.exe");
    } else {
        if (enabled) run.setValue(FollowStart::key, FollowStart::command());
        else run.remove(FollowStart::key);
        run.sync();
        if (run.status() != QSettings::NoError || followStart() != enabled)
            m_followError = tr("无法更新 Windows 登录启动项");
        else if (enabled && !QProcess::startDetached(FollowStart::program(), {})) {
            run.remove(FollowStart::key);
            run.sync();
            m_followError = tr("无法启动监听程序");
        }
    }
    if (m_followError.isEmpty()) {
        store("followStartEnabled", enabled);
        flush();
    }
    emit followStartChanged();
}

void AppSettings::setHotkeyVrchatOnly(bool value)
{
    if (hotkeyVrchatOnly() == value) return;
    store("hotkeyVrchatOnly", value);
    emit hotkeyVrchatOnlyChanged();
}

void AppSettings::store(const QString &key, const QVariant &value)
{
    // UI and VR read the same live value even if persistence fails.
    m_values.insert(key, value);
    m_disk.setValue(key, value);
    m_saveTimer.start(250);
}

void AppSettings::flush()
{
    m_disk.sync();
    const bool failed = m_disk.status() != QSettings::NoError;
    if (failed == m_saveFailed) return;
    m_saveFailed = failed;
    if (failed) qWarning() << "[settings] save failed" << m_disk.fileName() << m_disk.status();
    emit saveFailedChanged();
}

QString AppSettings::theme() const
{
    return m_values.value(QStringLiteral("theme"), QStringLiteral("dark")).toString();
}

void AppSettings::setTheme(const QString &value)
{
    if (theme() == value) {
        return;
    }
    store(QStringLiteral("theme"), value);
    emit themeChanged();
}

qreal AppSettings::diskScale() const
{
    return qBound(0.4, m_values.value(QStringLiteral("diskScale"), 1.0).toReal(), 1.0);
}

void AppSettings::setDiskScale(qreal value)
{
    value = qBound(0.4, value, 1.0);
    if (qFuzzyCompare(diskScale(), value)) {
        return;
    }
    store(QStringLiteral("diskScale"), value);
    emit diskScaleChanged();
}

QString AppSettings::oscTarget() const
{
    return m_values.value(QStringLiteral("oscTarget"), QStringLiteral("127.0.0.1:9000")).toString();
}

void AppSettings::setOscTarget(const QString &value)
{
    if (oscTarget() == value) {
        return;
    }
    store(QStringLiteral("oscTarget"), value);
    emit oscTargetChanged();
}

qreal AppSettings::clickVolume() const
{
    return m_values.value(QStringLiteral("clickVolume"), 0.6).toReal();
}

void AppSettings::setClickVolume(qreal value)
{
    const qreal clamped = qBound(0.0, value, 1.0);
    if (qFuzzyCompare(clickVolume(), clamped)) {
        return;
    }
    store(QStringLiteral("clickVolume"), clamped);
    emit clickVolumeChanged();
}

qreal AppSettings::diskOpacity() const
{
    const qreal value = m_values.value(QStringLiteral("diskOpacity"), 1.0).toReal();
    return qBound(kMinDiskOpacity, value, 1.0);
}

void AppSettings::setDiskOpacity(qreal value)
{
    const qreal clamped = qBound(kMinDiskOpacity, value, 1.0);
    if (qFuzzyCompare(diskOpacity(), clamped)) {
        return;
    }
    store(QStringLiteral("diskOpacity"), clamped);
    emit diskOpacityChanged();
}

QString AppSettings::diskColor() const
{
    const QString stored =
        m_values.value(QStringLiteral("diskColor"), kDefaultDiskColor).toString();
    const QColor color(stored);
    return color.isValid() ? color.name() : kDefaultDiskColor;
}

void AppSettings::setDiskColor(const QString &value)
{
    const QColor color(value);
    const QString normalized = color.isValid() ? color.name() : kDefaultDiskColor;
    if (diskColor() == normalized) {
        return;
    }
    store(QStringLiteral("diskColor"), normalized);
    emit diskColorChanged();
}

QString AppSettings::diskBackground() const
{
    return m_values.value(QStringLiteral("diskBackground"), QString()).toString();
}

void AppSettings::setDiskBackground(const QString &value)
{
    if (diskBackground() == value) {
        return;
    }
    store(QStringLiteral("diskBackground"), value);
    emit diskBackgroundChanged();
}

bool AppSettings::vrDebug() const
{
    return m_values.value(QStringLiteral("vrDebug"), false).toBool();
}

void AppSettings::setVrDebug(bool value)
{
    if (vrDebug() == value) {
        return;
    }
    store(QStringLiteral("vrDebug"), value);
    emit vrDebugChanged();
}

bool AppSettings::vrFlipVertical() const
{
    return m_values.value(QStringLiteral("vrFlipVertical"), false).toBool();
}

void AppSettings::setVrFlipVertical(bool value)
{
    if (vrFlipVertical() == value) {
        return;
    }
    store(QStringLiteral("vrFlipVertical"), value);
    emit vrFlipVerticalChanged();
}

/// VR 纹理模式：0=SetOverlayRaw、1=D3D11 纹理（默认，已实测不闪不卡）、2=D3D11 共享句柄。
int AppSettings::vrTextureMode() const
{
    return m_values.value(QStringLiteral("vrTextureMode"), 1).toInt();
}

void AppSettings::setVrTextureMode(int value)
{
    if (vrTextureMode() == value) {
        return;
    }
    store(QStringLiteral("vrTextureMode"), value);
    emit vrTextureModeChanged();
}

/// 程序启动时是否自动开启 VR（默认开）。
bool AppSettings::vrAutoStart() const
{
    return m_values.value(QStringLiteral("vrAutoStart"), true).toBool();
}

void AppSettings::setVrAutoStart(bool value)
{
    if (vrAutoStart() == value) {
        return;
    }
    store(QStringLiteral("vrAutoStart"), value);
    emit vrAutoStartChanged();
}

/// VR 菜单宽度（米），可在 VR 设置页里缩放。
qreal AppSettings::vrOverlayWidth() const
{
    return m_values.value(QStringLiteral("vrOverlayWidth"), 0.257).toReal();
}

void AppSettings::setVrOverlayWidth(qreal value)
{
    if (qFuzzyCompare(vrOverlayWidth(), value)) {
        return;
    }
    store(QStringLiteral("vrOverlayWidth"), value);
    emit vrOverlayWidthChanged();
}

/// VR 菜单相对手柄的右向偏移（米）。
qreal AppSettings::vrOffsetRight() const
{
    return m_values.value(QStringLiteral("vrOffsetRight"), 0.0).toReal();
}

void AppSettings::setVrOffsetRight(qreal value)
{
    if (qFuzzyCompare(vrOffsetRight(), value)) {
        return;
    }
    store(QStringLiteral("vrOffsetRight"), value);
    emit vrOffsetRightChanged();
}

/// VR 菜单相对手柄的上向偏移（米）。
qreal AppSettings::vrOffsetUp() const
{
    return m_values.value(QStringLiteral("vrOffsetUp"), -0.01).toReal();
}

void AppSettings::setVrOffsetUp(qreal value)
{
    if (qFuzzyCompare(vrOffsetUp(), value)) {
        return;
    }
    store(QStringLiteral("vrOffsetUp"), value);
    emit vrOffsetUpChanged();
}

/// VR 菜单相对手柄的前向偏移（米）。
qreal AppSettings::vrOffsetForward() const
{
    return m_values.value(QStringLiteral("vrOffsetForward"), -0.07).toReal();
}

void AppSettings::setVrOffsetForward(qreal value)
{
    if (qFuzzyCompare(vrOffsetForward(), value)) {
        return;
    }
    store(QStringLiteral("vrOffsetForward"), value);
    emit vrOffsetForwardChanged();
}

/// 菜单项图标缩放倍率（1.0 为原始大小）。
qreal AppSettings::vrIconScale() const
{
    return m_values.value(QStringLiteral("vrIconScale"), 2.17).toReal();
}

void AppSettings::setVrIconScale(qreal value)
{
    if (qFuzzyCompare(vrIconScale(), value)) {
        return;
    }
    store(QStringLiteral("vrIconScale"), value);
    emit vrIconScaleChanged();
}

/// 菜单项文字缩放倍率（1.0 为原始大小）。
qreal AppSettings::vrFontScale() const
{
    return m_values.value(QStringLiteral("vrFontScale"), 1.18).toReal();
}

void AppSettings::setVrFontScale(qreal value)
{
    if (qFuzzyCompare(vrFontScale(), value)) {
        return;
    }
    store(QStringLiteral("vrFontScale"), value);
    emit vrFontScaleChanged();
}
