// MacGlass Qt6 Native Inno Setup Pascal lifecycle hooks

procedure StopRunningMacGlass();
var
  ResultCode: Integer;
begin
  // 先发送优雅关闭信号，让 MacGlass 触发 aboutToQuit 自动恢复 Windows 任务栏与托盘状态
  if Exec(ExpandConstant('{sys}\taskkill.exe'), '/IM MacGlass.exe', '', SW_HIDE, ewWaitUntilTerminated, ResultCode) then
  begin
    if ResultCode = 0 then
      Sleep(1200);
  end;
  // 若进程仍未退出，再强制结束，避免文件被占用导致覆盖安装/卸载失败
  Exec(ExpandConstant('{sys}\taskkill.exe'), '/F /IM MacGlass.exe', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  StopRunningMacGlass();
  Result := '';
end;

function InitializeUninstall(): Boolean;
begin
  StopRunningMacGlass();
  Result := True;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then
  begin
    // 清理用户级开机自启动注册表项
    RegDeleteValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Run', 'MacGlass');
  end;
end;
