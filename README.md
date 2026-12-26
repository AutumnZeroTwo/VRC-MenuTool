# VRC-MenuTool

在 Windows 桌面和 SteamVR 中操作 VRChat 模型的表情菜单。桌面和头显共用菜单与参数状态，可以分别调整圆盘、字体和图标大小。Unity 导出器可以把菜单、参数类型和图标打成一个 `.avtrmenu` 文件。

**作者 Autumn零二** · [项目仓库](https://github.com/AutumnZeroTwo/VRC-MenuTool) · [非商业源码许可](LICENSE)

## v1.1.1 更新

本次重新发布加入自动检查和应用内更新。原 v1.1.1 用户需手动覆盖安装一次。

未绑定模型时只在圆盘提示，不再自动打开详细设置。需要绑定时，点击圆盘「导入绑定」。

VR 菜单最高刷新率限制为 72 Hz，标准模式保持约 30 Hz。画面静止时复用纹理，减少重复绘制和上传。Unity 导出插件沿用 v1.0，无需重新导出菜单。

## 安装与首次使用

1. 在 [v1.1.1 下载页](https://github.com/AutumnZeroTwo/VRC-MenuTool/releases/tag/v1.1.1) 的 Assets 中下载 `VRC-MenuTool-v1.1.1-Windows-x64-Setup.exe`，适用于 Windows 10/11 x64。已有旧版时，先右键系统托盘中的菜单图标，选择「退出程序」。
2. 运行安装包，按向导完成安装。从开始菜单打开 VRC-MenuTool，默认显示「待导入绑定」。想先试手感，点「离线测试」。测试页不发送 OSC，也不保存参数。
3. **已有 .avtrmenu 文件** 时直接点「导入绑定」，选择菜单包并确认模型 ID。无需解压，也无需安装 Unity 插件。需要自己导出菜单时，按下节操作。
4. 在 VRChat 中开启 OSC 并切换模型。默认向本机 UDP 9000 发送参数，从 9001 接收。首次收到未绑定模型的 ID 时，应用会在导出目录中匹配同一蓝图 ID 的菜单包。
5. 未自动匹配时，圆盘提示「请绑定当前模型」，不会自动弹出详细设置。按住 **Alt** 点击圆盘「导入绑定」，再点击「导入菜单并绑定」选择文件并确认模型 ID。没有蓝图 ID 的包或旧版 JSON 可手动绑定。导入旧 JSON 前，保留同目录的图标和参数文件。

## Unity 导出插件

在已安装 VRChat Avatars SDK 的 Unity 工程中，先备份项目，移除旧版单文件导出脚本，避免类名重复。双击安装目录 `Unity` 文件夹中的 `VrcMenuExporter-模型菜单导出.unitypackage`，或从 [发布页单独下载插件](https://github.com/AutumnZeroTwo/VRC-MenuTool/releases/download/v1.1.1/VrcMenuExporter-v1.0.unitypackage)。在 Unity 中确认导入全部文件，等待编译完成。

### 手动导出

1. 打开 **零二Tools → 模型菜单导出 → 设置 VRChat 菜单导出目录**。默认目录是「文档/VRC-MenuTool/Menus」，同一 Windows 用户下与菜单应用共用目录设置。
2. 在场景中选中模型，点 **零二Tools → 模型菜单导出 → 导出 VRChat 菜单包**，将 `.avtrmenu` 保存到该目录。模型已有蓝图 ID 时会一并导出。
3. 等待应用扫描。已绑定的模型如需更新，请在「绑定管理」中选择「更换菜单」。导出失败时查看 Unity Console。

### 构建成功时自动导出

1. 选中带有 VRC Avatar Descriptor 的模型根对象，点 **零二Tools → 模型菜单导出 → 为选中模型添加构建导出**。也可以通过「添加组件」搜索「模型菜单导出」。每个模型只保留一个启用的导出组件。
2. 在组件中设置可选文件名，并选择构建副本使用「空菜单」或「指定公开菜单」。选后者时，指定独立的公开菜单资产，每页最多 8 项，不能引用原菜单或其子菜单。
3. 退出播放模式，通过 VRChat SDK 构建模型。插件在构建副本上替换菜单，原工程菜单继续保留。构建成功后在导出目录中检查新包，再确认应用内的绑定。
4. 替换菜单会改变上传模型在游戏内可见的菜单。它不会加密模型、动画或参数。请保管好原菜单包，勿将私人菜单随模型分享。

## 管理模型

- **重命名**　在「模型绑定」中为各个模型设置最多 48 个字符的名称。文件名和模型 ID 仍然可见。更换菜单保留名称，清空名称恢复显示文件名。
- **更换菜单**　可直接为未在游戏中使用的模型指定新菜单。导入后菜单内容已复制进本地数据库，移动原文件不影响使用。解除绑定会移除该条绑定及名称，保留参数记忆，并暂停该模型自动绑定。
- **导出目录**　应用约每 3 秒扫描一次目录顶层。使用「更改目录」或 Unity 的 **零二Tools → 模型菜单导出 → 设置 VRChat 菜单导出目录**，两端共用同一设置。请选择可信目录。多个有效包的蓝图 ID 相同时，优先取修改时间最新的一份。已有绑定不会被自动覆盖。
- **参数记忆**　每个模型有 8 个独立槽位。在「快捷设置 → 模型参数记忆」中选择槽位，等待同步完成后使用「保持当前参数」。应用记忆时，仅向当前菜单仍匹配的参数发送 OSC 值。切换模型不会自动应用记忆。

### 备份和迁移

在详细设置中选择「备份菜单库」，保存带日期的 SQLite 文件。恢复前退出程序，先备份目标电脑已有的库，再将备份副本命名为 `menu-library.sqlite` 放到 `%LOCALAPPDATA%\VRC-MenuTool\VRC-MenuTool` 下。恢复会替换整库。应用外观和启动列表保存在 `settings.ini`，共享导出目录保存在 `export-folder.txt`，两者单独迁移。

## 桌面与 VR 操作

| 操作 | 方法 |
| --- | --- |
| 桌面菜单 | 左键选择，右键返回，按钮按住生效。默认穿透时下层窗口也会收到点击。按住 Alt 独占操作或拖动圆盘中心。 |
| 桌面键盘 | 1–8 选项目，0 选返回，主菜单 9 选设置，Enter 触发。详细设置 → 桌面操作可关闭或恢复桌面尺寸。 |
| 最小化或恢复 | 按住 Ctrl，0.4 秒内按两次 R。全局注册成功时也会占用单次 Ctrl+R，可限制为仅 VRChat 运行时启用。 |
| 调整外观 | 齿轮 → 菜单设置。圆盘、字体和图标大小在桌面与头显分别保存。头显的物理尺寸和位置在 VR 设置中调整。 |
| 连接头显 | 先自行启动 SteamVR 并确认手柄跟踪正常，再在「OSC 与 SteamVR」点击「连接 VR」。应用仅连接已运行的 SteamVR。 |
| 头显菜单 | 按住左扳机，0.4 秒内双击右扳机显示或隐藏。右摇杆指向选项，回中确认，按住型按钮用右扳机操作。 |
| 查看版本 | 点详细设置底部的 **by:Autumn零二**。程序启动约 10 秒后及每 6 小时自动检查 GitHub 正式版。发现新版时托盘会提醒。点击详细设置底部的更新提示，选择「下载更新」，校验通过后点击「安装并重启」。检查不会上传模型或参数。 |

若未识别模型，先确认 VRChat 已启用 OSC，并检查本机 UDP 9001 是否被其他工具占用。若头显看不到菜单，先确认手柄跟踪，再尝试标准纹理模式。排查故障请在重启前复制程序目录下的 `qt.log`，对外分享前请隐去个人路径和模型信息。

## 跟随 SteamVR 或 VRChat 启动

「详细设置 → 桌面操作」中的「键盘控制菜单」可选择「仅在 VRChat 运行时启用」。此限制默认关闭，独立于双击 Ctrl+R 的限制。

「跟随 SteamVR 或 VRChat 启动」默认开启，手动关闭后会记住选择。Windows 登录时也会运行同目录的 `VRC-MenuTool-Watcher.exe`。它每秒检查当前会话的 SteamVR 服务（vrserver.exe）和 VRChat.exe。任一启动时打开菜单，不会启动游戏或 SteamVR，也不会弹出已收起的菜单。

托盘退出后，监听仍保留，直到下次有目标程序启动才重新打开菜单。关闭开关可停止监听并取消登录启动。移动安装目录前请先关闭开关，移动后重新开启。

## 快速选择与返回顶层

在「详细设置 → 桌面操作」开启「快速选择模式」（默认关闭），数字键可直接触发菜单项，按住型按钮随对应数字键松开复位。调节百分比或方向时仍用回车应用、0 取消。

鼠标按住「返回」、键盘长按 0、VR 摇杆持续指向「返回」或在该项按住扳机 0.6 秒可直接回到顶层。短按返回上一层，普通键盘模式短按 0 后仍需回车确认。

调节百分比时按 ↑ 或 → 增加，按 ↓ 或 ← 减少，点按调整 1 个百分点。方向控件支持同时按两个方向键斜向移动。长按连续调整，松开停止。键盘控制不会拦截前台程序的按键，打字时可先收起圆盘。

## 收起、退出与卸载

- 点击任务栏预览的 × 或按 Alt+F4 可收起圆盘。单击托盘图标或再次启动应用可恢复。
- 右键托盘图标选择「退出程序」关闭菜单。若不希望它跟随游戏重新打开，请先在「桌面操作」关闭跟随启动。
- 卸载前先退出菜单，再到 Windows 设置的「应用」中找到 VRC-MenuTool 并卸载。卸载会移除本安装目录对应的登录监听项，保留个人菜单库、设置及导出包。Unity 工程里的插件需要单独管理。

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
- 仓库内提供源码，安装包在 Releases 中发布。构建工具从 SVG 和绘制代码生成备用图标、提示音，实际显示可能与使用本地素材的构建不同。用户导入的模型图标直接从菜单包读取。
- 启动时保留部署目录的 DLL 和插件。检查更新需要可用的 Qt TLS 后端。离屏测试不依赖头显，不能替代 SteamVR 实机测试。

安装包使用 Inno Setup 7。将部署好的运行文件、许可证、离线说明和 Unity 插件放入干净的 `bin` 目录，图标放在同级的 `art/assets` 中，运行 `ISCC /DPayload=完整的bin目录路径 installer.iss`。发布前检查目录内没有个人数据或测试文件。

## 许可

本项目源码公开，允许非商业使用、修改和分享，须保留原作者署名、著作权声明和许可文本。修改版应说明改动。未经书面许可禁止商用。详见 [LICENSE](LICENSE)。第三方组件遵循各自许可，包括 [Qt](https://www.qt.io/licensing/)、[FluentUI](https://github.com/zhuzichu520/FluentUI/blob/main/LICENSE)、[OpenVR](https://github.com/ValveSoftware/openvr/blob/v2.15.6/LICENSE) 和 [zlib](https://zlib.net/zlib_license.html)。本工具为独立项目，与 VRChat 官方无隶属关系。
