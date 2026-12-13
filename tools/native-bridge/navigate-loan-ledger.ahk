#Requires AutoHotkey v2.0
#SingleInstance Off
DetectHiddenWindows(true)
; Caller must observe ordinary native gameplay at 1280x720. These are the
; verified Home -> Facilities -> Bank -> My loan controls. Inspection only:
; never takes a loan, repays, changes a slider, or confirms a transaction.
if A_Args.Length != 4
    ExitApp(2)
handle := Integer(A_Args[1]), pid := Integer(A_Args[2])
edition := A_Args[3], ns := A_Args[4]
if !RegExMatch(edition,"^(steam|gog)$") || !RegExMatch(ns,"^[a-z][a-z0-9-]{0,11}$")
    ExitApp(3)
win := "ahk_id " handle
expected := A_ScriptDir "\build\smoke-" edition "-" ns "\STONKS-9800.exe"
if WinGetPID(win) != pid || WinGetClass(win) != "YYGameMakerYY" || WinGetProcessPath(win) != expected
    ExitApp(4)
WinActivate(win)
if !WinWaitActive(win,,3)
    ExitApp(5)
CoordMode("Mouse","Client")
started := A_TickCount
ClickObserved(230,690)
ClickObserved(970,690)
ClickObserved(260,125)
ClickObserved(620,344)
FileAppend("Native loan ledger opened; no financial action sent. Inspect the resulting screen.`n","*")
ExitApp(0)
ClickObserved(x,y) {
    global win,handle,pid,expected,started
    if A_TickCount-started > 15000 || !WinActive(win) || WinGetPID(win) != pid || WinGetProcessPath(win) != expected
        ExitApp(6)
    WinGetClientPos(,,&w,&h,win)
    if w != 1280 || h != 720
        ExitApp(7)
    MouseMove(x,y,0)
    Sleep(150)
    MouseGetPos(,,&under)
    if DllCall("GetAncestor","Ptr",under,"UInt",2,"Ptr") != handle
        ExitApp(8)
    Click("Down")
    Sleep(120)
    Click("Up")
    Sleep(1200)
}
