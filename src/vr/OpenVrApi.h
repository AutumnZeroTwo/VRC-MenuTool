#pragma once

#include <QString>

/// openvr 运行时的动态加载器：不链接导入库，dll 缺失时所有查询都优雅失败。
namespace OpenVrApi {

/// 按「程序目录 → 本机 SteamVR 安装目录 → 系统 PATH」顺序加载 openvr_api.dll。
bool ensureLoaded();

/// dll 是否已成功加载。
bool isLoaded();

/// 实际加载到的 dll 完整路径（未加载时为空）。
QString dllPath();

} // namespace OpenVrApi
