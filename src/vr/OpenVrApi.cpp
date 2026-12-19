#include "OpenVrApi.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QSettings>
#include <QStringList>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "openvr.h"

namespace {

HMODULE g_module = nullptr;
QString g_path;

/// 读取 SteamVR 安装目录（注册表里由 SteamVR 自己写入）。
QString steamVrInstallDir()
{
    QSettings registry(QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\Valve\\OpenVR"),
                       QSettings::NativeFormat);
    return registry.value(QStringLiteral("InstallPath")).toString();
}

/// 生成候选 dll 路径列表，按优先级排列。
QStringList candidatePaths()
{
    QStringList paths;
    const QString appDir = QCoreApplication::applicationDirPath();
    if (!appDir.isEmpty()) {
        paths << appDir + QStringLiteral("/openvr_api.dll");
    }
    const QString runtime = steamVrInstallDir();
    if (!runtime.isEmpty()) {
        paths << runtime + QStringLiteral("/bin/win64/openvr_api.dll");
        paths << runtime + QStringLiteral("/bin/win32/openvr_api.dll");
    }
    paths << QStringLiteral("openvr_api.dll");
    return paths;
}

/// 取导出函数地址（dll 未加载时返回 nullptr）。
template <typename Fn>
Fn resolve(const char *name)
{
    HMODULE module = OpenVrApi::ensureLoaded() ? g_module : nullptr;
    return module ? reinterpret_cast<Fn>(reinterpret_cast<void *>(GetProcAddress(module, name)))
                  : nullptr;
}

} // namespace

namespace OpenVrApi {

bool ensureLoaded()
{
    if (g_module) {
        return true;
    }
    const QStringList paths = candidatePaths();
    for (const QString &path : paths) {
        if (path.contains(QLatin1Char('/')) && !QFileInfo::exists(path)) {
            continue;
        }
        HMODULE module = LoadLibraryW(reinterpret_cast<LPCWSTR>(path.utf16()));
        if (module) {
            g_module = module;
            g_path = path;
            return true;
        }
    }
    return false;
}

bool isLoaded()
{
    return g_module != nullptr;
}

QString dllPath()
{
    return g_path;
}

} // namespace OpenVrApi

extern "C" {

bool VR_IsHmdPresent()
{
    using Fn = bool (*)();
    Fn fn = resolve<Fn>("VR_IsHmdPresent");
    return fn ? fn() : false;
}

bool VR_IsRuntimeInstalled()
{
    using Fn = bool (*)();
    Fn fn = resolve<Fn>("VR_IsRuntimeInstalled");
    return fn ? fn() : false;
}

bool VR_GetRuntimePath(char *pchPathBuffer, uint32_t unBufferSize, uint32_t *punRequiredBufferSize)
{
    using Fn = bool (*)(char *, uint32_t, uint32_t *);
    Fn fn = resolve<Fn>("VR_GetRuntimePath");
    return fn ? fn(pchPathBuffer, unBufferSize, punRequiredBufferSize) : false;
}

const char *VR_GetVRInitErrorAsSymbol(vr::EVRInitError error)
{
    using Fn = const char *(*)(vr::EVRInitError);
    Fn fn = resolve<Fn>("VR_GetVRInitErrorAsSymbol");
    return fn ? fn(error) : "openvr-not-loaded";
}

const char *VR_GetVRInitErrorAsEnglishDescription(vr::EVRInitError error)
{
    using Fn = const char *(*)(vr::EVRInitError);
    Fn fn = resolve<Fn>("VR_GetVRInitErrorAsEnglishDescription");
    return fn ? fn(error) : "openvr-not-loaded";
}

void *VR_GetGenericInterface(const char *pchInterfaceVersion, vr::EVRInitError *peError)
{
    using Fn = void *(*)(const char *, vr::EVRInitError *);
    Fn fn = resolve<Fn>("VR_GetGenericInterface");
    if (!fn) {
        if (peError) {
            *peError = vr::VRInitError_Init_InstallationNotFound;
        }
        return nullptr;
    }
    return fn(pchInterfaceVersion, peError);
}

bool VR_IsInterfaceVersionValid(const char *pchInterfaceVersion)
{
    using Fn = bool (*)(const char *);
    Fn fn = resolve<Fn>("VR_IsInterfaceVersionValid");
    return fn ? fn(pchInterfaceVersion) : false;
}

uint32_t VR_GetInitToken()
{
    using Fn = uint32_t (*)();
    Fn fn = resolve<Fn>("VR_GetInitToken");
    return fn ? fn() : 0;
}

uint32_t VR_InitInternal(vr::EVRInitError *peError, vr::EVRApplicationType eApplicationType)
{
    using Fn = uint32_t (*)(vr::EVRInitError *, vr::EVRApplicationType);
    Fn fn = resolve<Fn>("VR_InitInternal");
    if (!fn) {
        if (peError) {
            *peError = vr::VRInitError_Init_InstallationNotFound;
        }
        return 0;
    }
    return fn(peError, eApplicationType);
}

uint32_t VR_InitInternal2(vr::EVRInitError *peError, vr::EVRApplicationType eApplicationType,
                          const char *pStartupInfo)
{
    using Fn = uint32_t (*)(vr::EVRInitError *, vr::EVRApplicationType, const char *);
    Fn fn = resolve<Fn>("VR_InitInternal2");
    if (!fn) {
        if (peError) {
            *peError = vr::VRInitError_Init_InstallationNotFound;
        }
        return 0;
    }
    return fn(peError, eApplicationType, pStartupInfo);
}

void VR_ShutdownInternal()
{
    using Fn = void (*)();
    Fn fn = resolve<Fn>("VR_ShutdownInternal");
    if (fn) {
        fn();
    }
}

} // extern "C"
