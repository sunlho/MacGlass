# MacGlass Qt 6 原生迁移 TODO

> **目标**：将 MacGlass 从 `Electron + C# (win32-bridge.exe)` 逐步迁移为 **100% 纯 Qt 6 (QML + C++20) + Win32 原生单进程应用**，源码统一放在 `src/`，使用 **Conan 2 + CMake + CPack** 构建与打包。
>
> **迁移策略**：绞杀者模式（Strangler Fig）——先跑通骨架并按需复用 `services/win32-bridge.exe`，随后**每迁移一个 UI 模块，就把该模块依赖的 Win32 能力直接用 C++ 原生实现**，最终彻底移除 Electron 和 C# 桥接。

---

## 技术栈与目录约定

- **工具链**：Qt `6.12.1` (`D:/Qt/6.12.1/mingw_64`) + MinGW `15.1.0` (`D:/Qt/Tools/mingw1510_64`) + Ninja + CMake + Conan 2
- **目录规划**：
  ```text
  src/
  ├── main.cpp           # 入口、单实例锁、DPI 感知、QML 引擎
  ├── core/              # 配置(AppConfig/SettingsStore)、日志、事件总线、单实例
  ├── platform/          # 纯 C++/Win32 原生能力（逐步替代 services/win32-bridge*.cs）
  ├── bridge/            # 过渡期：复用 win32-bridge.exe（全部迁移完成后删除）
  ├── modules/           # 各独立业务模块的 C++ ViewModel / Controller
  └── qml/               # QML 界面与液态玻璃公共组件（GlassPanel、动画、图标等）
  ```

---

## Phase 0：工程骨架与构建打包链路

- [x] 配置 Conan 2 MinGW 15.1.0 profile（`cmake/conan-mingw64.profile`）与 `conanfile.py`
- [x] 配置顶层 `CMakeLists.txt`、`CMakePresets.json` 与 `src/CMakeLists.txt`
- [x] 搭建最小 Qt Quick 透明置顶毛玻璃窗口原型（`src/main.cpp`、`src/qml/Main.qml`）
- [x] 封装过渡期 `Win32BridgeClient`（复用 `services/win32-bridge.exe serve` 协议）
- [x] 验证 `cmake --build` 与 `cpack` 自动部署 Qt6/MinGW DLL 生成独立 ZIP 包
- [x] 配置 Windows `.rc` 资源文件（嵌入应用图标 `build/icon.png` -> `.ico`、版本信息与 Per-Monitor V2 DPI Manifest）
- [x] 接入 Inno Setup 6（`cpack -G INNOSETUP`），迁移 `build/installer.nsh` 安装/卸载逻辑
- [x] 引入 `spdlog`（通过 Conan 2）建立文件日志与崩溃捕获（MiniDump）：`src/core/Logger.*` 接管 `qInstallMessageHandler` 滚动写入 `%APPDATA%\mac-glass-shell\logs\macglass.log`，并通过 `SetUnhandledExceptionFilter` 写入 `crashes/*.dmp` 同时在崩溃前自动恢复 Windows 原生任务栏

---

## Phase 1：核心基础设施（脱离 Electron 主进程）

- [x] **单实例锁与启动参数**：用 Windows Named Mutex + `QLocalServer` 实现单实例检测与更新后重启等待（替代 `main.js` 的 `requestSingleInstanceLock`）
- [x] **配置存储兼容**：在 `src/core/SettingsStore` 完整读写 `%APPDATA%\mac-glass-shell` 下现有 JSON 配置，与 Electron 版配置无缝互通
- [ ] **启动保护与回滚**：将 `services/boot-guard.js` 机制迁移为原生启动健康检查
- [ ] **多显示器管理**：封装 `ScreenManager`（监听屏幕热插拔、DPI 缩放变化、工作区 `SystemParametersInfo(SPI_SETWORKAREA)`）
- [ ] **全局快捷键服务**：在 `src/platform/HotkeyService` 用 `RegisterHotKey` / 低级键盘钩子实现 `Alt+Space`、`F3`、`F4`、`Alt+Tab/`` `、Mac 键位映射等
- [x] **液态玻璃公共 QML 组件库**：在 `src/qml/components/` 抽离复用的液态透明玻璃/经典毛玻璃材质面板（`GlassSurface`）、内嵌卡片（`GlassCard`）、弹簧按钮（`GlassButton`）与 macOS 上下文菜单（`GlassMenu`/`GlassMenuItem`），支持 `glassStyle`（`tahoe` 液态透明玻璃 / `classic` 经典毛玻璃）与浅色/深色主题无缝实时切换并已接入 Dock 与 MenuBar

