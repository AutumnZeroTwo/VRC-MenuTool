#pragma once
#include <qt_windows.h>
#include <tlhelp32.h>

inline bool runningInSession(const wchar_t *exe)
{
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    DWORD session = 0;
    bool found = false;
    if (ProcessIdToSessionId(GetCurrentProcessId(), &session) && Process32FirstW(snapshot, &entry)) {
        do {
            DWORD owner = 0;
            if (!_wcsicmp(entry.szExeFile, exe)
                && ProcessIdToSessionId(entry.th32ProcessID, &owner) && owner == session) {
                found = true;
                break;
            }
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return found;
}
