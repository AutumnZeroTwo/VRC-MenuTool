#pragma once

#include <QHash>
#include <QNetworkAccessManager>
#include <QTimer>

struct AvatarSnapshot {
    QString id;
    QHash<QString, double> values;
    QHash<QString, QString> types;
};

class OscQuery : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)

public:
    explicit OscQuery(QObject *parent = nullptr);
    void start(quint16 port = 0);
    bool connected() const { return m_connected; }
    static quint16 advertisedPort(const QString &logDirectory);
    static AvatarSnapshot parse(const QByteArray &data);

signals:
    void connectedChanged();
    void reading();
    void snapshotReady(const AvatarSnapshot &snapshot);

private:
    void poll();
    void setConnected(bool value);
    QNetworkAccessManager m_http;
    QTimer m_timer;
    quint16 m_port = 0;
    bool m_fixedPort = false;
    bool m_busy = false;
    bool m_connected = false;
    int m_retry = 0;
};
