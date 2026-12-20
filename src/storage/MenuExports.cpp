#include "MenuExports.h"
#include "menu/MenuModel.h"
#include <QtConcurrentRun>
#include <QDir>
#include <QSaveFile>
#include <QStandardPaths>
#include <QDateTime>

namespace {
QVariantList scanDirectory(const QString &folder, const QVariantList &previous)
{
    QHash<QString, QVariantMap> known;
    for (const auto &item : previous) {
        const auto row = item.toMap();
        known.insert(row.value("path").toString(), row);
    }
    QVariantList rows;
    const auto files = QDir(folder).entryInfoList({"*.avtrmenu"}, QDir::Files | QDir::NoSymLinks, QDir::Time);
    for (const auto &file : files) {
        const auto path = file.absoluteFilePath();
        const auto modified = file.lastModified();
        const auto cached = known.value(path);
        if (cached.value("mtime").toDateTime() == modified && cached.value("size").toLongLong() == file.size()) {
            rows << cached;
            continue;
        }
        MenuModel candidate;
        const bool valid = candidate.load(path);
        rows << QVariantMap{{"path",path}, {"name",file.fileName()}, {"mtime",modified}, {"size",file.size()},
                            {"date",modified.toString("yyyy-MM-dd HH:mm")}, {"valid",valid},
                            {"blueprint",candidate.blueprintId()}};
    }
    return rows;
}
}

MenuExports::MenuExports(const QString &directory, bool production)
    : m_setting(QDir(directory).filePath("export-folder.txt"))
{
    m_default = production ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
                              + "/VRC-MenuTool/Menus" : QDir(directory).filePath("Menus");
    connect(&m_job, &QFutureWatcher<QVariantList>::finished, this, [this] {
        m_running = false;
        if (m_repeat) {
            m_repeat = false;
            refresh();
            return;
        }
        const auto rows = m_job.result();
        const bool different = rows != m_packages;
        if (different) {
            m_packages = rows;
            emit changed();
        }
        emit scanningChanged();
        emit indexed(different);
    });
    connect(&m_timer, &QTimer::timeout, this, &MenuExports::poll);
    m_timer.start(3000);
    poll();
}

bool MenuExports::chooseFolder(const QUrl &url)
{
    const auto folder = QDir::fromNativeSeparators(url.toLocalFile());
    if (!url.isLocalFile() || folder.isEmpty() || !QDir(folder).exists()) return false;
    QSaveFile file(m_setting);
    const auto bytes = folder.toUtf8();
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) return false;
    refresh();
    return true;
}

QString MenuExports::blueprintFor(const QString &path) const
{
    for (const auto &entry : m_packages) {
        const auto row = entry.toMap();
        if (row.value("path").toString() == path && row.value("mtime").toDateTime() == QFileInfo(path).lastModified())
            return row.value("blueprint").toString();
    }
    MenuModel candidate;
    return candidate.load(path) ? candidate.blueprintId() : QString();
}

void MenuExports::refresh() { scan(true); }
void MenuExports::poll() { scan(false); }

void MenuExports::scan(bool force)
{
    QFile f(m_setting);
    QString folder = m_default;
    if (f.open(QIODevice::ReadOnly)) {
        const auto path = QDir::fromNativeSeparators(QString::fromUtf8(f.read(32768)).trimmed());
        if (QDir::isAbsolutePath(path)) folder = path;
    }
    const bool switched = folder != m_folder;
    if (switched) {
        m_folder = folder;
        m_packages.clear();
        if (folder == m_default) QDir().mkpath(folder);
        emit changed();
    }
    if (m_running) {
        m_repeat |= switched || force;
        return;
    }
    if (!QDir(folder).exists()) {
        m_packages.clear();
        if (m_error.isEmpty()) {
            m_error = tr("导出目录不可用，请重新选择。");
            emit changed();
        }
        emit scanningChanged();
        emit indexed(false);
        return;
    }
    if (!m_error.isEmpty()) {
        m_error.clear();
        emit changed();
    }
    m_running = true;
    emit scanningChanged();
    m_job.setFuture(QtConcurrent::run(scanDirectory, folder, force ? QVariantList{} : m_packages));
}