---

## Phase 2：原生平台层第一批 + 低耦合独立 UI 模块

> 这一阶段优先迁移最独立、最易验证的窗口，同时用纯 C++/Win32 替代对应的 `win32-bridge` 子功能。

### 2.1 原生平台层（C++/Win32）
- [x] **窗口管理服务** (`src/platform/WindowManager`)：
  - `EnumWindows` 枚举可见窗口、获取标题/进程/路径/图标
  - 激活前台窗口、最小化、最大化、还原、关闭、强制结束进程
- [x] **应用目录与高清图标提取** (`src/platform/AppCatalog` + `QQuickImageProvider`)：
  - [x] 纯 C++/Win32 异步扫描开始菜单 `.lnk`/`.url`、UWP 商店应用（`FOLDERID_AppsFolder`）、桌面快捷方式、Steam 库与注册表已安装应用（替代 `services/app-catalog.js`、`win32-bridge-appsextra.cs`）
  - [x] `AppIconProvider` 扩展支持 `shell:AppsFolder\` UWP 图标、图片/ICO 文件及 `image://appicon/lp/...` 启动台异步图标渲染，免去 PNG 落盘缓存
  - [x] 集成纯 C++20 轻量拼音检索 `src/platform/PinyinSearch`（支持全拼/首字母/英文缩写/子序列容错，替代 `pinyin-search.js` / `pinyin-lite.js`）

### 2.2 独立 UI 模块
- [ ] **聚焦搜索（Spotlight）**：`Alt+Space` 唤起、拼音搜应用、本地文件检索、实时数学计算、回车启动
- [x] **设置中心（Settings）**：外观（浅色/深色、Tahoe/经典毛玻璃）、通用与开机自启、菜单栏与任务栏、程序坞（大小/放大/自动隐藏）、退出还原任务栏
- [ ] **应用切换器（Switcher）** & **强制退出（Force Quit）**
- [ ] **快速查看（QuickLook）**：桌面/资源管理器选中文件按空格预览（图片、文本、代码、PDF/媒体）

---

## Phase 3：桌面外壳核心模块（MenuBar / Dock / Control Center / Island）

### 3.1 原生平台层（C++/Win32）
- [ ] **系统状态与控制服务**：
  - 音量与音频设备（COM `IMMDeviceEnumerator` / `IAudioEndpointVolume`，替代 `win32-bridge-audio.cs`）
  - Wi-Fi / 蓝牙状态与开关（WlanAPI / WinRT，替代 `win32-bridge-wifi.cs`）
  - 亮度控制（DDC/CI & WMI）、电池状态、CPU/内存占用（替代 `win32-bridge-perf.cs`）
- [ ] **系统媒体控制（SMTC）**：用 C++/WinRT 直接读取正在播放曲目、封面与播放控制（替代 `services/smtc-reader.ps1`）
- [x] **Windows 通知监听**：用纯 Qt6 SQLite 只读监听 `%LOCALAPPDATA%\Microsoft\Windows\Notifications\wpndatabase.db`，实时解析 Toast XML 并推送微信/QQ/飞书/系统通知到灵动岛（点击唤起对应窗口，零 PowerShell 依赖）
- [x] **任务栏隐藏与恢复**：原生隐藏/保护 `Shell_TrayWnd` 与 `Shell_SecondaryTrayWnd`，退出时无条件还原（替代 `win32-bridge-hide.cs`、`taskbarguard.cs`）
- [x] **全屏与前台应用监测** (`src/platform/ForegroundMonitor`)：`SetWinEventHook`（`EVENT_SYSTEM_FOREGROUND` / `EVENT_OBJECT_LOCATIONCHANGE` / `EVENT_SYSTEM_MINIMIZESTART..END` / `EVENT_OBJECT_DESTROY`）毫秒级实时感知前台切换与全屏状态；1:1 复刻原版 5 层全屏/游戏判定（`GetClipCursor`、可视边框、`ClientCoversMonitor`、`SHQueryUserNotificationState`、Owner 主窗追溯）；全屏自动隐藏顶部菜单栏与灵动岛（含 450ms 顶边停稳唤出、通知/HUD 仅灵动岛垂出、游戏全屏锁边防误触）

