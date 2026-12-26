#pragma once
#include <QObject>
#include <QUrl>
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
    Q_PROPERTY(bool downloadable READ downloadable NOTIFY changed)
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
public:
    bool downloadable() const { return m_available && !m_url.isEmpty(); }
    bool ready() const { return !m_path.isEmpty(); }
    Q_INVOKABLE void download();
    Q_INVOKABLE void install();
    QString version() const { return QStringLiteral(MENU_VERSION); }
    QString qtVersion() const { return QString::fromLatin1(qVersion()); }
    QString repository() const { return QStringLiteral("https://github.com/AutumnZeroTwo/VRC-MenuTool"); }
    QString status() const { return m_status; }
    bool busy() const { return m_busy; }
    bool available() const { return m_available; }
    Q_INVOKABLE void check();
signals:
    void changed();
    void newVersion(const QString &version);
private:
    friend class MenuTests;
    void process(int code, const QByteArray &body);
    QNetworkAccessManager m_network;
    QNetworkReply *getAsset(const QUrl &url);
    void selectInstaller(const QJsonObject &release);
    bool verified(const QString &path) const;
    QString m_status, m_path, m_notified;
    QUrl m_url;
    QByteArray m_digest;
    qint64 m_size = 0;
    bool m_busy = false, m_available = false;
};
