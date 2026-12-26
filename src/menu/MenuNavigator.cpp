#include "MenuNavigator.h"

#include "MenuModel.h"
#include "app/AppSettings.h"
#include "network/OscSender.h"
#include "RadialMenu.h"

#include <QRegularExpression>
#include <cmath>

namespace {
QString parameter(const QVariantMap &item) { return item.value("parameter").toString(); }
bool validAvatarId(const QString &id)
{
    static const QRegularExpression valid("^avtr_[a-zA-Z0-9_-]+$");
    return valid.match(id).hasMatch();
}
double target(const QVariantMap &item) { return item.value("value", 1).toDouble(); }
}

MenuNavigator::MenuNavigator(MenuModel *model, OscSender *osc, QObject *parent)
    : QObject(parent), m_model(model), m_osc(osc)
{
    connect(model, &MenuModel::aboutToLoad, this, &MenuNavigator::releaseControls);
    connect(model, &MenuModel::modelChanged, this, &MenuNavigator::reset);
}

void MenuNavigator::setAppSettings(AppSettings *settings)
{
    m_settings = settings;
    emit memoryChanged();
    connect(settings, &AppSettings::appsChanged, this, [this] {
        if (inSettings() && m_stack.last().opener.value("quickSettings") == "apps")
            buildSettings();
    });
    auto refresh = [this] { if (inSettings()) emit stateChanged(); };
    connect(settings, &AppSettings::vrDiskScaleChanged, this, refresh);
    connect(settings, &AppSettings::diskScaleChanged, this, refresh);
    connect(settings, &AppSettings::diskOpacityChanged, this, refresh);
    connect(settings, &AppSettings::clickVolumeChanged, this, refresh);
    connect(settings, &AppSettings::themeChanged, this, [this] {
        if (inSettings()) buildSettings();
    });
}

bool MenuNavigator::inSettings() const
{
    return m_settings && !m_stack.isEmpty() && m_stack.last().opener.contains("quickSettings");
}

void MenuNavigator::openSettings()
{
    if (!m_settings || inSettings() || m_owner) return;
    releaseControls();
    goRoot();
    m_stack.append(Page{m_controls, m_title, {{"quickSettings", true}}});
    buildSettings();
    emit soundRequested("click");
}

QStringList MenuNavigator::memoryNames() const
{
    QStringList names;
    for (int i = 0; i < 8; ++i) {
        const auto name = m_settings ? m_settings->memory(m_avatar, i).value("name").toString() : QString();
        names << (name.isEmpty() ? tr("配置%1").arg(i + 1) : name);
    }
    return names;
}

bool MenuNavigator::renameMemory(const QString &avatar, int slot, const QString &name)
{
    if (!m_settings || avatar.isEmpty() || avatar != m_avatar || slot < 0 || slot >= 8) return false;
    auto data = m_settings->memory(avatar, slot);
    data["name"] = name.trimmed();
    const bool ok = m_settings->saveMemory(avatar, slot, data);
    emit memoryChanged();
    if (inSettings()) buildSettings();
    return ok;
}

QString MenuNavigator::useMemory(int slot, bool save)
{
    if (m_avatar.isEmpty()) return tr("请先连接模型");
    if (m_parameters.isEmpty()) return tr("请先绑定菜单");
    auto data = m_settings->memory(m_avatar, slot);
    if (save) {
        QVariantMap values;
        for (const auto &name : m_parameters) {
            if (!m_values.contains(name) || !std::isfinite(m_values.value(name))) continue;
            auto type = parameterType(name);
            if (type.isEmpty()) type = m_axes.contains(name) ? "float" : "int";
            values.insert(name, QVariantMap{{"value", m_values.value(name)}, {"type", type}});
        }
        if (values.isEmpty()) return tr("尚未收到参数");
        data["values"] = values;
        if (!m_settings->saveMemory(m_avatar, slot, data)) return tr("保存失败");
        return tr("已保存 %1 项").arg(values.size());
    }

    const auto values = data.value("values").toMap();
    if (values.isEmpty()) return tr("配置为空");
    int count = 0;
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        const auto &name = it.key();
        if (!m_parameters.contains(name)) continue;
        const auto saved = it.value().toMap();
        const auto type = saved.value("type").toString();
        const auto current = parameterType(name);
        if (!current.isEmpty() && current != type) continue;
        bool ok = false;
        const double value = saved.value("value").toDouble(&ok);
        if (!ok || !std::isfinite(value)) continue;
        // Stored values already use OSC units, including integer axes in [0,255].
        m_osc->sendTyped(name, type, value);
        m_newerValues.insert(name);
        storeValue(name, value);
        ++count;
    }
    emit stateChanged();
    return count ? tr("已发送 %1/%2 项").arg(count).arg(values.size()) : tr("没有匹配参数");
}

