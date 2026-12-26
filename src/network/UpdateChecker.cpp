#include "UpdateChecker.h"
#include <memory>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QTimer>
#include <QSaveFile>
#include <QStandardPaths>
#include <QJsonObject>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QVersionNumber>

QNetworkReply *UpdateChecker::getAsset(const QUrl &url)
{
    QNetworkRequest request(url);
    request.setTransferTimeout(30000);
    request.setMaximumRedirectsAllowed(4);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::UserVerifiedRedirectPolicy);
    auto *reply = m_network.get(request);
    connect(reply, &QNetworkReply::redirected, reply, [reply](const QUrl &url) {
        if (url.scheme() == "https" && url.port(443) == 443 && url.userInfo().isEmpty()
            && (url.host() == "release-assets.githubusercontent.com" || url.host() == "github.com"))
            reply->redirectAllowed();
        else
            reply->abort();
    }, Qt::QueuedConnection);
    QTimer::singleShot(url.fileName() == "update.json" ? 20000 : 600000, reply, [reply] {
        if (reply->isRunning()) reply->abort();
    });
    return reply;
}

void UpdateChecker::check()
{
    if (m_busy || ready()) return;
    m_busy = true;
    m_available = false;
    m_status = tr("正在查询 GitHub 正式版本…");
    emit changed();
    QNetworkRequest request(QUrl("https://api.github.com/repos/AutumnZeroTwo/VRC-MenuTool/releases/latest"));
    request.setRawHeader("User-Agent", "VRC-MenuTool/" + version().toLatin1());
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setTransferTimeout(12000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    auto *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this,reply] {
        const auto code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        if (code == 200 && reply->error() == QNetworkReply::NoError) {
            process(code, reply->readAll());
            return;
        }
        // Shared IPs can exhaust GitHub's unauthenticated API quota.
        auto *fallback = getAsset(QUrl(repository() + "/releases/latest/download/update.json"));
        connect(fallback, &QNetworkReply::finished, this, [this, fallback, code] {
            fallback->deleteLater();
            if (fallback->error() == QNetworkReply::NoError
                && fallback->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200)
                process(200, fallback->readAll());
            else
                process(code, {});
        });
    });
}

void UpdateChecker::process(int code, const QByteArray &body)
{
    m_busy = m_available = false;
    m_url.clear();
    m_path.clear();
    if (code == 404) {
        m_status = tr("未找到正式版本。可在 GitHub 查看发布记录。");
    } else if (code == 403 || code == 429) {
        m_status = tr("GitHub 限制了本次请求，请稍后再试。");
    } else if (code != 200) {
        m_status = tr("无法检查更新，请检查网络后重试。");
    } else {
        const auto release = QJsonDocument::fromJson(body).object();
        static const QRegularExpression pattern(R"(^[vV]?([0-9]+\.[0-9]+(?:\.[0-9]+){0,2})$)");
        const auto tag = pattern.match(release.value("tag_name").toString().trimmed()).captured(1);
        qsizetype end = 0;
        const auto latest = QVersionNumber::fromString(tag, &end).normalized();
        if (latest.isNull() || end != tag.size() || release.value("draft").toBool()
            || release.value("prerelease").toBool()) {
            m_status = tr("无法识别正式版本，请查看 GitHub 发布记录。");
        } else {
            m_available = latest > QVersionNumber::fromString(version()).normalized();
            if (m_available) {
                selectInstaller(release);
                m_status = downloadable() ? tr("发现新版本 %1，可下载更新。").arg(tag)
                                          : tr("发现新版本 %1，请前往发布页下载。").arg(tag);
                if (m_notified != tag) {
                    m_notified = tag;
                    emit newVersion(tag);
                }
            } else {
                m_status = tr("当前已是最新版本。");
            }
        }
    }
    emit changed();
}

void UpdateChecker::selectInstaller(const QJsonObject &release)
{
    m_url.clear();
    const auto tag = release.value("tag_name").toString();
    const auto name = "VRC-MenuTool-" + tag + "-Windows-x64-Setup.exe";
    const auto expected = repository() + "/releases/download/" + tag + "/" + name;
    static const QRegularExpression hashPattern("^sha256:([a-fA-F0-9]{64})$");
    for (const auto &item : release.value("assets").toArray()) {
        const auto asset = item.toObject();
        if (asset.value("name") != name || asset.value("state") != "uploaded"
            || asset.value("browser_download_url") != expected) continue;
        const auto digest = hashPattern.match(asset.value("digest").toString()).captured(1);
        const auto size = asset.value("size").toInteger();
        if (digest.isEmpty() || size <= 0 || size > 256 * 1024 * 1024) continue;
        m_url = QUrl(expected);
        m_digest = QByteArray::fromHex(digest.toLatin1());
        m_size = size;
        return;
    }
}

bool UpdateChecker::verified(const QString &path) const
{
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    return file.open(QIODevice::ReadOnly) && file.size() == m_size
        && hash.addData(&file) && hash.result() == m_digest;
}

void UpdateChecker::download()
{
    if (!downloadable() || m_busy || ready()) return;
    const auto cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    const auto path = cache + "/updates/VRC-MenuTool-Setup.exe";
    auto output = std::make_shared<QSaveFile>(path);
    if (cache.isEmpty() || !QDir().mkpath(cache + "/updates") || !output->open(QIODevice::WriteOnly)) {
        m_status = tr("无法创建更新文件，请检查磁盘空间和权限。");
        emit changed();
        return;
    }
    m_busy = true;
    m_status = tr("正在下载安装包…");
    emit changed();
    auto *reply = getAsset(m_url);
    reply->setReadBufferSize(1024 * 1024);
    const auto consume = [this, reply, output] {
        const auto bytes = reply->readAll();
        if (output->pos() + bytes.size() > m_size || output->write(bytes) != bytes.size())
            return false;
        const auto status = tr("正在下载更新 %1%").arg(output->pos() * 100 / m_size);
        if (m_status != status) {
            m_status = status;
            emit changed();
        }
        return true;
    };
    connect(reply, &QIODevice::readyRead, this, [reply, consume] {
        if (!consume()) reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, path, output, consume] {
        const bool saved = reply->error() == QNetworkReply::NoError
            && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200
            && consume() && output->pos() == m_size && output->commit();
        reply->deleteLater();
        m_busy = false;
        if (saved && verified(path)) {
            m_path = path;
            m_status = tr("校验通过。点击安装将退出程序，更新完成后自动重启。");
        } else {
            if (saved) QFile::remove(path);
            m_status = tr("下载或校验失败，未安装。请重试或查看发布记录。");
        }
        emit changed();
    });
}

void UpdateChecker::install()
{
    if (m_busy || !ready() || !downloadable()) return;
    if (!verified(m_path)) {
        m_path.clear();
        m_status = tr("安装包校验失败，请重新下载。");
    } else if (QProcess::startDetached(m_path, {"/SILENT", "/NORESTART", "/VRCUPDATE=1",
                 "/DIR=" + QDir::toNativeSeparators(QCoreApplication::applicationDirPath())},
                 QFileInfo(m_path).absolutePath())) {
        QCoreApplication::quit();
        return;
    } else {
        m_status = tr("无法启动安装程序，请重试或手动安装。");
    }
    emit changed();
}
