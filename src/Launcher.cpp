#include "AppSettings.h"
#include <QBuffer>
#include <QDesktopServices>
#include <QDir>
#include <QFileIconProvider>
#include <QJsonDocument>
#include <QRegularExpression>
#include <qt_windows.h>
#include <shellapi.h>

namespace {
QStringList steamRoots()
{
    QSettings steam("HKEY_CURRENT_USER\\Software\\Valve\\Steam", QSettings::NativeFormat);
    const auto root = steam.value("SteamPath").toString();
    if (root.isEmpty()) return {};
    QStringList roots{root};
    QFile file(root + "/steamapps/libraryfolders.vdf");
    if (file.open(QFile::ReadOnly)) {
        const QRegularExpression path(R"vdf("path"\s+"([^"]+)")vdf");
        auto matches = path.globalMatch(QString::fromUtf8(file.readAll()));
        while (matches.hasNext())
            roots << QDir::cleanPath(QDir::fromNativeSeparators(matches.next().captured(1)));
    }
    return roots;
}

void decorate(QVariantMap &app)
{
    const QFileInfo file(app.value("path").toString());
    app["ready"] = file.isFile();
    app.remove("image");
    if (!file.isFile()) return;
    QImage icon;
    auto source = file.isSymLink() ? file.symLinkTarget() : file.absoluteFilePath();
    if (file.fileName().compare("vrstartup.exe", Qt::CaseInsensitive) == 0) {
        const auto monitor = file.dir().filePath("vrmonitor.exe");
        if (QFileInfo(monitor).isFile()) source = monitor;
    }
    const auto path = QDir::toNativeSeparators(source);
    HICON handle = nullptr;
    if (PrivateExtractIconsW(reinterpret_cast<LPCWSTR>(path.utf16()), 0, 96, 96,
                             &handle, nullptr, 1, 0) == 1 && handle) {
        icon = QImage::fromHICON(handle);
        DestroyIcon(handle);
    }
    if (icon.isNull()) icon = QFileIconProvider().icon(file).pixmap(96, 96).toImage();
    QBuffer png;
    png.open(QIODevice::WriteOnly);
    if (!icon.isNull() && icon.save(&png, "PNG"))
        app["image"] = QStringLiteral("data:image/png;base64,") + QString::fromLatin1(png.data().toBase64());
}
}

QVariantList AppSettings::apps() const
{
    if (m_appsLoaded) return m_apps;
    m_appsLoaded = true;
    QVariantList rows;
    if (m_values.contains("launcher")) {
        rows = QJsonDocument::fromJson(m_values.value("launcher").toByteArray()).toVariant().toList();
    } else {
        for (const QString name : {"VRChat", "SteamVR", "VRCFaceTracking"})
            rows << QVariantMap{{"name", name}, {"auto", true}};
    }
    const auto roots = steamRoots();
    for (const auto &row : rows) {
        auto app = row.toMap();
        if (app.value("auto").toBool()) {
            const QString name = app.value("name").toString();
            const QString exe = name == "SteamVR" ? "bin/win64/vrstartup.exe" : name + ".exe";
            for (const auto &root : roots) {
                const auto path = root + "/steamapps/common/" + name + "/" + exe;
                if (!QFileInfo(path).isFile()) continue;
                app["path"] = path;
                app["steam"] = name == "VRChat" ? "438100" : name == "SteamVR" ? "250820" : "3329480";
                break;
            }
            if (!app.contains("path") && name == "VRCFaceTracking") {
                for (const auto &dir : {qEnvironmentVariable("ProgramFiles"), qEnvironmentVariable("LOCALAPPDATA") + "/Programs"}) {
                    const auto path = dir + "/VRCFaceTracking/VRCFaceTracking.exe";
                    if (QFileInfo(path).isFile()) { app["path"] = path; break; }
                }
            }
        }
        decorate(app);
        m_apps << app;
    }
    return m_apps;
}

void AppSettings::saveApps()
{
    QVariantList rows;
    for (const auto &row : m_apps) {
        const auto app = row.toMap();
        QVariantMap saved{{"name", app.value("name")}};
        if (app.value("auto").toBool()) saved["auto"] = true;
        else saved["path"] = app.value("path");
        rows << saved;
    }
    store("launcher", QJsonDocument::fromVariant(rows).toJson(QJsonDocument::Compact));
    flush();
    emit appsChanged();
}

bool AppSettings::chooseApp(int index, const QUrl &file)
{
    const QFileInfo info(file.toLocalFile());
    if (index < -1 || index >= apps().size() || !info.isFile()
        || !QStringList{"exe", "lnk"}.contains(info.suffix().toLower())) return false;
    const auto name = index < 0 ? info.completeBaseName() : m_apps.at(index).toMap().value("name").toString();
    QVariantMap app{{"name", name}, {"path", info.absoluteFilePath()}};
    decorate(app);
    if (index < 0) m_apps.append(app);
    else m_apps[index] = app;
    saveApps();
    return true;
}

void AppSettings::removeApp(int index)
{
    if (index < 0 || index >= apps().size()) return;
    m_apps.removeAt(index);
    saveApps();
}

bool AppSettings::launchApp(int index) const
{
    if (index < 0 || index >= apps().size()) return false;
    const auto app = m_apps.at(index).toMap();
    const auto path = app.value("path").toString();
    if (!QFileInfo(path).isFile()) return false;
    if (app.contains("steam"))
        return QDesktopServices::openUrl(QUrl("steam://rungameid/" + app.value("steam").toString()));
    if (!QStringList{"exe", "lnk"}.contains(QFileInfo(path).suffix().toLower())) return false;
    return QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}