void MenuNavigator::buildSettings()
{
    const auto dial = [](const QString &name, const QString &icon, const QString &key, double minimum) {
        return QVariantMap{{"name", name}, {"type", "radial"}, {"pseudoIcon", icon},
                           {"setting", key}, {"parameter", key}, {"minimum", minimum}};
    };
    const auto entry = [](const QString &name, const QString &icon, const QString &key) {
        return QVariantMap{{"name", name}, {"type", "pseudo"}, {"pseudoIcon", icon}, {"setting", key}};
    };
    const auto theme = m_settings->theme();
    const auto themeName = theme == "light" ? tr("浅色") : theme == "dark" ? tr("深色") : tr("系统");
    const auto section = m_stack.last().opener.value("quickSettings").toString();
    if (section == "memory") {
        m_title = tr("模型参数记忆");
        m_controls.clear();
        const auto names = memoryNames();
        for (int i = 0; i < names.size(); ++i) {
            auto item = entry(names.at(i), "Clones", "slot");
            item["memoryIndex"] = i;
            item["filled"] = !m_settings->memory(m_avatar, i).value("values").toMap().isEmpty();
            m_controls << item;
        }
    } else if (section == "slot") {
        const auto &opener = m_stack.last().opener;
        const int slot = opener.value("memoryIndex").toInt();
        m_title = memoryNames().at(slot);
        auto apply = entry(tr("应用"), "Toggle", "applyMemory");
        const int count = m_settings->memory(m_avatar, slot).value("values").toMap().size();
        apply["memoryHint"] = opener.value("feedback", m_avatar.isEmpty() ? tr("请先连接模型")
            : count ? tr("已记录 %1 项").arg(count) : tr("配置为空"));
        m_controls = {apply, entry(tr("保持当前参数"), "Clones", "saveMemory")};
    } else if (section == "apps") {
        const auto apps = m_settings->apps();
        const int pages = qMax(1, (int(apps.size()) + 4) / 5);
        const int page = m_stack.last().opener.value("page").toInt() % pages;
        m_title = pages == 1 ? tr("应用启动") : tr("应用启动 %1/%2").arg(page + 1).arg(pages);
        m_controls.clear();
        for (int i = page * 5; i < apps.size() && i < page * 5 + 5; ++i) {
            const auto app = apps.at(i).toMap();
            auto item = entry(app.value("name").toString(), "Tool_Click", "launch");
            item["appIndex"] = i;
            item["appImage"] = app.value("image");
            m_controls << item;
        }
        if (pages > 1) m_controls << entry(tr("下一页"), "Tools", "nextApps");
        m_controls << entry(tr("管理应用"), "Gear", "manageApps");
    } else if (section == "font" || section == "icon" || section == "vrSize") {
        m_title = section == "font" ? tr("字体大小") : section == "icon" ? tr("图标大小") : tr("头显菜单大小");
        m_controls = {entry(tr("放大"), "Avatar_Height", "larger"),
                      entry(tr("缩小"), "Avatar_Height", "smaller")};
    } else if (section == "vrLayout") {
        m_title = tr("VR 设置");
        m_controls = {entry(tr("头显菜单大小"), "Avatar_Height", "vrSize"),
                      entry(tr("头显菜单位置"), "Tools", "vrPosition"),
                      entry(tr("隐藏头显菜单"), "Gear", "hide")};
    } else if (section == "vrPosition") {
        m_title = tr("头显菜单位置");
        m_controls = {entry(tr("往上"), "Tools", "up"), entry(tr("往右"), "Tools", "right"),
                      entry(tr("往下"), "Tools", "down"), entry(tr("往左"), "Tools", "left"),
                      entry(tr("往前"), "Tools", "forward"), entry(tr("往后"), "Tools", "backward")};
    } else if (section == "menu") {
        m_title = tr("菜单设置");
        m_controls = {
            dial(tr("圆盘大小"), "Avatar_Height", "scale", .6),
            dial(tr("不透明度"), "SaturationPicker", "opacity", .3),
            dial(tr("音效音量"), "Earmuffs", "volume", 0),
            entry(tr("主题 · %1").arg(themeName), "Looks", "theme"),
            entry(tr("切换底色"), "HuePicker", "color"),
            entry(tr("字体大小"), "Looks", "font"),
            entry(tr("图标大小"), "Tools", "icon")
        };
    } else {
        m_title = tr("快捷设置");
        m_controls = {entry(tr("菜单设置"), "Tools", "menu"),
                      entry(tr("应用启动"), "Tool_Click", "apps"),
                      entry(tr("模型参数记忆"), "Clones", "memory"),
                      entry(tr("VR 设置"), "VRMode", "vrLayout"),
                      entry(tr("详细设置"), "Gear", "details")};
    }
    emit pageChanged();
}

