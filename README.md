# QRes Tray

**简体中文** | [English](README.en.md)

<img src="resources/app_256.png" width="84" alt="QRes Tray 图标" />

QRes Tray 是一个轻量的 Windows 系统托盘工具，用来保存并快速切换显示器的分辨率与刷新率。它把 QRes 的 Win32 显示模式切换思路做成了现代 Qt 应用：常驻托盘、无主窗口、预设一键切换。

> [!IMPORTANT]
> **基于 QRes 实现，非官方项目。** 本项目的显示模式枚举、匹配与切换逻辑源自 Berend Engelbrecht 的 QRes（1997–2005）。QRes 采用 BSD 风格许可；原版权声明和完整许可见 [LICENSE-QRES.txt](LICENSE-QRES.txt) 和 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。本项目与 QRes 原作者无关联，也不代表其认可。
>
> **侵权处理。** 如果你是权利人并认为本项目侵犯了你的权益，请通过本仓库的 [GitHub Issues](../../issues) 或仓库维护者的 GitHub 主页联系方式联系我们。核实后我们会立即删除相关代码和发布物。

`Windows 10/11` · `x64` · `C++17` · `Qt 5.15 Widgets` · `Win11 Fluent 风格` · `MIT`

![预设管理](docs/manager-dialog.png)

## 功能

- **托盘常驻**：启动后只显示托盘图标，不弹出主窗口；左键或右键打开菜单。
- **分辨率预设**：保存目标显示器、分辨率与刷新率；点击菜单项直接切换。
- **管理预设**：添加、编辑、删除预设；可从显示器实际支持的模式中选择，也可手动输入，并实时提示是否受支持。
- **多显示器**：每台显示器单独选择目标并设置分辨率；优先按 Windows 设备名定位，不会把副屏设成主显示器。
- **恢复默认分辨率**：程序首次识别到某台显示器时记录当时模式，之后一直保留；支持单独恢复和“全部显示器”批量恢复，批量失败会自动回滚已切换的显示器。
- **可配置交互**：在“设置…”中独立开关“切换前确认”和“显示系统通知”；关闭确认后立即切换，关闭通知后不再发送托盘气泡。
- **清晰反馈**：区分切换成功、已是目标模式、显示模式不受支持、目标显示器缺失、驱动拒绝等情况；失败原因以气泡提示。
- **绿色便携**：配置文件 `qres-presets.json` 固定在 exe 同目录；原子写入、损坏文件自动备份、不写注册表、不写 `%APPDATA%`。
- **Win11 Fluent 风格界面**：浅色卡片、圆角控件与菜单、Win11 强调蓝、自绘 ToggleSwitch 和 DWM 圆角。

## 界面

| 托盘菜单 | 编辑预设 | 设置 |
| --- | --- | --- |
| ![托盘菜单](docs/tray-menu.png) | ![编辑预设](docs/edit-dialog.png) | ![设置](docs/settings-dialog.png) |

## 下载与运行

1. 从 [Releases](../../releases/latest) 下载最新的 `QResTray-<版本>-win64-portable.zip`。
2. 解压到当前用户有写权限的目录，例如桌面或 `D:\Tools\QResTray`；不要放在 `C:\Program Files` 下，否则同目录 JSON 无法写入。
3. 双击 `QResTray.exe`。首次启动不会出现主窗口，只在系统托盘出现图标。

发布包已包含 Qt 运行库、平台/样式/图片格式插件、中文翻译和 VC++ 运行库，无需安装 Qt、QRes 或 VC++ Redistributable。运行环境为 Windows 10/11 x64。

## 使用

1. 首次启动时，程序把每台活动显示器当前的模式记录为“恢复默认分辨率”基准。想让新的模式成为默认值，可退出后备份并删除同目录的 `qres-presets.json` 再启动（会同时清空预设）。
2. 打开托盘菜单：
   - 点击某条用户预设：若“切换前确认”开启，会先弹出确认框；确认后切换对应显示器。
   - `恢复默认分辨率`：只有一台显示器时直接显示一项；多屏时是子菜单，可单独恢复或选择“全部显示器”。
   - `添加预设…` / `管理预设…`：维护自己的预设。
   - `设置…`：控制确认框和系统通知。
   - `退出`：退出程序，不会自动撤销已经生效的显示模式。
