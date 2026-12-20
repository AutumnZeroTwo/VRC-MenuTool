#pragma once

#include <QObject>
#include <QElapsedTimer>
#include <QPointer>
#include "network/OscQuery.h"
#include <QHash>
#include <QSet>
#include <QVariantMap>

class MenuModel;
class OscSender;
class RadialMenu;
class AppSettings;

/// Both views consume the same page, raw OSC values and active puppet.
class MenuNavigator : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList controls READ controls NOTIFY pageChanged)
    Q_PROPERTY(QString title READ title NOTIFY pageChanged)
    Q_PROPERTY(bool isMainPage READ isMainPage NOTIFY pageChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)
    Q_PROPERTY(QStringList memoryNames READ memoryNames NOTIFY memoryChanged)
    Q_PROPERTY(int depth READ depth NOTIFY pageChanged)

public:
    MenuNavigator(MenuModel *model, OscSender *osc, QObject *parent = nullptr);

    QVariantList controls() const { return m_controls; }
    QString title() const { return m_title; }
    bool isMainPage() const { return m_stack.isEmpty(); }
    QString statusText() const { return m_status; }
    int depth() const { return m_stack.size(); }

    QStringList memoryNames() const;
    Q_INVOKABLE bool renameMemory(const QString &avatar, int slot, const QString &name);
    void setAppSettings(AppSettings *settings);
    Q_INVOKABLE void openSettings();
    Q_INVOKABLE void reset();
    Q_INVOKABLE void goRoot();
    Q_INVOKABLE void goBack();
    void activateFrom(const QVariantMap &item, bool vr);
    Q_INVOKABLE void activate(const QVariantMap &item);
    Q_INVOKABLE void attachMenu(RadialMenu *menu);
    Q_INVOKABLE void applyState(RadialMenu *menu) const;
    Q_INVOKABLE void showStatus(const QString &text) { setStatus(text); }
    bool isToggled(const QVariantMap &item) const;
    void receiveValue(const QString &name, double value);
    void avatarChanged(const QString &id);
    void beginSnapshot();
    void applySnapshot(const AvatarSnapshot &snapshot);
    void pressButton(RadialMenu *owner, const QVariantMap &item);
    void releaseButton(RadialMenu *owner);
    void releaseControls();

signals:
    void memoryChanged();
    void avatarIdentified(const QString &id);
    void vrLayoutRequested(const QString &action);
    void detailsRequested();
    void manageAppsRequested();
    void pageChanged();
    void statusChanged();
    void stateChanged();
    void soundRequested(const QString &name);

private:
    void setStatus(const QString &text);
    void indexControls(const QVariantList &items);
    void writeValue(const QString &name, double value, bool axis = false, bool signedAxis = false);
    void storeValue(const QString &name, double value);
    void sendPuppet(const QVariantMap &item, double x, double y);
    void beginPuppet(RadialMenu *owner, const QVariantMap &item);
    void endPuppet();
    void releaseParameter(const QVariantMap &item);
    QString parameterType(const QString &name) const;
    QString resolve(const QString &address) const;
    void clearValues();
    void popPage();
    void identify(const QString &id);
    void applyValues(const AvatarSnapshot &snapshot);
    QString useMemory(int slot, bool save);
    void buildSettings();
    bool inSettings() const;
    bool inDemo() const;
    QHash<QString, double> m_demoValues;
    QPointer<AppSettings> m_settings;
    AvatarSnapshot m_latest;
    QElapsedTimer m_udpSwitch;

    MenuModel *m_model;
    OscSender *m_osc;
    struct Page {
        QVariantList controls;
        QString title;
        QVariantMap opener;
    };
    QList<Page> m_stack;
    QVariantList m_controls;
    QString m_title;
    QString m_status;
    QSet<QString> m_parameters;
    QSet<QString> m_axes;
    QSet<QString> m_signedAxes;
    QHash<QString, double> m_displayValues;
    QHash<QString, double> m_values;
    QHash<RadialMenu *, QString> m_held;
    QHash<QString, QString> m_names;
    QHash<QString, QString> m_queryTypes;
    QString m_avatar;
    QSet<QString> m_newerValues;
    bool m_ignoreSnapshot = false;
    QVariantMap m_puppet;
    RadialMenu *m_owner = nullptr;
};