void MenuNavigator::setStatus(const QString &text)
{
    if (m_status == text) return;
    m_status = text;
    emit statusChanged();
}

void MenuNavigator::indexControls(const QVariantList &items)
{
    for (const auto &entry : items) {
        const auto item = entry.toMap();
        m_parameters.insert(parameter(item));
        if (item.value("type") == "radial") m_axes.insert(RadialMenu::axisParameter(item));
        for (const auto &sub : item.value("subParameters").toList()) {
            m_parameters.insert(sub.toString());
            m_axes.insert(sub.toString());
            if (item.value("type") == "twoaxis") m_signedAxes.insert(sub.toString());
        }
        indexControls(item.value("children").toList());
    }
}

void MenuNavigator::reset()
{
    releaseControls();
    m_newerValues.clear();
    m_parameters.clear();
    m_axes.clear();
    m_signedAxes.clear();
    indexControls(m_model->rootControls());
    m_parameters.remove(QString());
    m_names.clear();
    for (const auto &name : m_parameters) m_names.insert(OscSender::defaultAddress(name), name);
    for (const auto &name : m_parameters) m_names.insert("/avatar/parameters/" + name, name);
    clearValues();
    if (!m_avatar.isEmpty()) applyValues(m_latest);
}

void MenuNavigator::avatarChanged(const QString &id)
{
    if (!validAvatarId(id) || id == m_avatar) return;
    m_udpSwitch.start();
    identify(id);
}

void MenuNavigator::identify(const QString &id)
{
    m_avatar = id;
    m_latest = {};
    m_newerValues.clear();
    m_osc->loadAvatar(id);
    clearValues();
    emit memoryChanged();
    emit avatarIdentified(id);
}

void MenuNavigator::clearValues()
{
    // Never send the previous avatar's reset values to the new avatar.
    m_held.clear();
    m_queryTypes.clear();
    m_ignoreSnapshot = true;
    m_owner = nullptr;
    m_puppet.clear();
    m_stack.clear();
    m_values.clear();
    m_displayValues.clear();
    goRoot();
    setStatus(m_osc->target());
}

void MenuNavigator::goRoot()
{
    endPuppet();
    while (!m_stack.isEmpty()) popPage();
    m_controls = m_model->rootControls();
    m_title = m_controls.isEmpty() && m_model->title().isEmpty() ? tr("待导入绑定") : m_model->title();
    emit pageChanged();
}

bool MenuNavigator::inDemo() const
{
    return !m_stack.isEmpty() && m_stack.last().opener.value("action") == "demo";
}

void MenuNavigator::popPage()
{
    if (inDemo()) {
        // A release arriving after leaving the demo must never reach OSC.
        m_held.clear();
        m_demoValues.clear();
    }
    const auto page = m_stack.takeLast();
    releaseParameter(page.opener);
    m_controls = page.controls;
    m_title = page.title;
}

