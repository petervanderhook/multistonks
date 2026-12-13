param(
    [Parameter(Mandatory)][ValidateSet('Steam','GOG')][string]$Edition,
    [Parameter(Mandatory)][int]$GameProcessId,
    [Parameter(Mandatory)][long]$WindowHandle,
    [string]$TestNamespace=''
)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'isolated-test-paths.ps1')
$paths=Get-IsolatedTestPaths -ToolsRoot $PSScriptRoot -Edition $Edition -TestNamespace $TestNamespace
$testRoot=$paths.TestRoot
$game=Get-Process -Id $GameProcessId
if($game.Path -ine (Join-Path $testRoot 'STONKS-9800.exe')){throw 'Isolated process path guard failed.'}
if(!('StonksCloseWindowOwner' -as [type])){Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class StonksCloseWindowOwner {
 [DllImport("user32.dll")] static extern bool IsWindow(IntPtr window);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window,out uint process);
 public static uint Owner(long window){uint process=0;var handle=new IntPtr(window);if(IsWindow(handle))GetWindowThreadProcessId(handle,out process);return process;}
}
'@}
if([StonksCloseWindowOwner]::Owner($WindowHandle) -ne $GameProcessId){throw 'Window owner guard failed.'}
$ahk=@((Join-Path $env:LOCALAPPDATA 'Programs\AutoHotkey\v2\AutoHotkey64.exe'),(Join-Path $env:ProgramFiles 'AutoHotkey\v2\AutoHotkey64.exe'))|Where-Object{Test-Path -LiteralPath $_}|Select-Object -First 1
if(!$ahk){throw 'AutoHotkey v2 executable missing.'}
$previous=$env:STONKS_DEV_WINDOW
$previousNamespace=$env:STONKS_DEV_TEST_NAMESPACE
$previousEdition=$env:STONKS_DEV_TEST_EDITION
try{
    $env:STONKS_DEV_WINDOW="$WindowHandle"
    $env:STONKS_DEV_TEST_NAMESPACE=$TestNamespace
    $env:STONKS_DEV_TEST_EDITION=$Edition.ToLowerInvariant()
    $helper=Join-Path $PSScriptRoot '..\stonks-dev.ahk'
    $macro=Start-Process -FilePath $ahk -ArgumentList @('/ErrorStdOut',('"'+$helper+'"'),'close') -WindowStyle Hidden -PassThru -RedirectStandardError (Join-Path $testRoot 'macro-close.err') -RedirectStandardOutput (Join-Path $testRoot 'macro-close.out')
    if(!$macro.WaitForExit(10000)){throw 'Close macro deadline; inspect the window.'}
    if($macro.ExitCode -ne 0){Get-Content (Join-Path $testRoot 'macro-close.err');throw 'Normal close refused; inspect the window.'}
    if(!$game.WaitForExit(15000)){throw 'Game remains running; inspect the window.'}
    [pscustomobject]@{edition=$Edition;processId=$GameProcessId;normalExit=$true}
}finally{$env:STONKS_DEV_WINDOW=$previous;$env:STONKS_DEV_TEST_NAMESPACE=$previousNamespace;$env:STONKS_DEV_TEST_EDITION=$previousEdition}