### 3.2 核心外壳 UI 模块
- [x] **顶部菜单栏（MenuBar）**（基础完整版已上线，纯 Qt6/C++ 原生）：
  - [x] 24px 透明顶栏（覆盖最大化窗口自动切换实底）、左侧徽标系统菜单、当前前台应用名、文件/编辑/显示/窗口/帮助下拉菜单
  - [x] 右侧物理内存占用监控、电池电量、搜索入口、快捷控制中心、实时中文日期时钟、「关于本机」弹窗
  - [x] 官方 `ABE_TOP` AppBar 顶部 24 DIP 占位（桌面图标自动按网格下移不遮挡，普通最大化贴菜单栏正下方，仅真全屏收起），退出自动 `ABM_REMOVE` 还原
  - [x] 原生 `TrayHost` 系统托盘接管（`src/platform/TrayHost`）：截获 `Shell_NotifyIcon` `WM_COPYDATA` 并原样转发给 Explorer，顶部菜单栏右侧实时展示托盘图标并支持左/右键/双击与灵动岛一键唤起藏进托盘的微信/QQ/飞书
  - [ ] 后续增强：多显示器副屏菜单栏同步、托盘原生右键菜单换皮（Phase 5）
- [x] **程序坞（Dock）**（第 1 批核心可用与视觉对齐已完成，纯 Qt6/C++ 原生，零 `win32-bridge.exe` 依赖）：
  - [x] 三段式布局（固定应用 / 运行中应用 / 最小化窗口 + 下载 + 废纸篓）
  - [x] 1:1 复刻原版排布引擎（`46ms/88ms/14ms` 指数平滑、纯 GPU 刚体缩放、启动滑入/退出滑出/新应用弹入动画）
  - [x] 透明留白区鼠标穿透、隐藏/恢复系统任务栏、实时圆角背景模糊窗口（替代 `win32-bridge-dockblur.cs`）、图标形态自动分类（`jail`/`bleed`/`full`）、小屏防溢出自适应缩放
  - [x] 第 2 批：自动隐藏/全屏避让、增删槽位平滑推开/收拢（`ListModel` 原地 Diff）、固定图标拖动排序 & 拖出 Poof 云雾移除
  - [x] 第 3 批：最小化窗口真实截图缩略图 + 右下角应用小角标、悬停窗口预览卡片面板、下载堆栈 macOS 扇形展开、多屏底边跟随、外部拖入 `.lnk/.exe`/文件夹固定
  - [ ] 后续增强：支持「将窗口最小化至应用图标」（`dockMinimizeIntoApp`）开关，开启后最小化窗口收进应用图标、右区不重复显示缩略图
- [ ] **神奇效果（Genie）**：
  - 支持可开关控制（对应原版 `minimizeEffect`: `genie` / `scale` / `none`，并在设置与右键菜单中可随时开关）
  - 基于 Qt Quick Shader / Mesh 网格变形实现窗口最小化/还原吸入程序坞动画
  - 支持不同 DPI 缩放的多显示器跨屏动画
- [ ] **控制中心（Control Center）**：Wi-Fi、蓝牙、专注模式、音量/亮度滑块、正在播放卡片
- [ ] **通知横幅 & 通知中心**：右上角滑入横幅、悬停停留、右滑清除、按应用分组折叠
- [x] **灵动岛（Dynamic Island）**（第 1 批核心灵魂已完成）：
  - [x] 顶部常驻物理弹簧形变胶囊（空闲/悬停/紧凑/展开/提示/HUD/拖拽）
  - [x] 正在播放（SMTC 实时歌名/歌手/封面 + 动态声波 + 播放控制）、专注番茄钟计时（25m/5m）、原生 COM 音量 HUD、文件暂存架拖入、AI 通知本地 HTTP 接口（`POST http://127.0.0.1:43821/notify/<source>`）
  - [x] 天气中枢（`WeatherService` + `WeatherPanel.qml`）：1:1 复刻原版 Open-Meteo 实况渐变卡（体感/湿度/日出/日落/风速/紫外线）、24 小时逐时预报、7 日温度区间渐变条、中文城市搜索与 IP 自动定位，无缝读写 `%APPDATA%\mac-glass-shell\hub.json`
  - [x] 日程中枢（`LunarCalendar` + `CalendarService` + `CalendarPanel.qml`）：1:1 复刻原版 7×6 月历与完整农历/传统节日/24 节气、滚轮翻月、日程增删改查、重复日程（仅删当天/全部）、8 色标签与灵动岛到点提醒，无缝读写 `%APPDATA%\mac-glass-shell\hub.json`
  - [ ] 第 2 批其余中枢扩展 Tab（待办、系统曲线、剪贴板历史、随笔记、日历 `.ics` 导入与在线订阅等按需迁移）