3. 显示模式是**临时模式**：切换使用 `CDS_FULLSCREEN`，不写入显示设置注册表；注销或重启 Windows 后会恢复系统保存的模式。

### 设置

| 开关 | 默认 | 开启时 | 关闭时 |
| --- | --- | --- | --- |
| 切换前确认 | 开 | 点击预设或恢复项后先弹确认框 | 直接执行切换/恢复 |
| 显示系统通知 | 开 | 通过托盘气泡反馈结果和启动提示 | 不调用 `QSystemTrayIcon::showMessage()` |

点击“保存设置”后立即写入 JSON 并生效；点击“取消”不改变配置。两个开关都关闭时，切换失败也不会有气泡；需要错误反馈时请至少保留“显示系统通知”。配置写盘失败、无法加载未来版本配置等致命错误仍会用模态错误框提示。

## 与 QRes 的关系

本项目的显示核心是对 QRes 思路的 C++/Qt 重实现，**不调用、不打包 `QRes.exe`，本仓库也不包含原始 QRes 源码树**。具体对应关系见 [DisplayManager.cpp](src/core/DisplayManager.cpp)：

| 方面 | 原版 QRes | QRes Tray |
| --- | --- | --- |
| 模式枚举 | 递增索引调用 `EnumDisplaySettings`，按宽、高、刷新率和色深精确匹配 | 对指定显示器调用 `EnumDisplaySettingsExW`，保持同样的精确匹配与“取第一个匹配项”语义；59/60 Hz 不自动合并 |
| 当前色深 | 未指定色深时沿用当前值 | 预设不保存色深，切换时沿用目标显示器当前色深 |
| 切换 API | `SwitchQResNT` 使用 `ChangeDisplaySettings`；默认不写注册表，`/S` 时才写 | 使用 `ChangeDisplaySettingsExW` + `CDS_FULLSCREEN` 临时切换，不写注册表 |
| 主显示器 | 原版主要面向主显示设备，使用 `CDS_SET_PRIMARY` | 按 `deviceName` 操作指定显示器；不对副屏使用 `CDS_SET_PRIMARY`，避免把副屏改成主屏 |
| 多显示器与恢复 | 无内置预设/恢复点 | 新增每屏预设、首次识别恢复点、批量失败逆序回滚、缺屏不回退同序号显示器 |

切换前会检查目标设备是否存在，并枚举是否存在完全匹配的宽高/刷新率/当前色深的模式；不支持的模式不会提交给驱动。切换失败时保留原始 Win32 返回码并在气泡中说明。批量恢复先校验全部目标，再逐台应用，中途失败则回滚已切换项。

## 配置文件

配置文件始终是 exe 同目录的 `qres-presets.json`。示例：

```json
{
  "version": 1,
  "presets": [
    {
      "id": "7d7f5c25-9a6c-4ec6-8e66-72c883c77d5e",
      "name": "工作 1080p",
      "displayIndex": 0,
      "deviceName": "\\\\.\\DISPLAY1",
      "width": 1920,
      "height": 1080,
      "refreshRate": 60
    }
  ],
  "restorePoints": [
    {
      "deviceName": "\\\\.\\DISPLAY1",
      "displayIndex": 0,
      "width": 2560,
      "height": 1440,
      "refreshRate": 240
    }
  ],
  "settings": {
    "confirmBeforeSwitch": true,
    "showNotifications": true
  }
}
```