void MenuNavigator::goBack()
{
    emit soundRequested("back");
    if (m_owner) {
        endPuppet();
    } else if (!m_stack.isEmpty()) {
        popPage();
        if (inSettings() && m_stack.last().opener.value("quickSettings") == "memory") buildSettings();
        else emit pageChanged();
    }
}

void MenuNavigator::pressButton(RadialMenu *owner, const QVariantMap &item)
{
    const auto name = parameter(item);
    if (name.isEmpty()) {
        setStatus(QStringLiteral("未绑定参数"));
        return;
    }
    if (m_owner || m_held.contains(owner)) return;
    m_held.insert(owner, name);
    writeValue(name, target(item));
    emit soundRequested("click");
}

void MenuNavigator::releaseButton(RadialMenu *owner)
{
    const auto name = m_held.take(owner);
    if (!name.isEmpty() && !m_held.values().contains(name)) writeValue(name, 0);
}

void MenuNavigator::releaseControls()
{
    endPuppet();
    for (auto *owner : m_held.keys()) releaseButton(owner);
    while (!m_stack.isEmpty()) popPage();
}

void MenuNavigator::releaseParameter(const QVariantMap &item)
{
    const auto name = parameter(item);
    if (!name.isEmpty() && std::abs(m_values.value(name) - target(item)) < 0.0001)
        writeValue(name, 0);
}

void MenuNavigator::activate(const QVariantMap &item)
{
    activateFrom(item, false);
}

void MenuNavigator::activateFrom(const QVariantMap &item, bool vr)
{
    if (m_owner) return;
    if (isMainPage() && m_controls.isEmpty()) {
        const auto action = item.value("action").toString();
        if (action == "import") {
            emit detailsRequested();
            return;
        }
        if (action == "demo") {
            m_stack.append(Page{m_controls, m_title, item});
            m_title = tr("离线测试");
            m_demoValues = {{"level", .5}, {"x", 0}, {"y", 0}};
            m_controls = {
                QVariantMap{{"name",tr("开关")},{"type","toggle"},{"parameter","switch"},{"pseudoIcon","Toggle"}},
                QVariantMap{{"name",tr("按住")},{"type","button"},{"parameter","hold"},{"pseudoIcon","Tool_Click"}},
                QVariantMap{{"name",tr("百分比")},{"type","radial"},{"parameter","level"},{"pseudoIcon","Radial"}},
                QVariantMap{{"name",tr("方向")},{"type","twoaxis"},{"subParameters",QVariantList{"x","y"}},{"pseudoIcon","2_Axis"}}
            };
            emit pageChanged();
            return;
        }
    }
    if (inSettings()) {
        const auto key = item.value("setting").toString();
        const auto section = m_stack.last().opener.value("quickSettings").toString();
        if (key == "slot" && section == "memory") {
            const int index = item.value("memoryIndex").toInt();
            if (index < 0 || index >= 8) return;
            m_stack.append(Page{m_controls, m_title, {{"quickSettings", "slot"}, {"memoryIndex", index}}});
            buildSettings();
        } else if ((key == "applyMemory" || key == "saveMemory") && section == "slot") {
            const int slot = m_stack.last().opener.value("memoryIndex").toInt();
            const auto message = useMemory(slot, key == "saveMemory");
            m_stack.last().opener["feedback"] = message;
            buildSettings();
        } else if (key == "menu" || key == "apps" || key == "memory" || key == "font"
                   || key == "icon" || key == "vrLayout" || key == "vrPosition" || key == "vrSize") {
            m_stack.append(Page{m_controls, m_title, {{"quickSettings", key}}});
            buildSettings();
        } else if (key == "larger" || key == "smaller") {
            const bool larger = key == "larger";
            const auto resize = [larger](qreal value) {
                return qBound(0.6, larger ? value * 1.15 : value / 1.15, 2.5);
            };
            if (section == "font" && !vr) m_settings->setDesktopFont(resize(m_settings->desktopFont()));
            else if (section == "icon" && !vr) m_settings->setDesktopIcon(resize(m_settings->desktopIcon()));
            else if (section == "font") m_settings->setVrFontScale(resize(m_settings->vrFontScale()));
            else if (section == "icon") m_settings->setVrIconScale(resize(m_settings->vrIconScale()));
            else if (section == "vrSize") emit vrLayoutRequested(larger ? "scaleup" : "scaledown");
        } else if (section == "vrPosition" || (section == "vrLayout" && key == "hide")) {
            emit vrLayoutRequested(key);
        } else if (key == "nextApps") {
            auto &opener = m_stack.last().opener;
            opener["page"] = opener.value("page").toInt() + 1;
            buildSettings();
        } else if (key == "manageApps" || key == "launch") {
            if (key == "manageApps" || !m_settings->launchApp(item.value("appIndex").toInt()))
                emit manageAppsRequested();
        } else if (key == "details") {
            goRoot();
            emit detailsRequested();
        } else if (key == "theme") {
            const auto theme = m_settings->theme();
            m_settings->setTheme(theme == "dark" ? "light" : theme == "light" ? "system" : "dark");
        } else if (key == "color") {
            const QStringList colors{"#141416", "#3a6fb6", "#2e8b8b", "#6b4fa8", "#b04a7b", "#c4703a"};
            m_settings->setDiskColor(colors.at((colors.indexOf(m_settings->diskColor()) + 1) % colors.size()));
        }
        emit soundRequested("click");
        return;
    }
    const auto children = item.value("children").toList();
    const auto name = parameter(item);
    const auto type = item.value("type").toString();
    if (!children.isEmpty()) {
        emit soundRequested("click");
        m_stack.append(Page{m_controls, m_title, item});
        if (!name.isEmpty()) writeValue(name, target(item));
        m_controls = children;
        m_title = item.value("name").toString();
        emit pageChanged();
        return;
    }
    if (name.isEmpty()) {
        setStatus(QStringLiteral("未绑定参数"));
        return;
    }
    if (type == "toggle") {
        const bool on = !isToggled(item);
        const auto kind = parameterType(name);
        const bool binary = kind == "bool" || kind.isEmpty();
        writeValue(name, on ? (binary ? 1.0 : target(item)) : 0.0);
        emit soundRequested(on ? "on" : "off");
    }
}

