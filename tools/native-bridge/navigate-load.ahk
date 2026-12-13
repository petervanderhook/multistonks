#Requires AutoHotkey v2.0
#SingleInstance Off
DetectHiddenWindows(true)
; Caller must observe Intro/Menu in this isolated test. Native Load Game ->
; chosen slot -> STOP at version list. Never selects a version or loads it.
if A_Args.Length != 6
    ExitApp(2)
handle := Integer(A_Args[1]), pid := Integer(A_Args[2])
edition := A_Args[3], mode := A_Args[4], slot := Integer(A_Args[5]), ns := A_Args[6]
if !RegExMatch(edition,"^(steam|gog)$") || !RegExMatch(mode,"^(intro|menu)$") || slot<0 || slot>15
    ExitApp(3)
if !RegExMatch(ns,"^[a-z][a-z0-9]*(?:-[a-z0-9]+)*$") || StrLen(ns)>12
    ExitApp(3)
win := "ahk_id " handle
expected := A_ScriptDir "\build\smoke-" edition "-" ns "\STONKS-9800.exe"
if WinGetPID(win)!=pid || WinGetClass(win)!="YYGameMakerYY" || WinGetProcessPath(win)!=expected
    ExitApp(4)
WinShow(win)
WinActivate(win)
if !WinWaitActive(win,,3)
    ExitApp(5)
CoordMode("Mouse","Client")
started := A_TickCount
Guard()
if mode="intro" {
    SendEvent("{Enter}")
    Sleep(1800)
}
ClickObserved(310,190)
if slot>3 {
    MouseMove(640,360,0)
    Loop slot-3 {
        Guard()
        SendEvent("{WheelDown}")
        Sleep(250)
    }
}
rows := [160,300,420,550]
ClickObserved(345,rows[Min(slot,3)+1])
try FileAppend("Native version list opened; no version selected or loaded.`n","*")
ExitApp(0)
Guard() {
    global win,pid,expected,started
    if A_TickCount-started>20000 || !WinActive(win) || WinGetPID(win)!=pid || WinGetClass(win)!="YYGameMakerYY" || WinGetProcessPath(win)!=expected
        ExitApp(6)
    WinGetClientPos(,,&width,&height,win)
    if width!=1280 || height!=720
        ExitApp(7)
}
ClickObserved(x,y) {
    global handle
    Guard()
    MouseMove(x,y,0)
    Sleep(150)
    MouseGetPos(,,&under)
    if DllCall("GetAncestor","Ptr",under,"UInt",2,"Ptr")!=handle
        ExitApp(8)
    Guard()
    Click("Down")
    Sleep(150)
    Click("Up")
    Sleep(1400)
}
