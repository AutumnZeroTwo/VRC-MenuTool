#include "RadialMenu.h"
#include "MenuText.h"

#include <QFontMetrics>
#include <QHoverEvent>
#include <QPair>
#include <QVector>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QWheelEvent>
#include <QtMath>
#include <cmath>

namespace {

constexpr qreal kIconSize = 54.0;
constexpr qreal kLabelWidth = 120.0;
constexpr qreal kInnerRatio = 0.40;
constexpr int kMaxItems = 8;

/// 名字关键词 → 内置图标名，顺序敏感（先命中者生效）。
const QVector<QPair<QString, QString>> &iconRules()
{
    static const QVector<QPair<QString, QString>> rules = {
        {QStringLiteral("表情|emoji"), QStringLiteral("Emojis")},
        {QStringLiteral("afk"), QStringLiteral("AFK")},
        {QStringLiteral("设置|设定|選項|选项"), QStringLiteral("Gear")},
        {QStringLiteral("工具"), QStringLiteral("Tools")},
        {QStringLiteral("坐姿|姿势|姿勢|pose"), QStringLiteral("Pose_T")},
        {QStringLiteral("手势|手勢|動態"), QStringLiteral("HandsOnly")},
        {QStringLiteral("小地图|小地圖|地图|地圖"), QStringLiteral("Tool_Pose")},
        {QStringLiteral("传送|傳送"), QStringLiteral("SpawnRemoteUser")},
        {QStringLiteral("亮度"), QStringLiteral("HuePicker")},
        {QStringLiteral("hud"), QStringLiteral("Tool_Camera")},
        {QStringLiteral("more|下一页|下一頁|更多"), QStringLiteral("BackHome")},
        {QStringLiteral("vr"), QStringLiteral("VRMode")},
        {QStringLiteral("pc"), QStringLiteral("FullBody")},
        {QStringLiteral("手"), QStringLiteral("HandsOnly")},
        {QStringLiteral("重置|reset|恢复|恢復"), QStringLiteral("Reset")},
    };
    return rules;
}

/// 按控件名字匹配内置图标；匹配不到时子菜单用主色图标，其余用默认图标。
QString ruleIcon(const QVariantMap &control)
{
    const QString name = control.value(QStringLiteral("name")).toString().toLower();
    const auto &rules = iconRules();
    for (const auto &rule : rules) {
        const QStringList keywords = rule.first.split(QLatin1Char('|'));
        for (const QString &keyword : keywords) {
            if (!keyword.isEmpty() && name.contains(keyword)) {
                return rule.second;
            }
        }
    }
    if (!control.value(QStringLiteral("children")).toList().isEmpty()) {
        return QStringLiteral("CustomColorMain");
    }
    const auto type = control.value("type").toString();
    if (type == "radial") return QStringLiteral("Radial");
    if (type == "twoaxis") return QStringLiteral("2_Axis");
    if (type == "fouraxis") return QStringLiteral("4_Axis");
    if (type == "toggle") return QStringLiteral("Toggle");
    if (type == "button") return QStringLiteral("Tool_Click");
    return QStringLiteral("Default");
}

const QColor kRim(33, 33, 36);
const QColor kText(250, 250, 252);
const QColor kActiveText(222, 255, 244);
const QColor kGreen(0, 174, 126);
const QColor kBright(0, 231, 169);

void rings(QPainter *painter, QPointF center, qreal radius)
{
    painter->save();
    painter->setBrush(QColor(0, 86, 61, 155));
    painter->setPen(QPen(QColor(0, 182, 130, 180), radius * .065));
    for (const double factor : {1., .69, .34}) {
        painter->drawEllipse(center, radius * factor, radius * factor);
        painter->setBrush(Qt::NoBrush);
    }
    painter->restore();
}

void percent(QPainter *painter, QPointF center, double value, qreal size, double minimum)
{
    painter->save();
    QFont font;
    font.setPixelSize(qMax(10, qRound(size)));
    painter->setFont(font);
    const auto text = QString::number(qRound((minimum + value * (1 - minimum)) * 100)) + "%";
    const qreal width = painter->fontMetrics().horizontalAdvance(text) + size * .60;
    QRectF box(0, 0, width, size * 1.32);
    box.moveCenter(center);
    painter->setBrush(QColor(0, 0, 0, 185));
    painter->setPen(Qt::NoPen);
    painter->drawRoundedRect(box, size * .34, size * .34);
    painter->setPen(Qt::white);
    painter->drawText(box, Qt::AlignCenter, text);
    painter->restore();
}

void badge(QPainter *painter, QPointF origin, qreal radius, const QString &type, bool selected)
{
    if (type == "pseudo" || type.isEmpty()) return;
    painter->save();
    painter->translate(origin);
    painter->scale(radius, radius);
    painter->setPen(Qt::NoPen);
    painter->setBrush(selected ? kGreen : QColor(62, 64, 72, 248));
    painter->drawEllipse(QPointF(), 1, 1);
    painter->setPen(QPen(Qt::white, .115, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setBrush(Qt::white);
    if (type == "submenu") {
        for (double y : {-.43, 0., .43}) {
            painter->drawRoundedRect(QRectF(-.62, y - .084, .18, .168), .04, .04);
            painter->drawRoundedRect(QRectF(-.18, y - .084, .76, .168), .04, .04);
        }
    } else if (type == "button") {
        painter->setBrush(selected ? Qt::white : Qt::transparent);
        painter->drawPolygon(QPolygonF{{-.37,-.6}, {.62,0}, {-.37,.6}});
    } else if (type == "toggle") {
        painter->setBrush(Qt::NoBrush);
        painter->drawEllipse(QPointF(), .56, .56);
        if (selected) painter->drawPolyline(QPolygonF{{-.29,0}, {-.06,.24}, {.36,-.25}});
    } else if (type == "radial") {
        painter->setPen(QPen(Qt::white, .17));
        painter->drawArc(QRectF(-.58,-.58,1.16,1.16), 55*16, 300*16);
        painter->setPen(Qt::NoPen);
        painter->drawPolygon(QPolygonF{{.06,-.17}, {.62,-.17}, {.62,-.76}});
    } else {
        painter->drawEllipse(QPointF(), .14, .14);
        for (int i = 0; i < 4; ++i) {
            painter->drawLine(QPointF(0,-.35), QPointF(0,-.7));
            painter->drawPolygon(QPolygonF{{0,-.82},{-.15,-.6},{.15,-.6}});
            painter->rotate(90);
        }
    }
    painter->restore();
}

/// 构造一个固定扇区（返回 / 设置）。
QVariantMap pseudoItem(const QString &name, const QString &icon, const QString &action)
{
    QVariantMap item;
    item.insert(QStringLiteral("name"), name);
    item.insert(QStringLiteral("type"), QStringLiteral("pseudo"));
    item.insert(QStringLiteral("parameter"), QString());
    item.insert(QStringLiteral("value"), QStringLiteral("0"));
    item.insert(QStringLiteral("icon"), QString());
    item.insert(QStringLiteral("subParameters"), QVariantList());
    item.insert(QStringLiteral("pseudoIcon"), icon);
    item.insert(QStringLiteral("action"), action);
    return item;
}

} // namespace

RadialMenu::RadialMenu(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    setAcceptHoverEvents(true);
    setAntialiasing(true);
    m_backTimer.setSingleShot(true);
    m_backTimer.setInterval(600);
    m_backTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_backTimer, &QTimer::timeout, this, [this] {
        m_backInput = BackInput::None;
        m_pressed = -1;
        emit rootRequested();
    });
    m_arrowTimer.setTimerType(Qt::PreciseTimer);
    m_arrowTimer.setInterval(8);
    connect(&m_arrowTimer, &QTimer::timeout, this, [this] {
        const auto now = m_arrowClock.elapsed();
        const double seconds = qMin(50LL, now - m_lastArrowMs) / 1000.;
        m_lastArrowMs = now;
        if (seconds > 0) stepArrows(seconds);
    });
    m_scrollTimer.setInterval(60);
    connect(&m_scrollTimer, &QTimer::timeout, this, &RadialMenu::tickScroll);
    m_scrollTimer.start();
}

QString RadialMenu::title() const
{
    return m_title;
}

void RadialMenu::setTitle(const QString &title)
{
    if (m_title == title) {
        return;
    }
    m_title = title;
    emit titleChanged();
    update();
}

qreal RadialMenu::diskScale() const
{
    return m_diskScale;
}

void RadialMenu::setDiskScale(qreal value)
{
    if (qFuzzyCompare(m_diskScale, value)) {
        return;
    }
    m_diskScale = value;
    emit diskScaleChanged();
    update();
}

QString RadialMenu::statusText() const
{
    return m_statusText;
}

void RadialMenu::setStatusText(const QString &value)
{
    if (m_statusText == value) {
        return;
    }
    m_statusText = value;
    emit statusTextChanged();
    update();
}

QColor RadialMenu::diskColor() const
{
    return m_diskColor;
}

void RadialMenu::setDiskColor(const QColor &color)
{
    if (!color.isValid() || m_diskColor == color) {
        return;
    }
    m_diskColor = color;
    emit diskColorChanged();
    update();
}

QString RadialMenu::backgroundImage() const
{
    return m_backgroundImage;
}

void RadialMenu::setBackgroundImage(const QString &path)
{
    if (m_backgroundImage == path) {
        return;
    }
    m_backgroundImage = path;
    emit backgroundImageChanged();
    update();
}

void RadialMenu::setPage(const QVariantList &controls, const QString &title, bool isMain,
                         const QVariantMap &icons)
{
    stopBack(m_backInput);
    clearKeyboard();
    m_controls.clear();
    const bool waiting = isMain && controls.isEmpty();
    if (waiting)
        m_controls.append(pseudoItem(tr("导入绑定"), "Tools", "import"));
    else
        m_controls.append(pseudoItem(tr("返回"), "Back", "back"));
    if (isMain) {
        m_controls.append(pseudoItem(QStringLiteral("设置"), QStringLiteral("Gear"),
                                     QStringLiteral("settings")));
    }
    if (waiting) m_controls.append(pseudoItem(tr("离线测试"), "Tool_Click", "demo"));
    const int limit = qMin(controls.size(), kMaxItems);
    for (int i = 0; i < limit; ++i) {
        m_controls.append(controls.at(i));
    }
    setTitle(title);
    if (m_icons != icons) {
        m_scaledIcons.clear();
        m_iconCache.clear();
        m_icons = icons;
    }
    m_selected.clear();
    m_scrollPhase = 0;
    m_hover = -1;
    m_armed = -1;
    m_pressed = -1;
    update();
}

qreal RadialMenu::valueOf(const QString &parameter) const
{
    return m_values.value(parameter);
}

QVariantList RadialMenu::pageControls() const
{
    return m_controls;
}

void RadialMenu::renderTo(QPainter *painter, const QSize &size)
{
    m_renderSize = QSizeF(size);
    paint(painter);
    m_renderSize = QSizeF();
}

qreal RadialMenu::iconScale() const
{
    return m_iconScale;
}

void RadialMenu::setIconScale(qreal value)
{
    if (qFuzzyCompare(m_iconScale, value)) {
        return;
    }
    m_iconScale = value;
    m_scaledIcons.clear();
    update();
    emit iconScaleChanged();
}

qreal RadialMenu::fontScale() const
{
    return m_fontScale;
}

void RadialMenu::setFontScale(qreal value)
{
    if (qFuzzyCompare(m_fontScale, value)) {
        return;
    }
    m_fontScale = value;
    update();
    emit fontScaleChanged();
}

void RadialMenu::setHoverIndex(int index)
{
    if (m_hover == index) {
        return;
    }
    m_hover = index;
    if (index >= 0 && !inPuppet()) emit soundRequested("hover");
    update();
}

void RadialMenu::setArmedIndex(int index)
{
    if (m_armed == index) {
        return;
    }
    m_armed = index;
    emit visualFrameChanged();
    update();
}

int RadialMenu::hitTestAt(const QPointF &pos, const QSize &size) const
{
    m_renderSize = QSizeF(size);
    const int hit = hitTest(pos);
    m_renderSize = QSizeF();
    return hit;
}

void RadialMenu::setStateValues(const QHash<QString, double> &values, const QSet<int> &selected,
                                const QVariantMap &puppet, bool owner)
{
    m_values = values;
    m_selected = selected;
    if (!owner || !m_ownsPuppet) m_stickEngaged = false;
    const bool wasOpen = inPuppet();
    if (!owner || puppet != m_puppetControl) {
        stopArrows();
        m_keyPreview = false;
    }
    if (puppet != m_puppetControl) {
        m_puppetIndex = puppet.isEmpty() ? -1 : m_controls.indexOf(puppet);
        m_latched = false;
    }
    m_puppetControl = puppet;
    m_ownsPuppet = owner;
    if (wasOpen != inPuppet()) emit adjustingChanged();
    if (inPuppet()) {
        m_hover = m_armed = m_pressed = -1;
        const auto subs = puppet.value("subParameters").toList();
        const auto axis = [&](int i) { return valueOf(subs.value(i).toString()); };
        const auto type = puppet.value("type").toString();
        if (type == "radial") {
            m_puppetX = qBound(0., valueOf(axisParameter(puppet)), 1.);
        } else {
            const bool four = type == "fouraxis";
            const double x = four ? axis(1) - axis(3) : axis(0);
            const double y = four ? axis(0) - axis(2) : axis(1);
            m_puppetX = (qBound(-1., x, 1.) + 1) / 2;
            m_puppetY = (qBound(-1., y, 1.) + 1) / 2;
        }
    }
    update();
}

QSizeF RadialMenu::canvasSize() const
{
    if (m_renderSize.isValid() && !m_renderSize.isEmpty()) {
        return m_renderSize;
    }
    return QSizeF(width(), height());
}

void RadialMenu::layout(qreal &outer, qreal &inner, QPointF &center) const
{
    const QSizeF size = canvasSize();
    center = QPointF(size.width() / 2.0, size.height() / 2.0);
    outer = (qMin(size.width(), size.height()) / 2.0 - 6.0) * m_diskScale;
    // Keep the satellite on the selected spoke. Reserve space for its caption and pointer.
    if (inPuppet() && m_puppetIndex >= 0) {
        const qreal angle = 2 * M_PI * m_puppetIndex / qMax(1, int(m_controls.size()));
        const qreal horizontal = .72 * std::abs(std::sin(angle)) + .535 * 1.15;
        const qreal vertical = qMax(.72 * std::cos(angle) + .535 * 1.58,
                                   -.72 * std::cos(angle) + .535 * 1.15);
        outer = qMin(outer, qMin((size.width() / 2 - 6) / horizontal,
                                 (size.height() / 2 - 6) / vertical));
    }
    inner = outer * kInnerRatio;
}

QPainterPath RadialMenu::sectorPath(int index, int count, qreal outer, qreal inner,
                                    QPointF center) const
{
    const qreal step = 360.0 / qMax(1, count);
    const qreal start = 90.0 + step / 2.0 - index * step;
    const qreal end = start - step;
    QPainterPath path;
    const QRectF rectOuter(center.x() - outer, center.y() - outer, outer * 2.0, outer * 2.0);
    const QRectF rectInner(center.x() - inner, center.y() - inner, inner * 2.0, inner * 2.0);
    path.arcMoveTo(rectOuter, start);
    path.arcTo(rectOuter, start, -step);
    path.arcTo(rectInner, end, step);
    path.closeSubpath();
    return path;
}

int RadialMenu::hitTest(const QPointF &pos) const
{
    qreal outer = 0.0;
    qreal inner = 0.0;
    QPointF center;
    layout(outer, inner, center);
    const qreal dx = pos.x() - center.x();
    const qreal dy = pos.y() - center.y();
    const qreal distance = std::hypot(dx, dy);
    if (distance <= inner * 0.55) {
        return -2;
    }
    if (distance > outer * 1.3 || m_controls.isEmpty()) {
        return -1;
    }
    const qreal theta = qRadiansToDegrees(std::atan2(-dy, dx));
    const qreal step = 360.0 / m_controls.size();
    qreal relative = std::fmod(90.0 + step / 2.0 - theta, 360.0);
    if (relative < 0.0) {
        relative += 360.0;
    }
    return static_cast<int>(relative / step) % m_controls.size();
}

QString RadialMenu::displayName(const QVariantMap &control)
{
    return control.value("name").toString();
}

QString RadialMenu::axisParameter(const QVariantMap &control)
{
    // Older packs sometimes specify only a single radial parameter.
    const auto subs = control.value("subParameters").toList();
    return subs.isEmpty() ? control.value("parameter").toString() : subs.first().toString();
}

QPixmap RadialMenu::builtinIcon(const QString &name)
{
    const QString key = QStringLiteral("builtin:") + name;
    if (!m_iconCache.contains(key)) {
        m_iconCache.insert(key, QPixmap(QStringLiteral(":/icons/%1.png").arg(name)));
    }
    return m_iconCache.value(key);
}

QPixmap RadialMenu::iconFor(const QVariantMap &control)
{
    const int target = qMax(1, qRound(kIconSize * m_iconScale));
    if (control.contains("memoryIndex")) {
        const auto number = QString::number(control.value("memoryIndex").toInt() + 1);
        const bool filled = control.value("filled").toBool();
        const auto key = QString("memory:%1:%2:%3").arg(number).arg(filled).arg(target);
        if (!m_scaledIcons.contains(key)) {
            QPixmap icon(target, target);
            icon.fill(Qt::transparent);
            QPainter p(&icon);
            p.setRenderHint(QPainter::Antialiasing);
            const auto tint = filled ? QColor("#52e6ba") : QColor("#dadce3");
            p.setPen(QPen(tint, target * .045));
            p.setBrush(filled ? QColor("#145243") : QColor("#363741"));
            p.drawRoundedRect(QRectF(target*.08, target*.08, target*.84, target*.84), target*.21, target*.21);
            QFont font;
            font.setPixelSize(qMax(1, qRound(target * .56)));
            font.setBold(true);
            p.setFont(font);
            p.drawText(icon.rect(), Qt::AlignCenter, number);
            p.end();
            m_scaledIcons.insert(key, icon);
        }
        return m_scaledIcons.value(key);
    }
    const QString pseudo = control.value(QStringLiteral("pseudoIcon")).toString();
    const QString guid = control.value(QStringLiteral("icon")).toString();

    QString key;
    QPixmap base;
    const auto image = control.value("appImage").toString();
    if (!image.isEmpty()) {
        key = "launcher:" + QString::number(qHash(image));
        if (!m_iconCache.contains(key)) {
            base.loadFromData(QByteArray::fromBase64(image.section(',', 1).toLatin1()), "PNG");
            m_iconCache.insert(key, base);
        }
        base = m_iconCache.value(key);
    } else if (!pseudo.isEmpty()) {
        key = QStringLiteral("p:") + pseudo;
        base = builtinIcon(pseudo);
    } else if (!guid.isEmpty()) {
        key = QStringLiteral("g:") + guid;
        if (m_iconCache.contains(guid)) {
            base = m_iconCache.value(guid);
        } else {
            base.loadFromData(m_icons.value(guid).toByteArray());
            m_iconCache.insert(guid, base);
        }
    }
    if (base.isNull()) {
        const QString rule = ruleIcon(control);
        key = QStringLiteral("b:") + rule;
        base = builtinIcon(rule);
    }
    if (base.isNull()) {
        return base;
    }

    const QString cacheKey = key + QLatin1Char('@') + QString::number(target);
    const auto cached = m_scaledIcons.constFind(cacheKey);
    if (cached != m_scaledIcons.constEnd()) {
        return cached.value();
    }
    const QPixmap scaled =
        base.scaled(target, target, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    m_scaledIcons.insert(cacheKey, scaled);
    return scaled;
}

void RadialMenu::paint(QPainter *painter)
{
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
    m_overflow = false;
    drawBackgroundImage(painter);
    drawSectors(painter);
    drawLabels(painter);
    drawHub(painter);
    if (inPuppet()) {
        qreal outer, inner;
        QPointF center;
        layout(outer, inner, center);
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(6, 6, 24, 105));
        painter->drawEllipse(center, outer, outer);
        drawPuppet(painter);
    }
}

void RadialMenu::drawSectors(QPainter *painter)
{
    qreal outer, inner;
    QPointF center;
    layout(outer, inner, center);
    const int count = m_controls.size();
    for (int i = 0; i < count; ++i) {
        const bool highlighted = i == m_armed || i == m_pressed || (m_armed < 0 && i == m_hover) || i == m_puppetIndex;
        QRadialGradient gradient(center, outer);
        if (highlighted) {
            gradient.setColorAt(kInnerRatio, QColor(9, 52, 42, 235));
            gradient.setColorAt(1., i == m_armed || i == m_pressed ? kBright : kGreen);
        } else {
            QColor base = m_diskColor;
            base.setAlpha(m_backgroundImage.isEmpty() ? 250 : 185);
            gradient.setColorAt(kInnerRatio, base.lighter(135));
            gradient.setColorAt(1., base.darker(126));
        }
        painter->setBrush(gradient);
        painter->setPen(QPen(kRim, 2));
        painter->drawPath(sectorPath(i, count, outer, inner, center));
    }
}

void RadialMenu::drawLabels(QPainter *painter)
{
    qreal outer = 0.0;
    qreal inner = 0.0;
    QPointF center;
    layout(outer, inner, center);
    const int count = m_controls.size();
    if (count == 0) {
        return;
    }
    const qreal step = 360.0 / count;
    const qreal midRadius = (outer + inner) / 2.0;
    const qreal chord = 2 * midRadius * std::sin(M_PI / qMax(count, 3));
    if (chord <= 0) return;
    // Keep labels and icons in the same proportion on desktop and VR canvases.
    const auto size = canvasSize();
    const qreal units = (qMin(size.width(), size.height()) - 12.) / (referenceSize - 12.)
                        * (vrSurface ? 1. : m_diskScale);
    const qreal iconSize = std::min({kIconSize * m_iconScale * units, chord * .69, (outer - inner) * .60});
    const qreal fontScale = qMin(m_fontScale * units, chord / 78.0);
    const qreal labelWidth = qMin(count <= 5 ? outer * .65 : kLabelWidth * units, chord * .82);

    for (int index = 0; index < count; ++index) {
        const QVariantMap control = m_controls.at(index).toMap();
        const qreal angle = qDegreesToRadians(90.0 - index * step);
        const qreal iconX = center.x() + midRadius * std::cos(angle);
        const qreal iconY = center.y() - midRadius * std::sin(angle) - 15 * fontScale;
        const QPixmap pixmap = iconFor(control);
        if (!pixmap.isNull()) {
            painter->drawPixmap(QRectF(iconX - iconSize / 2.0, iconY - iconSize / 2.0, iconSize,
                                       iconSize),
                                pixmap, QRectF(pixmap.rect()));
        }

        const bool selected = m_selected.contains(index);
        const bool focused = index == m_hover || index == m_armed;
        QFont font;
        font.setPointSizeF(10.0 * fontScale);
        font.setBold(focused || selected);
        painter->setFont(font);
        painter->setPen(selected ? kActiveText : kText);
        auto label = MenuText::parse(displayName(control), font.pointSizeF());
        const auto type = control.value("type").toString();
        const auto key = axisParameter(control);
        badge(painter, QPointF(iconX + iconSize * .34, iconY + iconSize * .32),
              iconSize * .235, type, selected);
        if (type == "radial" && m_values.contains(key))
            percent(painter, {iconX, iconY}, valueOf(key), iconSize * .29, minimumFor(control));
        const qreal textY = iconY + iconSize / 2.0 + 12.0 * fontScale;
        const qreal height = 30 * fontScale;
        const QRectF box(iconX - labelWidth / 2, textY - height / 2, labelWidth, height);
        m_overflow |= label.draw(painter, box, m_scrollPhase);
        if (m_keyboard && shortcut(index) >= 0) {
            painter->save();
            const auto pos = center + (inner + (outer - inner)*.88) * QPointF(std::cos(angle), -std::sin(angle));
            const qreal r = qBound(8., outer*.048, 16.);
            const bool armed = index == m_armed;
            painter->setBrush(armed ? kBright : QColor("#101b24"));
            painter->setPen(QPen(kBright,1.3));
            painter->drawEllipse(pos,r,r);
            font.setPixelSize(qRound(r*1.35));
            font.setBold(true);
            painter->setFont(font);
            painter->setPen(armed ? Qt::black : Qt::white);
            painter->drawText(QRectF(pos.x()-r,pos.y()-r,2*r,2*r),Qt::AlignCenter,QString::number(shortcut(index)));
            painter->restore();
        }

    }
}

void RadialMenu::drawBackgroundImage(QPainter *painter)
{
    if (m_backgroundImage.isEmpty()) {
        return;
    }
    if (m_backgroundCachePath != m_backgroundImage) {
        m_backgroundCache = QPixmap(m_backgroundImage);
        m_backgroundCachePath = m_backgroundImage;
    }
    if (m_backgroundCache.isNull()) {
        return;
    }
    qreal outer = 0.0;
    qreal inner = 0.0;
    QPointF center;
    layout(outer, inner, center);
    const qreal radius = outer - 3.0;
    if (radius <= 1.0) {
        return;
    }
    const QRectF target(center.x() - radius, center.y() - radius, radius * 2.0, radius * 2.0);
    const QSizeF imageSize = m_backgroundCache.size();
    if (imageSize.isEmpty()) {
        return;
    }
    const qreal scale = qMax(target.width() / imageSize.width(),
                             target.height() / imageSize.height());
    const QRectF source((imageSize.width() - target.width() / scale) / 2.0,
                        (imageSize.height() - target.height() / scale) / 2.0,
                        target.width() / scale, target.height() / scale);
    QPainterPath clip;
    clip.addEllipse(center, radius, radius);
    painter->save();
    painter->setClipPath(clip);
    painter->drawPixmap(target, m_backgroundCache, source);
    painter->restore();
}

void RadialMenu::drawHub(QPainter *painter)
{
    qreal outer, inner;
    QPointF center;
    layout(outer, inner, center);
    painter->setBrush(m_diskColor.lighter(120));
    painter->setPen(QPen(kRim, 3));
    painter->drawEllipse(center, inner, inner);
    const auto delta = m_cursorValid ? m_cursorPos - center : QPointF();
    const auto distance = std::hypot(delta.x(), delta.y());
    const qreal extent = qMin(1., distance / qMax(1., outer * .72));
    const auto direction = distance > 0 ? delta / distance : QPointF();
    rings(painter, center + direction * (extent * inner * .82), inner * (.52 - extent * .14));

    const QString title = m_title;
    QFont font;
    font.setPixelSize(qMax(11, qRound(inner * .18)));
    font.setBold(true);
    painter->setFont(font);
    painter->setPen(QColor(255, 255, 255, 205));
    const QRectF box(center.x() - .83 * inner, center.y() - .22 * inner, inner * 1.66, inner * .44);
    m_overflow |= MenuText::parse(title, font.pixelSize() * .75).draw(painter, box, m_scrollPhase);
    QString hint;
    const auto focus = m_controls.value(m_armed >= 0 ? m_armed : m_hover).toMap();
    if (focus.value("type") == "button" && !m_renderSize.isEmpty()) hint = QStringLiteral("按住扳机");
    if (!focus.isEmpty()) {
        const auto type = focus.value("type").toString();
        if ((type == "radial" && axisParameter(focus).isEmpty())
            || ((type == "toggle" || type == "button") && focus.value("parameter").toString().isEmpty()
                && focus.value("action").isNull()))
            hint = QStringLiteral("未绑定参数");
    }
    if (m_statusText.contains("失败")) hint = m_statusText;
    const auto memoryHint = m_controls.value(1).toMap().value("memoryHint").toString();
    if (!memoryHint.isEmpty()) hint = memoryHint;
    if (!hint.isEmpty()) {
        font.setPixelSize(qMax(10, qRound(inner * .11)));
        painter->setFont(font);
        painter->drawText(box.translated(0, inner * .41), Qt::AlignCenter, hint);
    }
}

QPointF RadialMenu::puppetCenter(qreal &radius) const
{
    qreal outer, inner;
    QPointF center;
    layout(outer, inner, center);
    const double angle = 2 * M_PI * m_puppetIndex / qMax(1, int(m_controls.size()));
    radius = qMax(1., outer * .535);
    if (m_puppetIndex >= 0) center += QPointF(std::sin(angle), -std::cos(angle)) * (outer * .72);
    const auto size = canvasSize();
    // Leave room for the tip and the two-line caption on small desktop and VR canvases.
    center.setX(qBound(radius * 1.15, center.x(), size.width() - radius * 1.15));
    center.setY(qBound(radius * 1.56, center.y(), size.height() - radius * 1.15));
    return center;
}

void RadialMenu::drawPuppet(QPainter *painter)
{
    qreal r;
    const auto center = puppetCenter(r);
    const bool radial = m_puppetControl.value("type") == "radial";
    const auto title = displayName(m_puppetControl);
    painter->save();
    painter->translate(center);
    const QRectF caption(-.94*r, -1.53*r, 1.88*r, .48*r);
    painter->setBrush(QColor(5,5,6,250));
    painter->setPen(QPen(kRim, 2));
    painter->drawRoundedRect(caption, .1*r, .1*r);
    QFont font;
    font.setPixelSize(qRound(.19*r));
    painter->setFont(font);
    painter->setPen(Qt::white);
    const bool named = !MenuText::parse(title, 12).text.trimmed().isEmpty();
    if (named) {
        m_overflow |= MenuText::parse(title, r * .14).draw(painter, QRectF(-.88*r,-1.52*r,1.76*r,.31*r), m_scrollPhase);
    }
    font.setPixelSize(qRound(.092*r));
    painter->setFont(font);
    const QString hint = !m_ownsPuppet ? QStringLiteral("另一端正在调节")
                         : !m_renderSize.isEmpty() ? QStringLiteral("按下扳机键关闭")
                         : m_keyPreview ? QStringLiteral("方向键微调 · 回车应用 · 0取消")
                         : m_keyboard && m_latched ? QStringLiteral("方向键微调 · 点击关闭")
                         : m_latched ? QStringLiteral("再次点击关闭") : QStringLiteral("拖动调节 · 单击保持");
    painter->drawText(QRectF(-.92*r, (named ? -1.23 : -1.38)*r, 1.84*r, .17*r), Qt::AlignCenter, hint);

    const QRectF disk(-r,-r,2*r,2*r);
    painter->setBrush(QColor(15,15,16));
    painter->setPen(QPen(kRim, 3));
    painter->drawEllipse(disk);
    const auto axis = m_keyPreview ? QPointF(m_pendingAxis.x(), -m_pendingAxis.y())
                                   : QPointF(2*m_puppetX-1, 1-2*m_puppetY);
    const double fraction = m_keyPreview ? m_pendingAxis.x() : m_puppetX;
    if (radial) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(5,163,119));
        painter->drawPie(disk, 90*16, -qRound(fraction*360*16));
        painter->save();
        painter->rotate(fraction * 360);
        painter->setBrush(QColor(0,200,144));
        painter->setPen(QPen(kBright, r * .024, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->drawPolygon(QPolygonF{{0,-.80*r},{-.17*r,-1.11*r},{.17*r,-1.11*r}});
        painter->restore();
    } else {
        const auto labels = m_puppetControl.value("subLabels").toList();
        const double strengths[] = {-axis.y(), axis.x(), axis.y(), -axis.x()};
        for (int i = 0; i < 4; ++i) {
            painter->setBrush(QColor(0, 175, 125, qRound(220*qMax(0., strengths[i]))));
            painter->setPen(QPen(kRim, 2));
            painter->drawPie(disk, 45*16, 90*16);
            painter->setPen(Qt::NoPen);
            painter->setBrush(Qt::white);
            painter->drawPolygon(QPolygonF{{0,-.86*r},{-.155*r,-.59*r},{.155*r,-.59*r}});
            painter->rotate(90);
        }
        for (int i = 0; i < 4; ++i) {
            const auto label = labels.value(i).toString();
            if (label.isEmpty()) continue;
            const auto pos = QPointF(std::sin(i*M_PI/2),-std::cos(i*M_PI/2)) * (.73*r);
            QRectF box(-.32*r,-.075*r,.64*r,.15*r);
            box.translate(pos);
            painter->setBrush(QColor(0,0,0,185));
            painter->setPen(Qt::NoPen);
            painter->drawRoundedRect(box,6,6);
            painter->setPen(Qt::white);
            m_overflow |= MenuText::parse(label, r*.07).draw(painter,box,m_scrollPhase);
        }
    }
    painter->setPen(QPen(QColor(36,36,38),3));
    painter->setBrush(QColor(59,63,70));
    const qreal hub = radial ? .50*r : .42*r;
    painter->drawEllipse(QPointF(),hub,hub);
    QPointF handle = axis * (.52*r);
    if (radial) {
        handle = {};
        if (m_keyPreview) {
            const double angle = fraction * 2 * M_PI;
            handle = QPointF(std::sin(angle), -std::cos(angle)) * (.55*r);
        } else if (m_ownsPuppet && m_cursorValid) {
            const auto origin = m_renderSize.isEmpty() ? center : QPointF(canvasSize().width()/2, canvasSize().height()/2);
            const auto offset = m_cursorPos - origin;
            const auto length = std::hypot(offset.x(), offset.y());
            if (length > 1 && (m_dragging || m_stickEngaged)) handle = offset * qMin(1., .45*r / length);
        }
    }
    rings(painter, handle, .29*r);
    if (radial) percent(painter, QPointF(), fraction, r*.28, minimumFor(m_puppetControl));
    painter->restore();
}

void RadialMenu::tickScroll()
{
    if (!m_overflow) return;
    m_scrollPhase += 2.0;
    emit visualFrameChanged();
    update();
}

void RadialMenu::enterPuppet(const QVariantMap &control)
{
    m_dragging = false;
    emit puppetEntered(control);
}

void RadialMenu::updatePuppet(const QPointF &pos)
{
    if (m_keyPreview || !m_ownsPuppet) return;
    if (!m_dragging && (pos - m_pressPos).manhattanLength() < 5) return;
    qreal radius;
    const auto center = puppetCenter(radius);
    const auto delta = (pos - center) / qMax(1., radius * .8);
    m_cursorPos = pos;
    moveAxis(delta.x(), -delta.y());
    m_dragging = true;
}

void RadialMenu::moveStick(qreal x, qreal y)
{
    if (!m_ownsPuppet) return;
    // Entering a control leaves its last value intact until the first deliberate movement.
    if (std::hypot(x, y) < .15) {
        if (m_stickEngaged) moveAxis(0, 0);
        m_stickEngaged = false;
    } else {
        m_stickEngaged = true;
        moveAxis(x, y);
        m_dragging = true;
    }
}

void RadialMenu::moveAxis(qreal x, qreal y)
{
    const double length = std::hypot(x, y);
    const auto type = m_puppetControl.value("type").toString();
    if (type == "radial") {
        if (length < .15) return;
        const double angle = std::atan2(x, y) / (2 * M_PI);
        double value = angle < 0 ? angle + 1 : angle;
        // Stop at the 12 o'clock seam instead of wrapping from 99% to 0%.
        if (value < .08 && m_puppetX > .92 && m_dragging) value = 1;
        else if (value > .92 && m_puppetX < .08 && m_dragging) value = 0;
        if (std::abs(value - m_puppetX) < .001) { update(); return; }
        emit puppetChanged(value, 0);
        return;
    }
    if (type == "fouraxis" && length > 1) {
        x /= length;
        y /= length;
    }
    x = qBound(-1., x, 1.);
    y = qBound(-1., y, 1.);
    if (std::abs(x - (2 * m_puppetX - 1)) < .001
        && std::abs(y - (2 * m_puppetY - 1)) < .001) return;
    emit puppetChanged(x, y);
}

void RadialMenu::exitPuppet()
{
    if (m_ownsPuppet) emit puppetExited();
    m_pressed = -1;
    update();
}

void RadialMenu::observePointer(const QPointF &pos, Qt::MouseButtons buttons, Qt::MouseButtons previous)
{
    // Only call the item's handlers. Never send an OS click or start a system move.
    const int hit = hitTest(pos);
    if (hit != -1 || m_buttonDown || m_pressed >= 0 || m_ownsPuppet) {
        trackPointer(pos);
    } else if (m_cursorValid) {
        hoverLeaveEvent(nullptr);
    }
    const auto down = buttons & ~previous;
    if (hit != -1 && (down & Qt::RightButton)) {
        QMouseEvent right(QEvent::MouseButtonPress, pos, pos, Qt::RightButton, buttons, Qt::NoModifier);
        mousePressEvent(&right);
    } else if ((hit >= 0 || m_ownsPuppet) && (down & Qt::LeftButton)) {
        QMouseEvent left(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
        mousePressEvent(&left);
    }
    if ((previous & ~buttons & Qt::LeftButton) && (m_pressed >= 0 || m_buttonDown || m_ownsPuppet)) {
        QMouseEvent up(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
        mouseReleaseEvent(&up);
    }
}

void RadialMenu::finishWindowDrag()
{
    if (!m_movingWindow) return;
    m_movingWindow = false;
    if (window() && window()->mouseGrabberItem() == this) ungrabMouse();
    m_cursorValid = false;
    setHoverIndex(-1);
    update();
}

void RadialMenu::cancelInput()
{
    stopBack(m_backInput);
    clearKeyboard();
    m_movingWindow = false;
    m_dragging = m_latched = false;
    m_pressed = m_hover = -1;
    m_cursorValid = false;
    if (m_buttonDown) {
        m_buttonDown = false;
        emit buttonReleased();
    }
    exitPuppet();
}

void RadialMenu::mouseUngrabEvent()
{
    if (!m_latched) cancelInput();
}

double RadialMenu::minimumFor(const QVariantMap &control) const
{
    return !vrSurface && control.value("setting") == "scale" ? .4 : control.value("minimum").toDouble();
}

int RadialMenu::shortcut(int index) const
{
    const auto action = m_controls.at(index).toMap().value("action").toString();
    if (action == "back") return 0;
    if (action == "settings") return 9;
    if (action == "import") return 1;
    if (action == "demo") return 2;
    const int first = m_controls.value(1).toMap().value("action") == "settings" ? 2 : 1;
    const int n = index - first + 1;
    return n >= 1 && n <= 8 ? n : -1;
}

void RadialMenu::stopArrows()
{
    m_arrowTimer.stop();
    for (auto &held : m_arrows) held = false;
}

void RadialMenu::stepArrows(double seconds)
{
    const auto type = m_puppetControl.value("type").toString();
    const int dx = m_arrows[2] - m_arrows[0];
    const int dy = m_arrows[1] - m_arrows[3];
    if (type == "radial") {
        const double range = 1 - minimumFor(m_puppetControl);
        if (range <= 0) return;
        // Preserve fine taps, then accelerate to 90 percentage points per second.
        const double speed = qBound(0., (m_lastArrowMs - 60.) / 140., 1.) * .9;
        const double step = seconds == 0 ? .01 : seconds * speed;
        const double start = m_keyPreview ? m_pendingAxis.x() : m_puppetX;
        m_pendingAxis = QPointF(qBound(0., start + qBound(-1, dx + dy, 1)*step/range, 1.), 0);
    } else {
        if (!m_keyPreview) m_pendingAxis = QPointF(2*m_puppetX-1, 2*m_puppetY-1);
        const double step = seconds == 0 ? .05 : seconds * 2.8;
        m_pendingAxis += QPointF(dx, dy) * (step / qMax(1., std::hypot(dx, dy)));
        const double length = std::hypot(m_pendingAxis.x(), m_pendingAxis.y());
        if (type == "fouraxis" && length > 1) m_pendingAxis /= length;
        m_pendingAxis.setX(qBound(-1., m_pendingAxis.x(), 1.));
        m_pendingAxis.setY(qBound(-1., m_pendingAxis.y(), 1.));
    }
    m_keyPreview = true;
    update();
}

void RadialMenu::startBack(BackInput source)
{
    if (source == m_backInput) return;
    m_backInput = source;
    m_backTimer.start();
}

void RadialMenu::stopBack(BackInput source, bool activate)
{
    if (source != m_backInput || source == BackInput::None) return;
    m_backTimer.stop();
    m_backInput = BackInput::None;
    if (activate) emit backClicked();
}

void RadialMenu::clearKeyboard()
{
    if (vrSurface) return;
    stopArrows();
    if (m_keyPreview) { m_keyPreview = false; update(); }
    setArmedIndex(-1);
    stopBack(BackInput::Zero);
    if (m_keyButton >= 0) {
        m_keyButton = -1;
        emit buttonReleased();
    }
}

void RadialMenu::setKeyboardMenu(bool enabled)
{
    if (m_keyboard == enabled || vrSurface) return;
    m_keyboard = enabled;
    if (!enabled) clearKeyboard();
    emit keyboardChanged();
    update();
}

void RadialMenu::menuKey(int number, bool down)
{
    if (!m_keyboard || vrSurface) return;
    if (!down) {
        if (number >= 11 && number <= 14) {
            m_arrows[number - 11] = false;
            if (!m_arrows[0] && !m_arrows[1] && !m_arrows[2] && !m_arrows[3])
                stopArrows();
        }
        if (number == 0) stopBack(BackInput::Zero, m_quickSelect);
        if (number == m_keyButton) clearKeyboard();
        return;
    }
    if (m_keyButton >= 0 || m_buttonDown || m_movingWindow || m_pressed >= 0) return;
    if (inPuppet()) {
        if (!m_ownsPuppet) return;
        if (number == 10 || number == 0) {
            stopArrows();
            if (number == 10 && m_keyPreview)
                emit puppetChanged(m_pendingAxis.x(), m_pendingAxis.y());
            exitPuppet();
            return;
        }
        if (number < 11 || number > 14 || !m_latched) return;
        if (m_arrows[number - 11]) return;
        m_arrows[number - 11] = true;
        if (!m_arrowTimer.isActive()) {
            m_arrowClock.start();
            m_lastArrowMs = 0;
            stepArrows(0);
            m_arrowTimer.start();
        } else if (m_puppetControl.value("type") != "radial") {
            // Apply the second axis immediately, even for a very short chord.
            stepArrows(.008);
        }
        return;
    }
    if (number > 10) return;
    if (number != 10) {
        int selected = -1;
        for (int i=0; i<m_controls.size(); ++i)
            if (shortcut(i) == number) { selected = i; break; }
        stopBack(BackInput::Zero);
        setArmedIndex(selected);
        if (number == 0 && selected >= 0) startBack(BackInput::Zero);
        if (!m_quickSelect || number == 0) return;
    }
    if (m_armed < 0 || m_armed >= m_controls.size()) return;
    const auto item = m_controls.at(m_armed).toMap();
    const auto action = item.value("action").toString();
    const auto type = item.value("type").toString();
    setArmedIndex(-1);
    if (action == "back") emit backClicked();
    else if (action == "settings") emit settingsClicked();
    else if (type == "button") {
        m_keyButton = number;
        emit buttonPressed(item);
    } else if (type == "radial" || type == "twoaxis" || type == "fouraxis") {
        enterPuppet(item);
        m_latched = m_ownsPuppet;
    } else emit activated(item);
}

void RadialMenu::mousePressEvent(QMouseEvent *event)
{
    clearKeyboard();
    if (event->button() == Qt::RightButton) {
        m_pressed = -1;
        emit backClicked();
        return;
    }
    if (event->button() != Qt::LeftButton) return;
    if (inPuppet()) {
        if (m_latched) exitPuppet();
        return;
    }
    m_pressPos = event->position();
    const int hit = hitTest(m_pressPos);
    if (hit == -2) {
        // Keep the normal Qt press/release sequence. A system move runs a
        // nested Windows loop which can swallow the release or Alt transition.
        if (auto *w = window()) {
            m_windowDragOffset = event->globalPosition().toPoint() - w->position();
            m_movingWindow = true;
        }
        return;
    }
    if (hit < 0) return;
    const auto control = m_controls.at(hit).toMap();
    const auto type = control.value("type").toString();
    if (type == "radial" || type == "twoaxis" || type == "fouraxis") {
        enterPuppet(control);
        return;
    }
    m_pressed = hit;
    if (control.value("action") == "back") startBack(BackInput::Mouse);
    if (type == "button") {
        m_buttonDown = true;
        emit buttonPressed(control);
    }
    update();
}

void RadialMenu::mouseMoveEvent(QMouseEvent *event)
{
    if (window() && window()->flags().testFlag(Qt::WindowTransparentForInput)) return;
    if (m_movingWindow) {
        if (window() && (event->buttons() & Qt::LeftButton))
            window()->setPosition(event->globalPosition().toPoint() - m_windowDragOffset);
        else
            finishWindowDrag();
        return;
    }
    trackPointer(event->position());
}

void RadialMenu::trackPointer(const QPointF &pos)
{
    m_cursorPos = pos;
    m_cursorValid = true;
    if (inPuppet()) {
        updatePuppet(m_cursorPos);
        return;
    }
    if (m_backInput == BackInput::Mouse && hitTest(m_cursorPos) != m_pressed) stopBack(BackInput::Mouse);
    setHoverIndex(qMax(-1, hitTest(m_cursorPos)));
    update();
}

void RadialMenu::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) return;
    if (m_movingWindow) {
        m_movingWindow = false;
        return;
    }
    if (m_buttonDown) {
        m_buttonDown = false;
        m_pressed = -1;
        emit buttonReleased();
        update();
        return;
    }
    if (m_ownsPuppet) {
        if (m_dragging) exitPuppet();
        else {
            m_latched = true;
            update();
        }
        return;
    }
    const int hit = hitTest(event->position());
    stopBack(BackInput::Mouse);
    const int pressed = m_pressed;
    m_pressed = -1;
    update();
    if (pressed < 0 || pressed != hit || pressed >= m_controls.size()) return;
    const auto control = m_controls.at(pressed).toMap();
    const auto action = control.value("action").toString();
    if (action == "back") emit backClicked();
    else if (action == "settings") {
        qInfo() << "[input] desktop settings activated";
        emit settingsClicked();
    }
    else if (control.value("type") != "button") emit activated(control);
}

void RadialMenu::wheelEvent(QWheelEvent *event)
{
    const int hit = hitTest(event->position());
    if (m_keyPreview || (inPuppet() && !m_latched) || (!m_latched && hit < 0) || !event->angleDelta().y()) {
        event->ignore();
        return;
    }
    const auto control = m_latched ? m_puppetControl : m_controls.at(hit).toMap();
    const QString parameter = axisParameter(control);
    if (control.value("type") != "radial" || parameter.isEmpty()) {
        event->ignore();
        return;
    }
    const qreal step = event->modifiers().testFlag(Qt::ShiftModifier) ? .01 : .05;
    const double value = qBound(0., valueOf(parameter) + step * event->angleDelta().y() / 120., 1.);
    if (value != valueOf(parameter)) {
        if (m_latched) emit puppetChanged(value, 0);
        else emit radialChanged(control, value);
        emit soundRequested("tick");
    }
    event->accept();
}

void RadialMenu::hoverMoveEvent(QHoverEvent *event)
{
    // Qt Quick can replay the last native hover on later render frames.
    // In pass-through mode the raw pointer owns both the hub and sector.
    if (window() && window()->flags().testFlag(Qt::WindowTransparentForInput)) return;
    if (inPuppet()) {
        if (m_latched) updatePuppet(event->position());
        return;
    }
    m_cursorPos = event->position();
    m_cursorValid = true;
    if (m_backInput == BackInput::Mouse && hitTest(m_cursorPos) != m_pressed) stopBack(BackInput::Mouse);
    setHoverIndex(qMax(-1, hitTest(m_cursorPos)));
    update();
}

void RadialMenu::hoverLeaveEvent(QHoverEvent *event)
{
    // A delayed Qt leave must not erase a newer background hover.
    if (event && window() && window()->flags().testFlag(Qt::WindowTransparentForInput)) return;
    m_hover = -1;
    m_cursorValid = false;
    update();
}
