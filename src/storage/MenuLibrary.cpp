#include "MenuLibrary.h"
#include "menu/MenuModel.h"
#include <QDir>
#include <QJsonDocument>
#include <QSqlQuery>
#include <QSqlError>
#include <QUuid>

MenuLibrary::~MenuLibrary()
{
    const auto name = db.connectionName();
    db = QSqlDatabase();
    if (!name.isEmpty()) QSqlDatabase::removeDatabase(name);
}

bool MenuLibrary::open(const QString &path, QSettings *legacy, const QString &historical, bool existingOnly)
{
    const auto dir = QFileInfo(path).absolutePath();
    if (!QDir().mkpath(dir)) return false;
    db = QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString());
    db.setDatabaseName(path);
    db.setConnectOptions("QSQLITE_BUSY_TIMEOUT=1000");
    if (!db.open()) return false;
    QSqlQuery q(db);
    if (!q.exec("PRAGMA user_version") || !q.next()) return false;
    const auto version = q.value(0).toInt();
    q.finish();
    if (version == 1) return true;
    // A failed migration must never be masked by a second connection creating an empty library.
    if (version != 0 || existingOnly || !db.transaction()) return false;
    QSettings previous(historical.isEmpty() ? dir + "/settings.ini" : historical + "/settings.ini", QSettings::IniFormat);
    const bool ok = q.exec("CREATE TABLE avatar_menus (avatar_id TEXT PRIMARY KEY COLLATE NOCASE,"
                           "menu_path TEXT NOT NULL, package BLOB, updated_at TEXT DEFAULT CURRENT_TIMESTAMP)")
        && q.exec("CREATE TABLE avatar_memory (avatar_id TEXT COLLATE NOCASE NOT NULL,"
                  "slot INTEGER CHECK(slot BETWEEN 0 AND 7), data BLOB NOT NULL, PRIMARY KEY(avatar_id,slot))")
        && (!legacy || importLegacy(dir, *legacy))
        && (historical.isEmpty() || importLegacy(historical, previous))
        && q.exec("PRAGMA user_version=1") && db.commit();
    if (!ok) {
        qWarning() << "[菜单库] 初始化失败" << q.lastError() << db.lastError();
        db.rollback();
    }
    return ok;
}

bool MenuLibrary::importLegacy(const QString &directory, QSettings &ini)
{
    // Keep original sources intact. First import wins for each model and slot.
    for (const auto &key : ini.allKeys()) {
        if (!key.startsWith("memory/")) continue;
        const auto parts = key.split('/');
        bool valid = false;
        const int slot = parts.last().toInt(&valid);
        const auto data = ini.value(key).toByteArray();
        if (parts.size() != 3 || !valid || slot < 0 || slot >= 8 || !QJsonDocument::fromJson(data).isObject()) {
            qWarning() << "[菜单库] 无效旧记忆" << key;
            continue;
        }
        QSqlQuery insert(db);
        insert.prepare("INSERT OR IGNORE INTO avatar_memory VALUES(?,?,?)");
        insert.addBindValue(parts[1]);
        insert.addBindValue(slot);
        insert.addBindValue(data);
        if (!insert.exec()) return false;
    }
    const auto path = QDir(directory).filePath("avatar-menus.sqlite");
    if (!QFileInfo::exists(path)) return true;
    MenuLibrary source;
    source.db = QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString());
    source.db.setConnectOptions("QSQLITE_OPEN_READONLY");
    source.db.setDatabaseName(path);
    if (!source.db.open()) return false;
    QSqlQuery old(source.db);
    if (!old.exec("SELECT avatar_id,menu_path FROM avatar_menus")) return false;
    QMap<QString,QByteArray> cache;
    while (old.next()) {
        QSqlQuery insert(db);
        insert.prepare("INSERT OR IGNORE INTO avatar_menus(avatar_id,menu_path,package) VALUES(?,?,?)");
        const auto file = old.value(1).toString();
        if (!cache.contains(file)) {
            MenuModel check;
            auto bytes = MenuModel::readPackage(file);
            if (!check.loadPackage(bytes)) {
                qWarning() << "[菜单库] 旧菜单需重新导入" << file;
                bytes = {};
            }
            cache.clear();
            cache.insert(file, bytes);
        }
        insert.addBindValue(old.value(0));
        insert.addBindValue(file);
        insert.addBindValue(cache.value(file));
        if (!insert.exec()) return false;
    }
    return !old.lastError().isValid();
}
