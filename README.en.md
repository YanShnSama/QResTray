# QRes Tray

[简体中文](README.md) | **English**

<img src="resources/app_256.png" width="84" alt="QRes Tray icon" />

QRes Tray is a lightweight Windows system-tray utility for saving and quickly switching display resolutions and refresh rates. It turns the Win32 display-switching approach used by QRes into a modern Qt application: it lives in the notification area, shows no main window, and applies saved presets in one click.

> [!IMPORTANT]
> **Based on QRes. Unofficial project.** The display-mode enumeration, matching, and switching logic in this project is derived from QRes by Berend Engelbrecht (1997–2005). QRes is distributed under a BSD-style license; the original copyright notice and full license text are retained in [LICENSE-QRES.txt](LICENSE-QRES.txt) and explained in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). This project is not affiliated with the original QRes author and is not endorsed by them.
>
> **Takedown request.** If you are a rights holder and believe this project infringes your rights, please contact us through [GitHub Issues](../../issues) or the repository owner's contact method on GitHub. After review, the disputed code and release artifacts will be removed promptly.

`Windows 10/11` · `x64` · `C++17` · `Qt 5.15 Widgets` · `Windows 11 Fluent style` · `MIT`

![Preset management](docs/manager-dialog.png)

## Features

- **Lives in the tray**: no main window on startup; left-click or right-click the tray icon to open the menu.
- **Resolution presets**: each preset stores a target display, resolution, and refresh rate; click a menu item to apply it.
- **Preset management**: add, edit, and remove presets. Pick from modes actually reported by the display or type custom values, with a live support hint.
- **Multi-monitor aware**: choose and configure each display independently. Presets prefer the Windows device name and never make a secondary display primary.
- **Restore default resolution**: the first mode seen for each display is remembered as its restore point and is never overwritten by preset switches. Restore one display or all displays; a failed batch rolls back displays that were already changed.
- **Configurable interaction**: two independent switches in **Settings…** control “Confirm before switching” and “Show system notifications”. With confirmation off, a preset applies immediately; with notifications off, no tray balloons are sent.
- **Clear feedback**: distinguishes success, already-current, unsupported mode, missing display, driver rejection, and batch failure, with the reason shown in a tray balloon.
- **Portable by design**: `qres-presets.json` always lives next to the exe. Writes are atomic, damaged JSON is backed up, and nothing is written to the registry or `%APPDATA%`.
- **Windows 11 Fluent-style UI**: light cards, rounded controls and menus, the Windows 11 accent blue, a custom ToggleSwitch, and DWM rounded corners.

## Screenshots

| Tray menu | Edit preset | Settings |
| --- | --- | --- |
| ![Tray menu](docs/tray-menu.png) | ![Edit preset](docs/edit-dialog.png) | ![Settings](docs/settings-dialog.png) |

## Download and run

1. Download the latest `QResTray-<version>-win64-portable.zip` from [Releases](../../releases/latest).
2. Extract it to a directory the current user can write to, such as the Desktop or `D:\Tools\QResTray`. Avoid `C:\Program Files`, because the JSON config must be written next to the exe.
3. Run `QResTray.exe`. The first launch shows no main window; only a tray icon appears.

The release archive includes the Qt runtime, platform/style/image-format plugins, Simplified Chinese Qt translations, and the VC++ runtime. It does not require installing Qt, QRes, or the VC++ Redistributable. Supported runtime: Windows 10/11 x64.

## Usage

1. On first launch, the current mode of each active display is recorded as its “restore default resolution” baseline. To capture a new baseline, exit, back up and delete `qres-presets.json` next to the exe, then start again. This also removes user presets.
2. Open the tray menu:
   - Click a user preset. If “Confirm before switching” is on, a confirmation dialog appears first; after confirming, the target display is switched.
   - `Restore default resolution`: a single display shows one direct item; with multiple displays it is a submenu with individual restore items and `All displays`.
   - `Add preset…` / `Manage presets…`: maintain your own presets.
   - `Settings…`: control confirmation dialogs and system notifications.
   - `Exit`: quits the application. It does not undo a display mode that is already active.
3. Display modes are **temporary**: switching uses `CDS_FULLSCREEN` and does not write display settings to the registry. After signing out of or restarting Windows, the mode saved by Windows is restored.

### Settings

| Switch | Default | When on | When off |
| --- | --- | --- | --- |
| Confirm before switching | On | Ask for confirmation before applying a preset or restoring a display | Apply/restore immediately |
| Show system notifications | On | Show tray balloons for results and startup notices | Do not call `QSystemTrayIcon::showMessage()` |

“Save settings” writes the JSON immediately and takes effect at once. “Cancel” changes nothing. With both switches off, a failed switch is silent as well; keep “Show system notifications” on if you want error feedback. Fatal errors such as a failed config write or an unsupported future config version still use modal error dialogs.

## Relationship to QRes