bool MenuNavigator::isToggled(const QVariantMap &item) const
{
    const auto name = parameter(item);
    if (inDemo()) return m_demoValues.value(name) != 0;
    if (!m_values.contains(name)) return false;
    const auto kind = parameterType(name);
    if (kind == "bool" || (kind.isEmpty() && item.value("type") == "toggle"))
        return m_values.value(name) != 0;
    return std::abs(m_values.value(name) - target(item)) < 0.0001;
}

void MenuNavigator::storeValue(const QString &name, double value)
{
    m_values.insert(name, value);
    if (!m_axes.contains(name)) {
        m_displayValues.insert(name, value);
        return;
    }
    if (parameterType(name) == "int") {
        value /= 255.;
        if (m_signedAxes.contains(name)) value = 2 * value - 1;
    }
    m_displayValues.insert(name, qBound(m_signedAxes.contains(name) ? -1. : 0., value, 1.));
}

void MenuNavigator::writeValue(const QString &name, double value, bool axis, bool signedAxis)
{
    if (name.isEmpty()) return;
    if (inDemo()) {
        m_demoValues.insert(name, value);
        if (!axis) emit stateChanged();
        return;
    }
    m_newerValues.insert(name);
    QString type = parameterType(name);
    if (type.isEmpty() && axis) type = "float";
    if (type == "bool") value = value != 0;
    else if (type != "float") {
        if (signedAxis) value = (value + 1) / 2;
        value = axis ? qRound(qBound(0., value, 1.) * 255) : std::trunc(value);
    }
    m_osc->sendTyped(name, type, value);
    storeValue(name, value);
    if (axis) return; // Publish the complete group together in sendPuppet().
    setStatus(name + "\n= " + QString::number(value, 'g', 4));
    emit stateChanged();
}

QString MenuNavigator::parameterType(const QString &name) const
{
    const auto type = m_osc->inputType(name);
    if (!type.isEmpty()) return type;
    return m_queryTypes.value(name, m_model->paramType(name));
}

