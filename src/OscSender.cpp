#include "OscSender.h"

#include <QByteArray>
#include <QtEndian>
#include <QDir>
#include <QDateTime>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace {

/// 把 OSC 字符串补齐到 4 字节对齐。
QByteArray padded(const QByteArray &data)
{
    QByteArray out = data;
    out.append('\0');
    while (out.size() % 4 != 0) {
        out.append('\0');
    }
    return out;
}

} // namespace

OscSender::OscSender(QObject *parent)
    : QObject(parent)
    , m_address(QHostAddress::LocalHost)
{
}

QString OscSender::target() const
{
    return QStringLiteral("%1:%2").arg(m_address.toString()).arg(m_port);
}

void OscSender::setTarget(const QString &target)
{
    const int index = target.lastIndexOf(QLatin1Char(':'));
    if (index <= 0) {
        return;
    }
    const QString host = target.left(index).trimmed();
    const int port = target.mid(index + 1).toInt();
    QHostAddress address;
    if (!address.setAddress(host) || port <= 0 || port > 65535) {
        return;
    }
    m_address = address;
    m_port = static_cast<quint16>(port);
    emit targetChanged();
}

QString OscSender::defaultAddress(const QString &parameter)
{
    // VRChat's generated OSC paths use literal ASCII escapes for UTF-16 code units.
    QString address = QStringLiteral("/avatar/parameters/");
    for (QChar ch : parameter) {
        if (ch == ' ') address += '_';
        else if (ch.unicode() < 32 || ch.unicode() > 126)
            address += QStringLiteral("\\u%1").arg(ch.unicode(), 4, 16, QLatin1Char('0'));
        else address += ch;
    }
    return address;
}

QString OscSender::inputAddress(const QString &name) const
{
    const auto it = m_inputs.constFind(name);
    return it == m_inputs.cend() ? defaultAddress(name) : it.value();
}

void OscSender::setMappings(const QJsonArray &parameters)
{
    m_inputs.clear();
    m_names.clear();
    m_types.clear();
    for (const auto &entry : parameters) {
        const auto obj = entry.toObject();
        const auto name = obj.value("name").toString();
        if (name.isEmpty()) continue;
        const auto input = obj.value("input").toObject();
        const auto in = input.value("address").toString();
        const auto out = obj.value("output").toObject().value("address").toString();
        if (in.startsWith('/')) {
            m_inputs.insert(name, in);
            m_names.insert(in, name);
            m_types.insert(name, input.value("type").toString().toLower());
        }
        if (out.startsWith('/')) m_names.insert(out, name);
    }
}

void OscSender::loadAvatar(const QString &id)
{
    setMappings({});
    static const QRegularExpression valid("^avtr_[a-zA-Z0-9_-]+$");
    if (!valid.match(id).hasMatch()) return;
    const QDir root(QDir::homePath() + "/AppData/LocalLow/VRChat/VRChat/OSC");
    QFileInfo newest;
    for (const auto &user : root.entryList({"usr_*"}, QDir::Dirs)) {
        const QFileInfo file(root.filePath(user + "/Avatars/" + id + ".json"));
        if (file.isFile() && (!newest.exists() || file.lastModified() > newest.lastModified()))
            newest = file;
    }
    if (newest.exists()) {
        QFile file(newest.filePath());
        if (file.open(QIODevice::ReadOnly))
            setMappings(QJsonDocument::fromJson(file.readAll()).object().value("parameters").toArray());
    }
}

void OscSender::sendInt(const QString &parameter, int value)
{
    QByteArray payload(4, Qt::Uninitialized);
    qToBigEndian<qint32>(static_cast<qint32>(value), payload.data());
    sendMessage(inputAddress(parameter), ",i", payload);
}

void OscSender::sendBool(const QString &parameter, bool value)
{
    sendMessage(inputAddress(parameter), value ? ",T" : ",F", QByteArray());
}

void OscSender::sendFloat(const QString &parameter, double value)
{
    QByteArray payload(4, Qt::Uninitialized);
    qToBigEndian<float>(static_cast<float>(value), payload.data());
    sendMessage(inputAddress(parameter), ",f", payload);
}

void OscSender::sendTyped(const QString &parameter, const QString &type, double value, bool axis)
{
    if (type == QLatin1String("bool")) {
        sendBool(parameter, value != 0.0);
    } else if (type == QLatin1String("float")) {
        sendFloat(parameter, value);
    } else if (axis) {
        const double clamped = qBound(0.0, value, 1.0);
        sendInt(parameter, static_cast<int>(qRound(clamped * 255.0)));
    } else {
        sendInt(parameter, static_cast<int>(value));
    }
}

void OscSender::sendMessage(const QString &address, const QByteArray &tags, const QByteArray &payload)
{
    QByteArray packet = padded(address.toUtf8()) + padded(tags) + payload;
    m_socket.writeDatagram(packet, m_address, m_port);
}
