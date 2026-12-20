#include <QSqlRecord>
#include "AvatarBindings.h"
#include "menu/MenuModel.h"
#include "menu/MenuNavigator.h"

#include <QDir>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QDateTime>

AvatarBindings::AvatarBindings(MenuModel *model, MenuNavigator *navigator, const QString &databasePath)
    : m_model(model),
      m_exports(databasePath.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
                                       : QFileInfo(databasePath).absolutePath(), databasePath.isEmpty())
{
    const auto path = databasePath.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/menu-library.sqlite"
        : databasePath;
    m_ready = m_library.open(path, nullptr, {}, databasePath.isEmpty());
    if (m_ready) {
        QSqlQuery query(m_library.db);
        m_ready = query.exec("CREATE TABLE IF NOT EXISTS manual_only (avatar_id TEXT PRIMARY KEY COLLATE NOCASE)");
    }
    if (m_ready && !m_library.db.record("avatar_menus").contains("display_name")) {
        QSqlQuery query(m_library.db);
        m_ready = query.exec("ALTER TABLE avatar_menus ADD COLUMN display_name TEXT NOT NULL DEFAULT ''");
    }
    if (!m_ready) {
        m_error = tr("无法打开模型绑定数据库，请检查目录权限和 SQLite 插件。");
        qWarning() << "[绑定]" << path << m_library.db.lastError().text();
    }
    connect(&m_exports, &MenuExports::indexed, this, [this](bool updated) {
        const bool requested = m_pendingPrompt;
        m_pendingPrompt = false;
        if ((updated || requested) && tryAutomatic()) return;
        if (requested && needsBinding()) emit bindingRequested();
    });
    connect(navigator, &MenuNavigator::avatarIdentified, this, &AvatarBindings::switchAvatar);
}

bool AvatarBindings::fail(const QString &message)
{
    m_error = message;
    emit changed();
    return false;
}

void AvatarBindings::switchAvatar(const QString &id)
{
    m_pendingPrompt = false;
    m_id = id;
    m_path.clear();
    m_error.clear();
    m_loaded = false;
    if (m_ready) {
        QSqlQuery query(m_library.db);
        query.prepare("SELECT menu_path,package FROM avatar_menus WHERE avatar_id=?");
        query.addBindValue(id);
        if (!query.exec()) {
            m_error = tr("读取模型绑定失败，请检查数据库。");
        } else if (query.next()) {
            m_path = query.value(0).toString();
            m_loaded = m_model->loadPackage(query.value(1).toByteArray());
            if (!m_loaded) m_error = tr("菜单资源缺失或损坏，请重新选择菜单。");
        } else {
            query.finish();
            if (!MenuModel::normalizedBlueprint(m_id).isEmpty()) {
                m_exports.poll();
                m_pendingPrompt = m_exports.scanning();
            }
        }
    } else {
        m_error = tr("模型绑定数据库不可用，无法读取绑定。");
    }
    if (!m_loaded) m_model->clear(tr("请在桌面绑定菜单"));
    emit changed();
    if (!m_loaded && !m_pendingPrompt) emit bindingRequested();
}

bool AvatarBindings::selectMenu(const QString &expectedId, const QString &path)
{
    if (expectedId != m_id) return fail(tr("模型已切换，请重新选择当前模型的菜单。"));
    return saveMenu(m_id, path, false);
}

QVariantList AvatarBindings::records() const
{
    QVariantList rows;
    if (!m_ready) return rows;
    QSqlQuery query(m_library.db);
    if (!query.exec("SELECT avatar_id,menu_path,datetime(updated_at,'localtime'),length(package),display_name "
                    "FROM avatar_menus ORDER BY updated_at DESC,avatar_id")) return rows;
    while (query.next()) {
        rows << QVariantMap{{"id",query.value(0)}, {"displayName",query.value(4)}, {"name",QFileInfo(query.value(1).toString()).fileName()},
                            {"date",query.value(2)}, {"available",query.value(3).toLongLong() > 0}};
    }
    return rows;
}

bool AvatarBindings::renameBinding(const QString &id, const QString &name)
{
    const QString label = name.trimmed();
    if (!m_ready || id.isEmpty() || label.size() > 48 || label.contains('\n') || label.contains('\r'))
        return fail(tr("请输入不超过 48 个字符的单行名称。"));
    QSqlQuery query(m_library.db);
    query.prepare("UPDATE avatar_menus SET display_name=? WHERE avatar_id=?");
    query.addBindValue(label.isEmpty() ? QStringLiteral("") : label);
    query.addBindValue(id);
    if (!query.exec() || query.numRowsAffected() != 1)
        return fail(tr("无法保存名称，请检查绑定是否存在。"));
    m_error.clear();
    emit changed();
    return true;
}

