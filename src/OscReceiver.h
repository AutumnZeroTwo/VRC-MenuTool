#pragma once

#include <QUdpSocket>

class OscReceiver : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool listening READ listening NOTIFY listeningChanged)

public:
    explicit OscReceiver(QObject *parent = nullptr);
    bool listen(quint16 port = 9001);
    bool listening() const { return m_socket.state() == QAbstractSocket::BoundState; }
    quint16 port() const { return m_socket.localPort(); }

signals:
    void listeningChanged();
    void parameterReceived(const QString &address, double value);
    void avatarChanged(const QString &id);

private:
    void decode(QByteArrayView packet, int depth);
    QUdpSocket m_socket;
};
