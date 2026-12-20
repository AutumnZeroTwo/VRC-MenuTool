#pragma once
#include <QCoreApplication>
#include <QDir>
#include <QSettings>

namespace FollowStart {
inline const QString key = QStringLiteral("VRC-MenuTool-Follow");
inline const QString runPath = QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run");
inline QString program()
{
    return QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + "/VRC-MenuTool-Watcher.exe");
}
inline QString command() { return '"' + program() + '"'; }
inline bool enabled()
{
    QSettings run(runPath, QSettings::NativeFormat);
    run.sync();
    return run.value(key).toString().compare(command(), Qt::CaseInsensitive) == 0;
}

struct State {
    quint32 steam = 0, chat = 0;
    bool advance(State now) {
        const bool started = (now.steam && steam != now.steam) || (now.chat && chat != now.chat);
        *this = now;
        return started;
    }
};
}
