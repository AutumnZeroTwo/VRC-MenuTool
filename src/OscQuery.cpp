#include "OscQuery.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QRegularExpression>

namespace {
void visit(const QJsonObject &node, const QString &fallback, AvatarSnapshot &snapshot, int depth)
{
    if (depth > 64) return;
    const auto path = node.value("FULL_PATH").toString(fallback);
    const auto field = node.value("VALUE");
    const auto values = field.toArray();
    const auto value = values.isEmpty() ? field : values.first();
    if (path == "/avatar/change") snapshot.id = value.toString();
    else if (path.startsWith("/avatar/parameters/")) {
        const QString type = node.value("TYPE").toString();
        if (type == "T" || type == "F" || value.isBool()) snapshot.types[path] = "bool";
        else if (type == "f") snapshot.types[path] = "float";
        else if (type == "i") snapshot.types[path] = "int";
        if (value.isBool()) snapshot.values[path] = value.toBool() ? 1. : 0.;
        else if (value.isDouble()) snapshot.values[path] = value.toDouble();
    }
    const auto children = node.value("CONTENTS").toObject();
    for (auto it = children.begin(); it != children.end(); ++it) {
        const auto childPath = it.key().startsWith('/') ? it.key()
                               : (path == "/" ? QString() : path) + "/" + it.key();
        if (childPath == "/avatar" || childPath.startsWith("/avatar/"))
            visit(it.value().toObject(), childPath, snapshot, depth + 1);
    }
}
}

AvatarSnapshot OscQuery::parse(const QByteArray &data)
{
    AvatarSnapshot snapshot;
    visit(QJsonDocument::fromJson(data).object(), "/", snapshot, 0);
    return snapshot;
}

quint16 OscQuery::advertisedPort(const QString &logDirectory)
{
    // The Windows client logs its dynamically assigned OSCQuery port on startup.
    const auto logs = QDir(logDirectory).entryInfoList({"output_log*.txt"}, QDir::Files, QDir::Time);
    if (logs.isEmpty()) return 0;
    QFile log(logs.first().filePath());
    if (!log.open(QIODevice::ReadOnly)) return 0;
    static const QRegularExpression line(
        R"(Advertising Service VRChat-Client-\S+ of type OSCQuery on (\d{1,5})\b)");
    quint16 port = 0;
    auto scan = [&](const QByteArray &chunk) {
        auto matches = line.globalMatch(QString::fromUtf8(chunk));
        while (matches.hasNext()) port = matches.next().captured(1).toUShort();
    };
    constexpr qint64 block = 1024 * 1024;
    scan(log.read(block));
    if (log.size() > block) {
        log.seek(qMax(block - 256, log.size() - block));
        scan(log.readAll());
    }
    return port;
}

OscQuery::OscQuery(QObject *parent) : QObject(parent)
{
    m_http.setProxy(QNetworkProxy::NoProxy);
    m_timer.setTimerType(Qt::PreciseTimer);
    m_timer.setInterval(200);
    connect(&m_timer, &QTimer::timeout, this, &OscQuery::poll);
}

void OscQuery::start(quint16 port)
{
    m_fixedPort = port != 0;
    m_port = port;
    m_timer.start();
    poll();
}

void OscQuery::setConnected(bool value)
{
    if (value == m_connected) return;
    m_connected = value;
    emit connectedChanged();
}

void OscQuery::poll()
{
    if (m_busy) return;
    if (m_retry > 0) {
        --m_retry;
        return;
    }
    if (!m_port) {
        m_port = advertisedPort(QDir::homePath() + "/AppData/LocalLow/VRChat/VRChat");
        if (!m_port) {
            m_retry = 9;
            return;
        }
    }
    QNetworkRequest request(QUrl(QStringLiteral("http://127.0.0.1:%1/").arg(m_port)));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(1000);
    m_busy = true;
    emit reading();
    auto *reply = m_http.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        m_busy = false;
        AvatarSnapshot snapshot;
        if (reply->error() == QNetworkReply::NoError
            && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200)
            snapshot = parse(reply->readAll());
        const bool ok = !snapshot.values.isEmpty() || !snapshot.id.isEmpty();
        setConnected(ok);
        if (ok) emit snapshotReady(snapshot);
        else if (!m_fixedPort) {
            m_port = 0;
            m_retry = 9;
        }
    });
}