---

## Phase 4：窗口总览与桌面生态模块

- [x] **启动台（Launchpad）**（纯 Qt6/C++ 原生 + SQLite 持久缓存，零后台全盘扫描、零 `win32-bridge.exe` 依赖）：
  - [x] 复用统一 `WallpaperBlurService` 模糊壁纸背景 + 亮度自适应压暗 + 缩放淡入/淡出动画、顶部极简拼音搜索框与 `+` 添加按钮
  - [x] 支持拖入 `.exe`/`.lnk`/`.url` 批量添加与系统文件选择器多选添加，数据及图标 PNG BLOB 持久化至 SQLite（`workspace/launchpad.db`），冷启动零扫描秒开
  - [x] 7×5 响应式分页网格（拖动/滚轮/触控板/键盘方向键翻页 + 页码圆点）、长按/右键进入抖动编辑模式（拖动排序、贴边翻页、叠放合并文件夹、拖出自动解散、文件夹改名）
  - [x] macOS 风格右键菜单（打开、在程序坞中保留/移除、在资源管理器中显示、编辑启动台、从启动台移除、添加应用）并已接入程序坞与菜单栏入口
- [ ] **调度中心（Mission Control）**：`F3` / 热角触发、基于 DWM 实时缩略图（`DwmRegisterThumbnail`）平铺所有窗口、悬停高亮与点击切换
- [ ] **台前调度（Stage Manager）**：左侧最近窗口组切换
- [ ] **桌面小组件（Widgets）**：
  - 贴合桌面层（位于桌面图标/窗口底层），网格吸附、防重叠、窗口遮挡褪色
  - 逐步迁移 12 种小组件（时钟、世界时钟、日历+农历、月历、天气、提醒事项、备忘录、正在播放、照片、常用应用、最近使用、电池与系统）

---

## Phase 5：彻底去 C# 化（啃下最复杂的 3 块底层）

> 完成本阶段后，项目将彻底不再依赖 `services/win32-bridge.exe`（45 个 C# 文件 / 15,532 行）。

- [ ] **系统托盘接管与菜单换皮**（替代 `win32-bridge-tray*.cs` 约 190KB）：
  - 接管 `Shell_NotifyIcon` 图标与高清替换
  - 使用原生 COM UIAutomation 读取第三方应用自绘托盘菜单（微信、QQ、Clash 等）并交由 QML 重绘 Mac 风格菜单
- [ ] **桌面鼠标交互与图标避让**（替代 `win32-bridge-desktop*.cs` 约 100KB）：
  - 接管桌面 `SysListView32` 图标布局（从右上角按列排布、自动避开小组件）
  - 单击墙纸推开窗口露出桌面、右键空白处弹出 Mac 菜单、`Shift+右键` 放行系统菜单
- [ ] **窗口守护与最小化拦截**（替代 `win32-bridge-windowguard.cs`、`minsnap.cs`、`reveal.cs`）
- [ ] **将 `native/guard` (`mgguard32/64`) 纳入 CMake 统一编译**：由顶层 CMake 统一管理构建与打包

---

## Phase 6：清理 Electron、性能调优与正式发布

- [ ] 删除过渡期 `src/bridge/Win32BridgeClient.*`、`services/win32-bridge*.cs` 与 `win32-bridge.exe`
- [ ] 移除 Electron、`main.js`、`preload.js`、`renderer/` 与 JS 服务层
- [ ] 原生软件内自动更新（支持镜像测速、SHA-256 校验与回滚）
- [ ] 性能与稳定性压测：空载内存占用、CPU 唤醒频率、高刷屏帧率、多屏不同 DPI 切换、杀毒/全屏游戏兼容性
- [ ] 正式发布 CPack Inno Setup 64 位安装包