- `displayIndex` 从 0 开始，界面显示为“显示器 1、2…”。界面创建的预设总会写入 `deviceName`；手写 JSON 可以省略它并只按序号定位。**写了 `deviceName` 但该设备不存在时不会回退到同序号的其他显示器。**
- `settings` 向后兼容：旧配置缺少它时两项默认都为 `true`；单个字段类型错误时仅忽略该字段并在加载提示中说明。
- 所有写入通过 `QSaveFile` 原子提交，写盘失败会回滚内存并提示。无效/损坏的 JSON 会先备份为 `qres-presets.json.invalid-<时间戳>.bak`；`version` 高于程序支持版本时拒绝启动且不覆盖原文件。
- 同一 exe 目录只允许一个实例，实例锁文件位于系统临时目录，不写注册表或 AppData。

## 从源码构建

要求：Windows 10/11 x64、CMake 3.16+、Qt 5.15.2 `msvc2019_64`（或兼容的 Qt 5.15 MSVC x64 构建）、Visual Studio 2019 及以上并安装 C++ 桌面工具链。本项目在 Qt 5.15.2 + Visual Studio 2026（MSVC 19.52）下实际构建并测试。

在仓库根目录打开 PowerShell（以下以 Qt 位于 `C:\Qt\5.15.2\msvc2019_64` 为例）：

```powershell
$qt = 'C:/Qt/5.15.2/msvc2019_64'

cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_PREFIX_PATH="$qt" -DBUILD_TESTING=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure

# 生成 dist\QResTray\ 和绿色 ZIP
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\package.ps1 `
  -QtDir $qt -BuildDir .\build -Config Release