QString MenuNavigator::resolve(const QString &address) const
{
    const auto mapped = m_osc->parameterFor(address);
    return mapped.isEmpty() ? m_names.value(address) : mapped;
}

void MenuNavigator::receiveValue(const QString &address, double value)
{
    if (!m_avatar.isEmpty() && address.startsWith("/avatar/parameters/") &&
        (m_latest.values.contains(address) || m_latest.values.size() < 4096))
        m_latest.values.insert(address, value);
    const auto name = resolve(address);
    if (!m_parameters.contains(name) || m_held.values().contains(name)) return;
    m_newerValues.insert(name);
    if (m_values.contains(name) && m_values.value(name) == value) return;
    storeValue(name, value);
    if (!m_owner) setStatus(name + "\n= " + QString::number(value, 'g', 4));
    emit stateChanged();
}

void MenuNavigator::beginSnapshot()
{
    m_newerValues.clear();
    m_ignoreSnapshot = false;
}

void MenuNavigator::applySnapshot(const AvatarSnapshot &snapshot)
{
    if (m_ignoreSnapshot) return;
    if (!snapshot.id.isEmpty() && snapshot.id != m_avatar) {
        if (!validAvatarId(snapshot.id)) return;
        // A UDP change can arrive before OSCQuery switches its address tree.
        if (m_udpSwitch.isValid() && m_udpSwitch.elapsed() < 1000) return;
        identify(snapshot.id);
    }
    if (!m_avatar.isEmpty()) {
        // Share the JSON snapshot's maps until newer UDP updates actually need merging.
        AvatarSnapshot latest = snapshot;
        if (!m_newerValues.isEmpty()) {
            for (auto it = m_latest.values.cbegin(); it != m_latest.values.cend(); ++it)
                if (m_newerValues.contains(resolve(it.key()))) latest.values[it.key()] = it.value();
        }
        m_latest = std::move(latest);
    }
    applyValues(snapshot);
}

void MenuNavigator::applyValues(const AvatarSnapshot &snapshot)
{
    bool changed = false;
    const auto held = m_held.values();
    const auto axes = m_puppet.value("subParameters").toList();
    for (auto it = snapshot.values.cbegin(); it != snapshot.values.cend(); ++it) {
        const auto name = resolve(it.key());
        if (!m_parameters.contains(name) || m_newerValues.contains(name) || held.contains(name)) continue;
        if (m_owner && (axes.contains(name) || parameter(m_puppet) == name)) continue;
        const auto type = snapshot.types.value(it.key());
        const bool retyped = !type.isEmpty() && m_queryTypes.value(name) != type;
        if (retyped) m_queryTypes.insert(name, type);
        if (!retyped && m_values.contains(name) && m_values.value(name) == it.value()) continue;
        storeValue(name, it.value());
        changed = true;
    }
    if (changed) emit stateChanged();
}

void MenuNavigator::beginPuppet(RadialMenu *owner, const QVariantMap &item)
{
    if (m_owner) return;
    const auto subs = item.value("subParameters").toList();
    const auto type = item.value("type").toString();
    const int count = type == "fouraxis" ? 4 : type == "twoaxis" ? 2 : 1;
    bool valid = !RadialMenu::axisParameter(item).isEmpty();
    if (count > 1) {
        valid = false;
        for (int i = 0; i < count; ++i) valid |= !subs.value(i).toString().isEmpty();
    }
    if (!valid) {
        setStatus(QStringLiteral("未绑定轴参数"));
        return;
    }
    m_owner = owner;
    m_puppet = item;
    if (!subs.isEmpty() && !subs.contains(parameter(item)))
        writeValue(parameter(item), target(item));
    emit soundRequested("click");
    emit stateChanged();
}

void MenuNavigator::endPuppet()
{
    if (!m_owner) return;
    const auto item = m_puppet;
    m_owner = nullptr;
    m_puppet.clear();
    const auto subs = item.value("subParameters").toList();
    if (!item.contains("setting") && !subs.isEmpty() && !subs.contains(parameter(item))) releaseParameter(item);
    emit stateChanged();
}

