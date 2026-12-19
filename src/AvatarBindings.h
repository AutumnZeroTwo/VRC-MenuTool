#pragma once

#include <QObject>
#include "MenuLibrary.h"
#include "MenuExports.h"

class MenuModel;
class MenuNavigator;

class AvatarBindings : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString avatarId READ avatarId NOTIFY changed)
    Q_PROPERTY(QString menuPath READ menuPath NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(bool needsBinding READ needsBinding NOTIFY changed)

    Q_PROPERTY(MenuExports* exports READ exports CONSTANT)
    Q_PROPERTY(QVariantList records READ records NOTIFY changed)
public:
    MenuExports *exports() { return &m_exports; }
    QVariantList records() const;
    Q_INVOKABLE bool renameBinding(const QString &id, const QString &name);
    Q_INVOKABLE bool bindFor(const QString &id, const QString &path);
    AvatarBindings(MenuModel *model, MenuNavigator *navigator, const QString &databasePath = {});
    QString avatarId() const { return m_id; }
    QString menuPath() const { return m_path; }
    QString error() const { return m_error; }
    bool needsBinding() const { return !m_id.isEmpty() && !m_loaded; }

    Q_INVOKABLE bool selectMenu(const QString &expectedId, const QString &path);
    Q_INVOKABLE QString backupLibrary(const QString &folder);
    Q_INVOKABLE bool unbind(const QString &expectedId);

signals:
    void changed();
    void bindingRequested();

private:
    bool saveMenu(const QString &id, const QString &path, bool automatic);
    bool tryAutomatic();
    void switchAvatar(const QString &id);
    bool fail(const QString &message);
    MenuModel *m_model;
    MenuLibrary m_library;
    MenuExports m_exports;
    QString m_id, m_path, m_error;
    bool m_pendingPrompt = false;
    bool m_loaded = false;
    bool m_ready = false;
};
