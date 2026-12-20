#include "FollowStart.h"
#include <QProcess>
#include <QTimer>
#include <qt_windows.h>
#include <tlhelp32.h>

static bool sample(FollowStart::State &now)
{
    DWORD session;
    if (!ProcessIdToSessionId(GetCurrentProcessId(), &session)) return false;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W p{};
    p.dwSize = sizeof(p);
    const bool ok = Process32FirstW(snapshot, &p);
    if (ok) {
        do {
            const bool steam = !_wcsicmp(p.szExeFile, L"vrserver.exe");
            if (!steam && _wcsicmp(p.szExeFile, L"VRChat.exe")) continue;
            DWORD owner;
            if (ProcessIdToSessionId(p.th32ProcessID, &owner) && owner == session)
                (steam ? now.steam : now.chat) = p.th32ProcessID;
        } while (Process32NextW(snapshot, &p));
    }
    CloseHandle(snapshot);
    return ok;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto dir = app.applicationDirPath();
    const auto name = QStringLiteral("Local\\VRC-MenuTool.Watcher.") + QString::number(qHash(dir.toLower(), 0));
    HANDLE guard = CreateMutexW(nullptr, FALSE, reinterpret_cast<LPCWSTR>(name.utf16()));
    if (!guard || GetLastError() == ERROR_ALREADY_EXISTS) return 0;
    FollowStart::State previous;
    QTimer timer;
    auto poll = [&] {
        if (!FollowStart::enabled()) { app.quit(); return; }
        FollowStart::State now;
        if (!sample(now) || !previous.advance(now)) return;
        HANDLE menu = OpenEventW(SYNCHRONIZE, FALSE, L"Local\\VRC-MenuTool.Activate");
        if (menu) { CloseHandle(menu); return; }
        if (GetLastError() == ERROR_FILE_NOT_FOUND)
            QProcess::startDetached(dir + "/VRC-MenuTool.exe", {}, dir);
    };
    QObject::connect(&timer, &QTimer::timeout, &app, poll);
    timer.start(1000);
    QTimer::singleShot(0, &app, poll);
    const int result = app.exec();
    CloseHandle(guard);
    return result;
}