The display core is a C++/Qt reimplementation of the approach used by QRes. It **does not call or bundle `QRes.exe`, and this repository does not contain the original QRes source tree**. The mapping is documented in [DisplayManager.cpp](src/core/DisplayManager.cpp):

| Aspect | Original QRes | QRes Tray |
| --- | --- | --- |
| Mode enumeration | Walk `EnumDisplaySettings` by increasing index and match width, height, refresh rate, and color depth exactly | Call `EnumDisplaySettingsExW` for the target display, keeping the same exact matching and “first match” semantics; 59 and 60 Hz are not merged automatically |
| Color depth | Reuse the current depth when none is specified | Presets do not store color depth; the target display's current depth is reused when switching |
| Switching API | `SwitchQResNT` uses `ChangeDisplaySettings`; no registry write by default, only with `/S` | `ChangeDisplaySettingsExW` with `CDS_FULLSCREEN` for temporary switching; never writes to the registry |
| Primary display | Primarily targets the primary device and uses `CDS_SET_PRIMARY` | Operates on a specific display via `deviceName`; never uses `CDS_SET_PRIMARY` on a secondary display, so it cannot make the secondary display primary |
| Multi-monitor and restore | No built-in presets or restore points | Adds per-display presets, first-seen restore points, reverse-order rollback on batch failure, and no index fallback for a missing named display |

Before switching, the app checks that the target device exists and enumerates for an exact match of width, height, refresh rate, and current color depth. An unsupported mode is never submitted to the driver. On failure, the original Win32 return code is preserved and shown in the tray balloon. Batch restore validates every target first, applies changes sequentially, and rolls back already-changed displays when a later change fails.

## Configuration file

The config file is always `qres-presets.json` next to the exe. Example:

```json
{
  "version": 1,
  "presets": [
    {
      "id": "7d7f5c25-9a6c-4ec6-8e66-72c883c77d5e",
      "name": "Work 1080p",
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

- `displayIndex` is zero-based; the UI labels displays as “Display 1, 2, …”. Presets created in the UI always include `deviceName`; a hand-written JSON entry may omit it and rely on the index. **If `deviceName` is present but that device does not exist, the app does not fall back to another display that happens to have the same index.**
- `settings` is backward compatible: when an older config omits it, both switches default to `true`. A wrongly typed individual field is ignored and mentioned in the load notice.
- All writes are committed atomically with `QSaveFile`; a failed write rolls back the in-memory state and reports an error. Invalid/corrupt JSON is first backed up as `qres-presets.json.invalid-<timestamp>.bak`. A `version` higher than the app supports is refused without overwriting the file.
- Only one instance may run per exe directory. The instance lock lives in the system temp directory; nothing is written to the registry or AppData.

## Build from source

Requirements: Windows 10/11 x64, CMake 3.16+, Qt 5.15.2 `msvc2019_64` (or a compatible Qt 5.15 MSVC x64 build), and Visual Studio 2019 or newer with the C++ desktop workload. This project was built and tested with Qt 5.15.2 and Visual Studio 2026 (MSVC 19.52).

From the repository root in PowerShell (assuming Qt is installed under `C:\Qt\5.15.2\msvc2019_64`):

```powershell
$qt = 'C:/Qt/5.15.2/msvc2019_64'

cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_PREFIX_PATH="$qt" -DBUILD_TESTING=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure

# Build dist\QResTray\ and the portable ZIP
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\package.ps1 `
  -QtDir $qt -BuildDir .\build -Config Release
```

- For Visual Studio 2019 use `-G "Visual Studio 16 2019"`; for VS 2026 use `-G "Visual Studio 18 2026"`.
- If `cmake` is not on `PATH`, use the CMake bundled with Visual Studio or run from a Visual Studio Developer PowerShell.
- Build only the application with `cmake --build build --config Release --target QResTray`; disable tests with `-DBUILD_TESTING=OFF`.
- Optional qmake project: [QResTray.pro](QResTray.pro) (run `qmake QResTray.pro && nmake` in an x64 MSVC developer prompt; builds the application only).
- Output is written to `build\bin\Release\QResTray.exe`. `build/`, `dist/`, and local `qres-presets.json` files are ignored by [.gitignore](.gitignore) and should not be committed.

### About a single-file exe

The installed Qt 5.15.2 package uses shared libraries, so the release asset is a portable folder plus a ZIP, not a single exe. [CMakeLists.txt](CMakeLists.txt) includes an opt-in `QRES_STATIC_QT=ON` option: with a self-built static Qt 5.15.2 (including the `qwindows` and `qwindowsvistastyle` plugins), it can link a true single-file executable. That static option has not been verified on the development machine. If you link Qt statically, check LGPL compliance for your distribution yourself.

## Testing

`ctest` runs three suites:

