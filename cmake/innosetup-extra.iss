; MacGlass Qt6 Native Inno Setup extra sections
; Migrated from Electron build/installer.nsh
; Note: CPack INNOSETUP already generates [Languages] english and [Tasks] desktopicon automatically.

[Languages]
Name: "chinesesimplified"; MessagesFile: "compiler:Languages\ChineseSimplified.isl"
Name: "chinesetraditional"; MessagesFile: "compiler:Languages\ChineseTraditional.isl"

[Icons]
Name: "{autodesktop}\MacGlass"; Filename: "{app}\bin\MacGlass.exe"; IconFilename: "{app}\bin\MacGlass.exe"; Tasks: desktopicon

[UninstallRun]
; 1:1 迁移自 build/installer.nsh：
; 卸载时恢复 MacGlass 曾关闭的 Windows 原生通知横幅（ShowBanner per app）
Filename: "{sys}\WindowsPowerShell\v1.0\powershell.exe"; \
  Parameters: "-NoProfile -NonInteractive -ExecutionPolicy Bypass -File ""{app}\bin\services\notif-helper.ps1"" -Mode restore-record -In ""{userappdata}\MacGlass\notif-native-banners.json"""; \
  Flags: runhidden waituntilterminated; \
  Check: FileExists(ExpandConstant('{userappdata}\MacGlass\notif-native-banners.json'))
Filename: "{sys}\WindowsPowerShell\v1.0\powershell.exe"; \
  Parameters: "-NoProfile -NonInteractive -ExecutionPolicy Bypass -File ""{app}\bin\services\notif-helper.ps1"" -Mode restore-record -In ""{userappdata}\mac-glass-shell\notif-native-banners.json"""; \
  Flags: runhidden waituntilterminated; \
  Check: FileExists(ExpandConstant('{userappdata}\mac-glass-shell\notif-native-banners.json'))
