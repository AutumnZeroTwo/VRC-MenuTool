# VRC-MenuTool

在 Windows 桌面和 SteamVR 中操作 VRChat 模型的表情菜单。桌面和头显共用菜单、参数状态与外观设置。Unity 导出器可以把菜单、参数类型和图标打成一个 `.avtrmenu` 文件。

**作者 Autumn零二** · [项目仓库](https://github.com/AutumnZeroTwo/VRC-MenuTool) · [非商业源码许可](LICENSE)

## 快速开始

1. 从源码构建 Windows 应用，见下方构建步骤。运行 `build/bin/VRC-MenuTool.exe`。默认显示「待导入绑定」空页，不附带任何模型菜单。点「导入绑定」打开设置，或点「离线测试」试用开关、按住、百分比和方向控件。测试页不发送 OSC，不保存参数，返回即可退出。再次运行同一程序可以唤回圆盘。
2. 把 [VrcMenuExporter.cs](unity/Editor/VrcMenuExporter.cs) 放进已安装 VRChat Avatars SDK 的 Unity 工程的 `Assets/Editor` 目录。替换已有同名脚本，避免重复定义。
3. 在场景中选中模型，点 **Tools → 导出 VRChat 菜单包**。保存到默认的「文档/VRC-MenuTool/Menus」。如果图标导出失败，查看 Unity 控制台的提示。
4. 在 VRChat 开启 OSC，切换到该模型。应用识别到未绑定的模型时会按包内蓝图 ID 匹配。默认发送到本机 UDP 9000，接收端口为 9001。请避免其他工具占用接收端口。
5. 未自动匹配时，按住 **Alt** 点击圆盘齿轮，打开 **详细设置 → 绑定管理**。点击「绑定菜单」选择文件，确认目标模型 ID。没有蓝图 ID 的包或旧版 JSON 可手动绑定。导入旧 JSON 前，保留同目录的图标和参数文件。

## 管理模型

- **重命名**　在「模型绑定」中为各个模型设置最多 48 个字符的名称。文件名和模型 ID 仍然可见。更换菜单保留名称，清空名称恢复显示文件名。
- **更换菜单**　可直接为未在游戏中使用的模型指定新菜单。导入后菜单内容已复制进本地数据库，移动原文件不影响使用。解除绑定会移除该条绑定及名称，保留参数记忆，并暂停该模型自动绑定。
- **导出目录**　应用约每 3 秒扫描一次目录顶层。使用「更改目录」或 Unity 的 **Tools → 设置 VRChat 菜单导出目录**，两端共用同一设置。请选择可信目录。多个有效包的蓝图 ID 相同时，优先取修改时间最新的一份。已有绑定不会被自动覆盖。
- **参数记忆**　每个模型有 8 个独立槽位。在「快捷设置 → 模型参数记忆」中选择槽位，等待同步完成后使用「保持当前参数」。应用记忆时，仅向当前菜单仍匹配的参数发送 OSC 值。切换模型不会自动应用记忆。

### 备份和迁移

在详细设置中选择「备份菜单库」，保存带日期的 SQLite 文件。恢复前退出程序，先备份目标电脑已有的库，再将备份副本命名为 `menu-library.sqlite` 放到 `%LOCALAPPDATA%\VRC-MenuTool\VRC-MenuTool` 下。恢复会替换整库。应用外观和启动列表保存在 `settings.ini`，共享导出目录保存在 `export-folder.txt`，两者单独迁移。

## 桌面与 VR 操作

| 操作 | 方法 |
| --- | --- |
| 桌面菜单 | 左键选择，右键返回，按钮按住生效。默认穿透时下层窗口也会收到点击。按住 Alt 独占操作或拖动圆盘中心。 |
| 最小化或恢复 | 按住 Ctrl，0.4 秒内按两次 R。全局注册成功时也会占用单次 Ctrl+R，可限制为仅 VRChat 运行时启用。 |
| 调整外观 | 齿轮 → 菜单设置。圆盘、字体和图标大小在桌面与头显间同步。头显的物理尺寸和位置在 VR 设置中调整。 |
| 连接头显 | 先自行启动 SteamVR 并确认手柄跟踪正常，再在「OSC 与 SteamVR」点击「连接 VR」。应用仅连接已运行的 SteamVR。 |
| 头显菜单 | 按住左扳机，0.4 秒内双击右扳机显示或隐藏。右摇杆指向选项，回中确认，按住型按钮用右扳机操作。 |
| 查看版本 | 点详细设置底部的 **by:Autumn零二**。手动检查更新时查询 GitHub 最新正式版。不会自动下载安装，也不会上传模型或参数。 |

若未识别模型，先确认 VRChat 已启用 OSC，并检查本机 UDP 9001 是否被其他工具占用。若头显看不到菜单，先确认手柄跟踪，再尝试标准纹理模式。排查故障请在重启前复制程序目录下的 `qt.log`，对外分享前请隐去个人路径和模型信息。

## 从源码构建

已验证环境为 Windows x64、Qt 6.7.2 MinGW 64 位、MinGW 11.2、CMake 3.29 和 Ninja。安装 Qt Quick、QML、SVG、Multimedia、Network、SQL、SQLite 驱动及 Qt Test。MinGW 工具链需要提供 zlib。将 Qt 的 bin、MinGW 的 bin、CMake 和 Ninja 加入 PATH。

在 PowerShell 中执行，按实际位置修改 Qt 路径。

```powershell
git clone https://github.com/AutumnZeroTwo/VRC-MenuTool.git
git clone https://github.com/zhuzichu520/FluentUI.git
git -C FluentUI checkout 3e28c42e1cb715f6aa89f1dac2a235197ed42b1f
Set-Location VRC-MenuTool
$qt = "C:/Qt/6.7.2/mingw_64"
$env:PATH = "$qt/bin;C:/Qt/Tools/mingw1120_64/bin;$env:PATH"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$qt" -DVRCHATTOOL_TESTS=ON
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
windeployqt --qmldir qml build/bin/VRC-MenuTool.exe
```

- [FluentUI](https://github.com/zhuzichu520/FluentUI) 默认与本项目同级，也可用 `-DFLUENTUI_DIR=路径` 指定源码目录。
- 首次配置自动下载 [OpenVR v2.15.6](https://github.com/ValveSoftware/openvr/tree/v2.15.6) 的头文件并核验 SHA-256。离线时用 `-DOPENVR_DIR=路径` 指向包含 `openvr.h` 的目录。VR 功能需要运行时能找到 64 位 `openvr_api.dll`。
- 仓库只提供源码。构建工具从 SVG 和绘制代码生成备用图标、提示音，实际显示可能与使用本地素材的构建不同。用户导入的模型图标直接从菜单包读取。
- 启动时保留部署目录的 DLL 和插件。检查更新需要可用的 Qt TLS 后端。离屏测试不依赖头显，不能替代 SteamVR 实机测试。

## 许可

本项目源码公开，允许非商业使用、修改和分享，须保留原作者署名、著作权声明和许可文本。修改版应说明改动。未经书面许可禁止商用。详见 [LICENSE](LICENSE)。第三方组件遵循各自许可，包括 [Qt](https://www.qt.io/licensing/)、[FluentUI](https://github.com/zhuzichu520/FluentUI/blob/main/LICENSE)、[OpenVR](https://github.com/ValveSoftware/openvr/blob/v2.15.6/LICENSE) 和 [zlib](https://zlib.net/zlib_license.html)。本工具为独立项目，与 VRChat 官方无隶属关系。