- **test_presetstore**: JSON round trips and indices, CRUD, invalid input, write-failure rollback, corrupt-file backup, future-version protection, restore-point semantics, and `settings` persistence/backward compatibility/bad-value fallback.
- **test_displaymanager**: active display and mode enumeration, no-op for the current mode, unsupported modes never submitted to the driver, no index fallback for a missing display, batch validation, and switch-code descriptions. Normal runs use only safe paths that do not change the desktop.
- **test_ui**: applies the real Windows 11 theme and briefly shows dialogs with automated clicks. Covers preset editing, add/edit/delete through the manager table, settings save/cancel/reload, direct switching with confirmation disabled, tray menu rebuilding, and notification branches.

The optional live round-trip test is skipped by default. When enabled, it switches to 1080p60/720p60 (not higher than the current resolution) and restores the original mode automatically. **It really changes the desktop mode**:

```powershell
$env:PATH = "C:\Qt\5.15.2\msvc2019_64\bin;$env:PATH"
$env:QRES_RUN_LIVE_DISPLAY_TEST = "1"
.\build\bin\Release\test_displaymanager.exe liveSwitchAndRestoreIsOptIn -v1
```

Development verification: CMake and qmake Release builds succeeded; all three `ctest -C Release` suites passed; the optional live round-trip test passed; the final ZIP started from a fresh extraction with Qt removed from `PATH` and wrote default settings and a restore point on first launch. The development environment has only one active display, so real multi-monitor hardware switching has not been physically tested.

## Project structure

```text
.
├─ CMakeLists.txt              Main CMake build (app, core library, UI library, tests, static Qt option)
├─ QResTray.pro                Optional qmake project (application only)
├─ src/
│  ├─ main.cpp                 Single-instance/tray checks, config loading, TrayApp startup
│  ├─ core/
│  │  ├─ Preset.h/.cpp         Preset, RestorePoint, AppSettings, range validation
│  │  ├─ PresetStore.h/.cpp    Atomic JSON I/O, backups/rollback, persisted settings
│  │  └─ DisplayManager.h/.cpp Win32 enumeration, exact matching, switching, batch rollback
│  └─ ui/
│     ├─ TrayApp.h/.cpp        Tray menu, confirmations, notifications, restore/settings actions
│     ├─ PresetEditDialog.h/.cpp   Add/edit preset dialog
│     ├─ PresetManagerDialog.h/.cpp Preset and restore-point table
│     ├─ SettingsDialog.h/.cpp Settings dialog
│     ├─ ToggleSwitch.h/.cpp   Custom Windows 11 style switch
│     └─ Theme.h/.cpp          Windows 11 Fluent theme
├─ resources/                  Icon, version resource, QRC, icon generator script
├─ tests/                      Three automated test suites
├─ docs/                       README screenshots
├─ scripts/package.ps1         Portable packaging (windeployqt + translations + VC++ CRT + ZIP)
├─ LICENSE                     MIT (original project code)
├─ LICENSE-QRES.txt            Full original QRes license
├─ THIRD_PARTY_NOTICES.md      Third-party components, Qt LGPL, runtime notes
└─ licenses/Qt-LICENSE.txt     Full Qt license text
```

## Known limitations

- Windows only. The release package is x64; Windows 7/8, ARM64, and 32-bit systems have not been tested.
- Modes are temporary and do not touch the registry. There is no “keep this mode unless confirmed within 15 seconds” timer. In the worst case, an unusable mode may require reconnecting the display or restarting Windows.
- Color depth is not a preset field; the display's current depth is always reused. Refresh rates match enumerated values exactly; 59 and 60 Hz are not merged.
- With both “Confirm before switching” and “Show system notifications” off, a failed switch is silent, although device-existence and mode-enumeration checks still run.
- The Windows 11 theme is a light Fluent-style theme. It does not follow system dark mode and does not enable Mica. Native title bars are drawn by Windows DWM.
- The multi-monitor path is implemented per `deviceName` and includes batch rollback logic, but it has not been physically validated on a dual-monitor setup in the development environment.
- No auto-start, pinned tray icon, or auto-update support. If Windows notifications are disabled or Focus Assist is enabled, tray balloons may be hidden by the OS.

## License, attribution, and takedown

- Original QRes Tray code is released under the [MIT License](LICENSE).
- QRes-derived parts remain under QRes's BSD-style license. The original copyright notice (Copyright (c) 1997–2005 Berend Engelbrecht) and the full license text are retained in [LICENSE-QRES.txt](LICENSE-QRES.txt); see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for details.
- Qt 5.15.2 dynamic libraries in the release package are distributed under LGPLv3; the full license text is in [licenses/Qt-LICENSE.txt](licenses/Qt-LICENSE.txt). The Microsoft Visual C++ runtime is provided under its redistributable terms.
- **This is an unofficial project and is not affiliated with the original QRes author.** If the QRes author or any rights holder believes this project infringes their rights, please let us know via [GitHub Issues](../../issues) or the maintainer's contact method on GitHub. After review, the disputed code, documentation, and release artifacts will be removed promptly.

Issues and pull requests are welcome.
