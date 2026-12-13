#Requires AutoHotkey v2.0
#SingleInstance Off
DetectHiddenWindows(true)
; Caller must observe the requested starting view in this isolated native test.
; Pass "home" as argument5 when ordinary Home is already visible. Clicking its
; selected toolbar button can open Wealth, so do not toggle it in that mode.
; Native menu -> Save Game -> New Save. Never selects an existing save row.
if A_Args.Length < 4 || A_Args.Length > 5
    ExitApp(2)
handle := Integer(A_Args[1])
pid := Integer(A_Args[2])
edition := A_Args[3]
testNamespace := A_Args[4]
stage := A_Args.Length = 5 ? A_Args[5] : "window"
if !RegExMatch(stage,"^(home|window)$")
    ExitApp(3)
if !RegExMatch(edition,"^(steam|gog)$") || !RegExMatch(testNamespace,"^[a-z][a-z0-9]*(?:-[a-z0-9]+)*$") || StrLen(testNamespace)>12
    ExitApp(3)
win := "ahk_id " handle
expected := A_ScriptDir "\build\smoke-" edition "-" testNamespace "\STONKS-9800.exe"
if WinGetPID(win)!=pid || WinGetClass(win)!="YYGameMakerYY" || WinGetProcessPath(win)!=expected
    ExitApp(4)
WinGetClientPos(,,&width,&height,win)
if width!=1280 || height!=720
    ExitApp(5)
WinActivate(win)
if !WinWaitActive(win,,3)
    ExitApp(6)
CoordMode("Mouse","Client")
; Opening the menu directly from Exchange only closes that window. Select
; Home first so every subsequent click belongs to the native Save flow.
if stage = "window"
    ClickObserved(230,690)
ClickObserved(edition = "steam" ? 1207 : 1198,25)
ClickObserved(418,534)
ClickObserved(300,110)
ExitApp(0)
ClickObserved(x,y) {
    global win,handle
    if !WinActive(win)
        ExitApp(7)
    MouseMove(x,y,0)
    Sleep(150)
    MouseGetPos(,,&under)
    if DllCall("GetAncestor","Ptr",under,"UInt",2,"Ptr")!=handle
        ExitApp(8)
    Click("Down")
    Sleep(120)
    Click("Up")
    Sleep(1200)
}
