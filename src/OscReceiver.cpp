#include "OscReceiver.h"

#include <QNetworkDatagram>
#include <QtEndian>
#include <cmath>

namespace {
// Each OSC string includes a terminator and zero padding up to a four-byte boundary.
QByteArrayView takeString(QByteArrayView &data)
{
    const auto end = data.indexOf('\0');
    if (end < 0) return {};
    const auto length = (end + 4) & ~qsizetype(3);
    if (length > data.size()) return {};
    for (auto i = end; i < length; ++i) {
        if (data[i] != '\0') return {};
    }
    const auto value = data.first(end);
    data = data.sliced(length);
    return value;
}
}

OscReceiver::OscReceiver(QObject *parent) : QObject(parent)
{
    connect(&m_socket, &QUdpSocket::readyRead, this, [this] {
        while (m_socket.hasPendingDatagrams()) {
            const auto datagram = m_socket.receiveDatagram();
            if (datagram.senderAddress().isLoopback()) decode(datagram.data(), 0);
        }
    });
}

bool OscReceiver::listen(quint16 port)
{
    if (listening()) return true;
    if (!m_socket.bind(QHostAddress::LocalHost, port, QUdpSocket::DontShareAddress)) {
        qWarning() << "[OSC]" << port << m_socket.errorString();
        return false;
    }
    emit listeningChanged();
    return true;
}

void OscReceiver::decode(QByteArrayView data, int depth)
{
    if (depth > 8 || data.size() % 4) return;
    const auto address = takeString(data);
    if (address == "#bundle") {
        if (data.size() < 8) return;
        data = data.sliced(8); // VRChat reports current state, ignore the OSC timetag.
        while (data.size() >= 4) {
            const auto size = qFromBigEndian<qint32>(data.data());
            data = data.sliced(4);
            if (size <= 0 || size > data.size() || size % 4) return;
            decode(data.first(size), depth + 1);
            data = data.sliced(size);
        }
        return;
    }

    const auto tag = takeString(data);
    if (address == "/avatar/change" && tag == ",s") {
        const auto id = takeString(data);
        if (!id.isEmpty() && data.isEmpty()) emit avatarChanged(QString::fromUtf8(id));
        return;
    }
    if (!address.startsWith('/')) return;

    double value = 0;
    if (data.isEmpty() && (tag == ",T" || tag == ",F")) {
        value = tag == ",T";
    } else if (data.size() == 4 && tag == ",i") {
        value = qFromBigEndian<qint32>(data.data());
    } else if (data.size() == 4 && tag == ",f") {
        value = qFromBigEndian<float>(data.data());
    } else {
        return;
    }
    if (std::isfinite(value)) {
        emit parameterReceived(QString::fromUtf8(address), value);
    }
}
