#pragma once
#include <QObject>
#include <QNetworkAccessManager>

class UpdateChecker : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString qtVersion READ qtVersion CONSTANT)
    Q_PROPERTY(QString repository READ repository CONSTANT)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool available READ available NOTIFY changed)
public:
    QString version() const { return QStringLiteral(MENU_VERSION); }
    QString qtVersion() const { return QString::fromLatin1(qVersion()); }
    QString repository() const { return QStringLiteral("https://github.com/AutumnZeroTwo/VRC-MenuTool"); }
    QString status() const { return m_status; }
    bool busy() const { return m_busy; }
    bool available() const { return m_available; }
    Q_INVOKABLE void check();
signals:
    void changed();
private:
    friend class MenuTests;
    void process(int code, const QByteArray &body);
    QNetworkAccessManager m_network;
    QString m_status;
    bool m_busy = false, m_available = false;
};
