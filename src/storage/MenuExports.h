#pragma once
#include <QFutureWatcher>
#include <QTimer>
#include <QUrl>
#include <QVariantList>

class MenuExports : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString folder READ folder NOTIFY changed)
    Q_PROPERTY(QUrl folderUrl READ folderUrl NOTIFY changed)
    Q_PROPERTY(QVariantList packages READ packages NOTIFY changed)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    explicit MenuExports(const QString &settingsDirectory, bool production);
    QString folder() const { return m_folder; }
    QUrl folderUrl() const { return QUrl::fromLocalFile(m_folder); }
    QVariantList packages() const { return m_packages; }
    QString error() const { return m_error; }
    bool scanning() const { return m_running; }
    Q_INVOKABLE bool chooseFolder(const QUrl &url);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void poll();
    Q_INVOKABLE QString blueprintFor(const QString &path) const;
signals:
    void changed();
    void scanningChanged();
    void indexed(bool updated);
private:
    void scan(bool force);
    QString m_setting, m_default, m_folder, m_error;
    QVariantList m_packages;
    QFutureWatcher<QVariantList> m_job;
    QTimer m_timer;
    bool m_running = false, m_repeat = false;
};
