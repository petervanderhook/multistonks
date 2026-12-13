param(
 [Parameter(Mandatory)][ValidateSet('Steam','GOG')][string]$Edition,
 [Parameter(Mandatory)][long]$WindowHandle,
 [Parameter(Mandatory)][int]$GameProcessId,
 [string[]]$Keys,
 [int[]]$Click,
 [switch]$Focus,
 [int]$Width=0,[int]$Height=0,
 [string]$TestNamespace=''
)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'isolated-test-paths.ps1')
$paths=Get-IsolatedTestPaths -ToolsRoot $PSScriptRoot -Edition $Edition -TestNamespace $TestNamespace
if(([int][bool]$Keys+[int][bool]$Click+[int][bool]$Focus)-ne 1){throw 'Provide keys, one observed click, or focus only'}
$testRoot=$paths.TestRoot
$game=Get-Process -Id $GameProcessId
if(!('StonksInputWindowOwner' -as [type])){Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class StonksInputWindowOwner {
 [DllImport("user32.dll")] static extern bool IsWindow(IntPtr window);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window,out uint process);
 public static uint Owner(long window){uint process=0;var handle=new IntPtr(window);if(IsWindow(handle))GetWindowThreadProcessId(handle,out process);return process;}
}
'@}
# MainWindowHandle may be zero when native fullscreen hides on focus loss.
# Validate the actual HWND owner instead; the AHK helper also requires the
# exact STONKS executable class before restoring/focusing the requested window.
if($game.Path -ine (Join-Path $testRoot 'STONKS-9800.exe') -or [StonksInputWindowOwner]::Owner($WindowHandle) -ne $GameProcessId){throw 'Game PID/path/window guard failed'}
$ahk=@((Join-Path $env:LOCALAPPDATA 'Programs\AutoHotkey\v2\AutoHotkey64.exe'),(Join-Path $env:ProgramFiles 'AutoHotkey\v2\AutoHotkey64.exe'))|Where-Object{Test-Path -LiteralPath $_}|Select-Object -First 1
if(!$ahk){throw 'AutoHotkey v2 executable missing'}
$helper=Join-Path $PSScriptRoot '..\stonks-dev.ahk'
$arguments=if($Focus){@('open')}elseif($Keys){@('keys')+$Keys}else{
 if($Click.Count -ne 2 -or $Width -le 0 -or $Height -le 0){throw 'Click needs observed X,Y and screenshot client Width/Height'}
 @('click',"$($Click[0])","$($Click[1])","$Width","$Height")
}
$previous=$env:STONKS_DEV_WINDOW
$previousNamespace=$env:STONKS_DEV_TEST_NAMESPACE
$previousEdition=$env:STONKS_DEV_TEST_EDITION
try{
 $env:STONKS_DEV_WINDOW="$WindowHandle"
 $env:STONKS_DEV_TEST_NAMESPACE=$TestNamespace
 $env:STONKS_DEV_TEST_EDITION=$Edition.ToLowerInvariant()
 $macro=Start-Process -FilePath $ahk -ArgumentList (@('/ErrorStdOut',('"'+$helper+'"'))+$arguments) -WindowStyle Hidden -PassThru -RedirectStandardError (Join-Path $testRoot 'macro-input.err') -RedirectStandardOutput (Join-Path $testRoot 'macro-input.out')
 if(!$macro.WaitForExit(15000)){throw 'Input deadline; inspect target before retrying'}
 if($macro.ExitCode -ne 0){Get-Content (Join-Path $testRoot 'macro-input.err');throw ('AHK input failed: '+$macro.ExitCode)}
 Get-Content (Join-Path $testRoot 'macro-input.out')
}finally{$env:STONKS_DEV_WINDOW=$previous;$env:STONKS_DEV_TEST_NAMESPACE=$previousNamespace;$env:STONKS_DEV_TEST_EDITION=$previousEdition}
