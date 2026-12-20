#pragma once

#include <QWinEventNotifier>
#include <qt_windows.h>

// Local\\ 按 Windows 登录会话隔离。自动复位事件会保留主窗口就绪前收到的唤回请求。
class SingleInstance
{
public:
    explicit SingleInstance(const wchar_t *name = L"Local\\VRC-MenuTool.Activate")
    {
        m_event = CreateEventW(nullptr, FALSE, FALSE, name);
        if (!m_event) return;
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            m_result = SetEvent(m_event) ? Forwarded : Error;
            CloseHandle(m_event);
            m_event = nullptr;
            return;
        }
        m_result = Primary;
    }

    ~SingleInstance()
    {
        if (m_event) CloseHandle(m_event);
    }
    Q_DISABLE_COPY(SingleInstance)

    enum Result { Error, Primary, Forwarded };
    Result result() const { return m_result; }
    HANDLE event() const { return m_event; }

private:
    HANDLE m_event = nullptr;
    Result m_result = Error;
};
