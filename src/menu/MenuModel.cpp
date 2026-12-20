#include "storage/MenuPackage.h"
#include "MenuModel.h"

#include <QUuid>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace {

/// 去掉富文本标签与换行符。
QString cleaned(const QString &text)
{
    static const QRegularExpression tag(QStringLiteral("<[^<>]*>"));
    QString out = text;
    out.remove(tag);
    out.replace(QLatin1Char('\n'), QLatin1Char(' '));
    return out.trimmed();
}

/// 把 JSON 控件数组转成 QML 友好的 QVariantList。
QVariantList convertControls(const QJsonArray &controls)
{
    QVariantList list;
    for (const QJsonValue &value : controls) {
        const QJsonObject object = value.toObject();
        QVariantMap item;
        item.insert(QStringLiteral("name"), object.value(QStringLiteral("name")).toString());
        item.insert(QStringLiteral("type"), object.value(QStringLiteral("type")).toString());
        item.insert(QStringLiteral("parameter"), object.value(QStringLiteral("parameter")).toString());
        const auto rawValue = object.value(QStringLiteral("value"));
        const auto setting = rawValue.isBool() ? QString::number(int(rawValue.toBool()))
                                               : rawValue.toVariant().toString();
        item.insert(QStringLiteral("value"), setting.isEmpty() ? QStringLiteral("1") : setting);
        item.insert(QStringLiteral("icon"), object.value(QStringLiteral("icon")).toString());

        QVariantList subParameters;
        const QJsonArray subs = object.value(QStringLiteral("sub_parameters")).toArray();
        for (const QJsonValue &sub : subs) {
            subParameters.append(sub.toString());
        }
        item.insert(QStringLiteral("subParameters"), subParameters);

        QVariantList subLabels;
        const QJsonArray labelArray = object.value(QStringLiteral("sub_labels")).toArray();
        for (const QJsonValue &label : labelArray) {
            subLabels.append(label.toString());
        }
        item.insert(QStringLiteral("subLabels"), subLabels);

        const QJsonObject sub = object.value(QStringLiteral("sub")).toObject();
        if (!sub.isEmpty()) {
            item.insert(QStringLiteral("children"),
                        convertControls(sub.value(QStringLiteral("controls")).toArray()));
            item.insert(QStringLiteral("subName"),
                        cleaned(sub.value(QStringLiteral("name")).toString()));
        }
        list.append(item);
    }
    return list;
}

} // namespace

MenuModel::MenuModel(QObject *parent)
    : QObject(parent)
{
}

QVariantList MenuModel::rootControls() const
{
    return m_rootControls;
}

QString MenuModel::title() const
{
    return m_title;
}

int MenuModel::parameterCount() const
{
    return m_paramTypes.size();
}

QVariantMap MenuModel::icons() const
{
    return m_icons;
}

bool MenuModel::load(const QString &path)
{
    return loadPackage(readPackage(path));
}

QString MenuModel::normalizedBlueprint(const QString &id)
{
    static const QRegularExpression pattern(
        "^avtr_[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$");
    const auto value = id.trimmed().toLower();
    if (!pattern.match(value).hasMatch() || QUuid(value.mid(5)).isNull()) return {};
    return value;
}

bool MenuModel::loadPackage(const QByteArray &bytes)
{
    MenuPackage pack;
    if (!pack.decode(bytes)) return false;
    const auto document = QJsonDocument::fromJson(pack.menu);
    if (!document.isObject()) return false;

    const QJsonObject root = document.object();
    if (!root.value("controls").isArray()) return false;
    const auto entries = root.value("controls").toArray();
    for (const auto &entry : entries)
        if (!entry.isObject() || !entry.toObject().value("type").isString()) return false;
    emit aboutToLoad();
    m_blueprint = normalizedBlueprint(root.value("blueprintId").toString());
    m_title = root.value(QStringLiteral("name")).toString();

    m_rootControls = convertControls(root.value(QStringLiteral("controls")).toArray());

    m_paramTypes = QJsonDocument::fromJson(pack.types).object().toVariantMap();
    m_icons = std::move(pack.icons);

    emit modelChanged();
    return true;
}

void MenuModel::replaceWith(MenuModel &candidate)
{
    emit aboutToLoad();
    m_rootControls = std::move(candidate.m_rootControls);
    m_paramTypes = std::move(candidate.m_paramTypes);
    m_icons = std::move(candidate.m_icons);
    m_title = std::move(candidate.m_title);
    m_blueprint = std::move(candidate.m_blueprint);
    emit modelChanged();
}

void MenuModel::clear(const QString &title)
{
    MenuModel empty;
    empty.m_title = title;
    replaceWith(empty);
}

QString MenuModel::paramType(const QString &name) const
{
    return m_paramTypes.value(name).toString().trimmed().toLower();
}

QString MenuModel::cleanName(const QString &name) const
{
    return cleaned(name);
}