bool AvatarBindings::tryAutomatic()
{
    const auto id = MenuModel::normalizedBlueprint(m_id);
    if (id.isEmpty() || !m_ready || m_loaded || !m_path.isEmpty()) return false;
    QSqlQuery q(m_library.db);
    q.prepare("SELECT 1 FROM manual_only WHERE avatar_id=?");
    q.addBindValue(id);
    if (!q.exec() || q.next()) return false;
    q.finish();
    const auto packages = m_exports.packages();
    for (const auto &entry : packages) {
        const auto row = entry.toMap();
        if (row.value("blueprint").toString() == id && row.value("valid").toBool())
            return saveMenu(m_id, row.value("path").toString(), true);
    }
    return false;
}

bool AvatarBindings::bindFor(const QString &id, const QString &path)
{
    auto target = MenuModel::normalizedBlueprint(id);
    if (target.isEmpty()) return fail(tr("请输入完整的模型蓝图 ID（avtr_ 加 UUID）。"));
    return saveMenu(target, path, false);
}

bool AvatarBindings::saveMenu(const QString &id, const QString &path, bool automatic)
{
    const QFileInfo file(path);
    MenuModel candidate;
    const auto package = MenuModel::readPackage(path);
    if (!file.isFile() || !candidate.loadPackage(package))
        return fail(tr("菜单包损坏、资源缺失或格式不支持，请重新导出 .avtrmenu 或选择完整的旧版菜单。"));
    // Check the actual payload again. The file might have changed since the directory scan.
    if (automatic && (candidate.blueprintId().isEmpty() || candidate.blueprintId() != MenuModel::normalizedBlueprint(id)))
        return false;
    if (!id.isEmpty()) {
        if (!m_ready) return fail(tr("数据库不可用，无法保存绑定。"));
        QSqlQuery query(m_library.db);
        query.prepare(automatic
            ? "INSERT OR IGNORE INTO avatar_menus(avatar_id, menu_path, package) VALUES(?, ?, ?)"
            : "INSERT INTO avatar_menus(avatar_id, menu_path, package) VALUES(?, ?, ?) "
              "ON CONFLICT(avatar_id) DO UPDATE SET menu_path=excluded.menu_path, "
              "package=excluded.package, updated_at=CURRENT_TIMESTAMP");
        query.addBindValue(id);
        query.addBindValue(file.absoluteFilePath());
        query.addBindValue(package);
        if (!query.exec()) return fail(tr("写入绑定失败，原菜单已保留。"));
        if (query.numRowsAffected() != 1) return false;
    }
    m_error.clear();
    if (id.compare(m_id, Qt::CaseInsensitive) == 0) {
        m_path = file.absoluteFilePath();
        m_loaded = true;
        m_model->replaceWith(candidate);
    }
    emit changed();
    return true;
}

bool AvatarBindings::unbind(const QString &expectedId)
{
    if (expectedId != m_id || m_id.isEmpty() || !m_ready) return fail(tr("无法解除绑定，请确认当前模型。"));
    if (!m_library.db.transaction()) return fail(tr("无法写入菜单库。"));
    QSqlQuery pause(m_library.db), query(m_library.db);
    pause.prepare("INSERT OR IGNORE INTO manual_only VALUES(?)");
    pause.addBindValue(m_id);
    query.prepare("DELETE FROM avatar_menus WHERE avatar_id=?");
    query.addBindValue(m_id);
    if (!pause.exec() || !query.exec() || !m_library.db.commit()) {
        m_library.db.rollback();
        return fail(tr("解除绑定失败。"));
    }
    switchAvatar(m_id);
    return true;
}

QString AvatarBindings::backupLibrary(const QString &folder)
{
    if (!m_ready || folder.isEmpty() || !QDir(folder).exists()) return {};
    const auto name = "menu-library-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss-zzz") + ".sqlite";
    const auto path = QDir(folder).filePath(name);
    if (QFileInfo::exists(path)) return {};
    QSqlQuery query(m_library.db);
    query.prepare("VACUUM INTO ?");
    query.addBindValue(path);
    if (!query.exec()) {
        qWarning() << "[菜单库] 备份失败" << query.lastError();
        return {};
    }
    return path;
}