```

- Visual Studio 2019 请用 `-G "Visual Studio 16 2019"`；VS 2026 用 `-G "Visual Studio 18 2026"`。
- 若 `cmake` 不在 `PATH`，可使用 Visual Studio 自带的 CMake，或从 Visual Studio Developer PowerShell 运行。
- 只构建程序：`cmake --build build --config Release --target QResTray`；不需要测试可设 `-DBUILD_TESTING=OFF`。
- 可选 qmake 工程：[QResTray.pro](QResTray.pro)（在 MSVC x64 开发者命令行中运行 `qmake QResTray.pro && nmake`，仅构建程序本体）。
- 构建产物在 `build\bin\Release\QResTray.exe`；`build/`、`dist/` 与本地 `qres-presets.json` 已被 [.gitignore](.gitignore) 忽略，不应提交到源码仓库。

### 关于单文件 exe

当前 Qt 5.15.2 预编译包是动态库版本，所以 Release 附件是“绿色目录 + ZIP”，不是单个 exe。仓库已在 [CMakeLists.txt](CMakeLists.txt) 中预留 `QRES_STATIC_QT=ON` 选项：如果自行准备静态 Qt 5.15.2（含 `qwindows` 与 `qwindowsvistastyle` 插件），可生成真正单文件 exe。该静态选项未在当前开发机验证；静态链接 Qt 时请自行确认 LGPL 合规要求。

## 测试

`ctest` 包含三组测试：

- **test_presetstore**：JSON 往返与序号、增删改、非法输入、写入失败回滚、损坏文件备份、未来版本保护、恢复点语义、`settings` 持久化/旧配置兼容/坏值回退。
- **test_displaymanager**：枚举活动显示器和模式、当前模式不切换、不支持模式不提交给驱动、缺屏不回退同序号显示器、批量校验与错误码；普通运行时只走不会改变桌面的安全路径。
- **test_ui**：应用真实 Win11 主题并短暂显示/自动点击对话框，覆盖预设编辑、管理表格增删改、设置开关保存/取消/回读、关闭确认后直接切换、托盘菜单、气泡分支等。

可选的真实切换往返测试默认跳过，运行时会先切到不高于当前分辨率的 1080p60/720p60，再自动恢复，**会真实修改桌面模式**：

```powershell
$env:PATH = "C:\Qt\5.15.2\msvc2019_64\bin;$env:PATH"
$env:QRES_RUN_LIVE_DISPLAY_TEST = "1"
.\build\bin\Release\test_displaymanager.exe liveSwitchAndRestoreIsOptIn -v1
```

开发机验证结果：CMake 与 qmake Release 构建通过；`ctest -C Release` 三组测试全部通过；可选真实往返测试通过；最终 ZIP 在清空 Qt `PATH` 的全新目录解压后可启动，首次启动正确写入默认设置与恢复点。开发环境只有一台活动显示器，所以多显示器的真实硬件切换尚未物理验证。

## 项目结构

```text
.
├─ CMakeLists.txt              CMake 主构建配置（程序、核心库、界面库、测试、静态 Qt 选项）
├─ QResTray.pro                可选的 qmake 工程（仅程序本体）
├─ src/
│  ├─ main.cpp                 单实例检查、托盘可用性检查、配置加载、启动 TrayApp
│  ├─ core/
│  │  ├─ Preset.h/.cpp         预设、恢复点、AppSettings 与范围校验
│  │  ├─ PresetStore.h/.cpp    JSON 原子读写、备份/回滚、设置持久化
│  │  └─ DisplayManager.h/.cpp Win32 枚举、精确匹配、切换、批量回滚
│  └─ ui/
│     ├─ TrayApp.h/.cpp        托盘菜单、确认框、通知、恢复与设置入口
│     ├─ PresetEditDialog.h/.cpp   添加/编辑预设
│     ├─ PresetManagerDialog.h/.cpp 管理预设与恢复点
│     ├─ SettingsDialog.h/.cpp 设置窗口
│     ├─ ToggleSwitch.h/.cpp   Win11 风格自绘开关
│     └─ Theme.h/.cpp          Win11 Fluent 主题
├─ resources/                  图标、版本资源、QRC 与图标生成脚本
├─ tests/                      三组自动化测试
├─ docs/                       README 截图
├─ scripts/package.ps1         绿色打包脚本（windeployqt + 翻译 + VC++ CRT + ZIP）
├─ LICENSE                     MIT（本项目原创代码）
├─ LICENSE-QRES.txt            QRes 原始许可全文
├─ THIRD_PARTY_NOTICES.md     第三方组件、Qt LGPL 与运行库说明
└─ licenses/Qt-LICENSE.txt     Qt 许可全文
```

## 已知限制

- 仅支持 Windows；发布包为 x64，未在 Windows 7/8/ARM64 或 32 位系统上验证。
- 显示模式为临时模式，不写注册表，也没有“15 秒内不确认就自动回滚”的计时器；极端情况下新画面不可用时，可能需要重新连接显示器或重启 Windows。
- 色深不是预设字段，始终沿用目标显示器当前色深；刷新率按枚举结果精确匹配，不做 59/60 Hz 自动合并。
- 同时关闭“切换前确认”和“显示系统通知”时，切换失败也不会有气泡反馈（设备存在性、模式枚举等校验仍会执行）。
- Win11 主题目前是浅色 Fluent 风格，不跟随系统深色模式，也没有启用 Mica 背景；原生标题栏由系统 DWM 绘制。
- 多显示器路径按 `deviceName` 实现并覆盖了批量回滚逻辑，但开发环境没有双屏硬件，未做真实多屏切换验证。
- 不提供开机自启、托盘图标固定、自动更新等功能。如果 Windows 关闭了应用通知或开启专注助手，系统可能隐藏托盘气泡。

## 许可、归属与删除声明

- 本项目原创代码采用 [MIT License](LICENSE)。
- 基于 QRes 的部分遵循其 BSD 风格许可，原始版权（Copyright (c) 1997–2005 Berend Engelbrecht）和许可全文保留在 [LICENSE-QRES.txt](LICENSE-QRES.txt)；详见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
- 预编译包中的 Qt 5.15.2 动态库遵循 LGPLv3，许可全文见 [licenses/Qt-LICENSE.txt](licenses/Qt-LICENSE.txt)；Microsoft Visual C++ 运行库按其可再发行条款随包提供。
- **本项目是非官方项目，与 QRes 原作者无关。** 如果 QRes 原作者或任何权利人认为本项目侵权，请通过 [GitHub Issues](../../issues) 或维护者的 GitHub 主页联系方式告知；核实后会立即删除相关代码、文档与发布物。

欢迎提交 Issue 或 Pull Request。