void MenuNavigator::sendPuppet(const QVariantMap &item, double x, double y)
{
    const auto type = item.value("type").toString();
    const auto subs = item.value("subParameters").toList();
    if (inSettings()) {
        const auto key = item.value("setting").toString();
        const double minimum = item.value("minimum").toDouble();
        const double value = qRound((minimum + x * (1 - minimum)) * 100.) / 100.;
        if (key == "scale" && m_owner && m_owner->vrSurface) m_settings->setVrDiskScale(value);
        else if (key == "scale") m_settings->setDiskScale(qRound((.4 + .6*x)*100.)/100.);
        else if (key == "opacity") m_settings->setDiskOpacity(value);
        else if (key == "volume") m_settings->setClickVolume(value);
        return;
    }
    if (type == "radial") {
        writeValue(RadialMenu::axisParameter(item), x, true);
        setStatus(QStringLiteral("%1  %2%").arg(m_model->cleanName(item.value("name").toString()))
                      .arg(qRound(x * 100)));
    } else if (type == "twoaxis") {
        writeValue(subs.value(0).toString(), x, true, true);
        writeValue(subs.value(1).toString(), y, true, true);
    } else if (type == "fouraxis") {
        const double values[] = {y, x, -y, -x};
        for (int i = 0; i < 4; ++i)
            writeValue(subs.value(i).toString(), qMax(0., values[i]), true);
    }
    if (type != "radial") {
        setStatus(QStringLiteral("X %1%    Y %2%").arg(qRound(x * 100)).arg(qRound(y * 100)));
    }
    emit stateChanged();
}

void MenuNavigator::attachMenu(RadialMenu *menu)
{
    connect(menu, &RadialMenu::buttonPressed, this,
            [this, menu](const QVariantMap &item) { pressButton(menu, item); });
    connect(menu, &RadialMenu::buttonReleased, this, [this, menu] { releaseButton(menu); });
    connect(menu, &RadialMenu::activated, this, &MenuNavigator::activate);
    connect(menu, &RadialMenu::backClicked, this, &MenuNavigator::goBack);
    connect(menu, &RadialMenu::rootRequested, this, [this] {
        emit soundRequested("back");
        goRoot();
    });
    connect(menu, &RadialMenu::soundRequested, this, &MenuNavigator::soundRequested);
    connect(menu, &RadialMenu::puppetEntered, this,
            [this, menu](const QVariantMap &item) { beginPuppet(menu, item); });
    connect(menu, &RadialMenu::puppetExited, this, [this, menu] {
        if (m_owner == menu) {
            endPuppet();
            emit soundRequested("back");
        }
    });
    connect(menu, &RadialMenu::puppetChanged, this, [this, menu](double x, double y) {
        if (m_owner == menu) sendPuppet(m_puppet, x, y);
    });
    connect(menu, &RadialMenu::radialChanged, this, [this](const QVariantMap &item, double x) {
        if (!m_owner) sendPuppet(item, x, 0);
    });
    connect(menu, &QObject::destroyed, this, [this, menu] {
        releaseButton(menu);
        if (m_owner == menu) endPuppet();
    });
}

void MenuNavigator::applyState(RadialMenu *menu) const
{
    if (!menu) return;
    if (inSettings()) {
        const QHash<QString, double> values{
            {"scale", menu->vrSurface ? (m_settings->vrDiskScale() - .6) / .4 : (m_settings->diskScale() - .4) / .6},
            {"opacity", (m_settings->diskOpacity() - .3) / .7},
            {"volume", m_settings->clickVolume()}
        };
        menu->setStateValues(values, {}, m_puppet, m_owner == menu);
        return;
    }
    QSet<int> selected;
    const auto controls = menu->pageControls();
    for (int i = 0; i < controls.size(); ++i) {
        const auto item = controls[i].toMap();
        const auto type = item.value("type").toString();
        if ((type == "toggle" || type == "button") && isToggled(item)) selected.insert(i);
    }
    menu->setStateValues(inDemo() ? m_demoValues : m_displayValues, selected, m_puppet, m_owner == menu);
}
