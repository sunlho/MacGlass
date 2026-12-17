# MacGlass Agent Guide

## 仓库定位
- **活跃主线**：Qt 6 / C++20 / QML 原生实现，源码在 `src/`，构建输出在 `build-qt/`。
- **历史参考**：根目录 `main.js`、`preload.js`、`renderer/` 为旧版 Electron 实现，用于 1:1 复刻视觉细节与交互行为；`services/` 下的原生桥接与脚本在迁移期随 Qt 包一起分发。
- 迁移进度与模块清单见 `QT_MIGRATION_TODO.md`。

## 工具链与首次初始化
本机工具链固定由 `CMakePresets.json` 与 `cmake/conan-mingw64.profile` 定义（Qt 6.12.1 MinGW 15.1.0 + Ninja + Conan 2 + Inno Setup）。

首次构建或修改 `conanfile.py` 后，在仓库根目录（PowerShell）执行：
```powershell
conan install . --profile:all=cmake/conan-mingw64.profile --build=missing
cmake --preset qt-mingw-release
```
需要 Debug 构建时，改用 `-s build_type=Debug` 与 `cmake --preset qt-mingw-debug`。

## 日常构建
- **Release 增量构建**（最常用）：
  ```powershell
  cmake --build build-qt/Release --target MacGlass -j 8
  ```
  产物：`build-qt/Release/MacGlass.exe`。
- **Debug 增量构建**：
  ```powershell
  cmake --build build-qt/Debug --target MacGlass -j 8
  ```
- **单模块调试**：启动时可传入 `--module=dock`、`--module=menubar`、`--module=launchpad` 或 `--module=settings`。

### 链接与运行注意事项
- **文件占用**：`MacGlass.exe` 运行期间无法覆盖链接（`ld.exe: cannot open output file MacGlass.exe: Permission denied`）。由于 MacGlass 会隐藏 Windows 原生任务栏，请由用户通过菜单正常退出 MacGlass（自动恢复任务栏），再执行重新链接，避免强制结束进程。
- **QML 注册**：在 `src/qml/` 下新增 `.qml` 文件后，必须同步添加到 `src/CMakeLists.txt` 的 `qt_add_qml_module(MacGlass ... QML_FILES ...)` 中。
- **QML 属性与启动验证**：
  - `font.pixelSize` 必须为整数（严禁直接照搬 CSS 的 `12.5`、`10.5` 等小数，否则运行时会触发 `Invalid property assignment: int expected` 导致窗口加载失败并直接退出）；`Row`/`Column` 定位器子项不得绑定 `anchors.baseline` 等垂直锚点，需基线对齐时改用 `RowLayout` + `Layout.alignment: Qt.AlignBaseline`。
  - 修改或新增 QML 后，链接完成应用临时隔离的 `APPDATA`（写入 `MacGlass\workspace\state.json` 且 `"hideWindowsTaskbar": false`，不干扰系统任务栏）配合 `QT_FORCE_STDERR_LOGGING=1` 冒烟启动对应 `--module=...`，确认无 QML 加载错误后再交付。

## 打包发布（CPack）
打包前先完成 Release 构建，再在 `build-qt/Release` 下调用 CPack（自动执行 `windeployqt` 收集 Qt6 运行时/QML/插件，并打包 `services/` 辅助文件）：

- **生成 Inno Setup 安装程序（`.exe`）**：
  ```powershell
  Push-Location build-qt/Release; cpack -G INNOSETUP -B ..\packages; Pop-Location
  ```
  产物：`build-qt/packages/MacGlass-<version>-win64-qt.exe`（版本号与配置见根目录 `CMakeLists.txt`，安装/卸载脚本见 `cmake/innosetup-extra.iss` 与 `cmake/innosetup-hooks.pas`）。
- **生成便携压缩包（`.zip`）**：
  ```powershell
  Push-Location build-qt/Release; cpack -G ZIP -B ..\packages; Pop-Location
  ```
  产物：`build-qt/packages/MacGlass-<version>-win64-qt.zip`。

## 关键实现约定
- **统一菜单组件**：顶部菜单栏、Dock 右键菜单、启动台右键菜单统一使用 `src/qml/components/GlassMenu.qml`、`GlassMenuItem.qml`、`GlassMenuSeparator.qml`，保持宽/高、高亮色、分隔线与模糊壁纸 Vibrancy 对齐一致。
- **系统托盘拦截（`src/platform/TrayHost.cpp`）**：
  - `trayHost.start()` 放在 QML 全部加载完毕、进入 `app.exec()` 之前调用，首次 `TaskbarCreated` 广播延后到事件循环就绪后发出，避免同步 `WM_COPYDATA` 超时。
  - 转发 `WM_COPYDATA` 给真 Explorer 后须立即检测并抢回假 `Shell_TrayWnd` 的 `HWND_TOPMOST` Z-Order，防止先发 `NIM_DELETE` 再发 `NIM_ADD` 的应用被真任务栏截胡。
- **用户数据目录**：运行时配置与 SQLite 位于 `%APPDATA%\MacGlass\workspace\`（`state.json`、`launchpad.db`）；首次启动时若该目录尚不存在且存在旧版 `%APPDATA%\mac-glass-shell`，会自动迁移核心数据文件。
- **Windows MinGW 时区陷阱（`TZ=Asia/Shanghai` 少 8 小时）**：MinGW CRT 的 `_tzset()` 无法解析 IANA 格式的 `TZ` 环境变量（如 `TZ=Asia/Shanghai`），会导致 `QDateTime` / `QTime` / `localtime` / `spdlog` 全部回退到 UTC+0（比北京时间慢 8 小时）。`src/main.cpp` 已在 `main()` 最早期调用 `SetEnvironmentVariableW(L"TZ", nullptr)` + `_putenv_s("TZ", "")` + `_tzset()` 统一兜底，勿移除该逻辑；若启动子进程或测试工具同样遇到时间少 8 小时，优先排查 `TZ` 环境变量。
