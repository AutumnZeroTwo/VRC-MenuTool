#include "UpdateChecker.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QVersionNumber>

void UpdateChecker::check()
{
    if (m_busy) return;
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
        process(code, reply->readAll());
        reply->deleteLater();
    });
}

void UpdateChecker::process(int code, const QByteArray &body)
{
    m_busy = m_available = false;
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
            m_status = m_available ? tr("发现新版本 %1，点击下方按钮查看。").arg(tag)
                                   : tr("当前已是最新版本。");
        }
    }
    emit changed();
}
