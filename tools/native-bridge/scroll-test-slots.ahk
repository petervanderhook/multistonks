#Requires AutoHotkey v2.0
#SingleInstance Off
DetectHiddenWindows(true)
; Caller must first observe Choose Save Slot. Scrolls only; never selects a
; slot. Inspect the resulting screenshot before choosing an Empty row.
if A_Args.Length != 4 && A_Args.Length != 5
    ExitApp(2)
handle := Integer(A_Args[1]), pid := Integer(A_Args[2])
edition := A_Args[3], count := Integer(A_Args[4])
testNamespace := A_Args.Length = 5 ? A_Args[5] : EnvGet("STONKS_DEV_TEST_NAMESPACE")
if StrLen(testNamespace) > 12 || !RegExMatch(testNamespace,"^(?:[a-z][a-z0-9]*(?:-[a-z0-9]+)*)?\z")
    ExitApp(3)
namespaceSuffix := testNamespace = "" ? "" : "-" testNamespace
if !RegExMatch(edition,"^(gog|steam)$") || count = 0 || Abs(count) > 10
    ExitApp(3)
win := "ahk_id " handle
expected := A_ScriptDir "\build\smoke-" edition namespaceSuffix "\STONKS-9800.exe"
if WinGetPID(win) != pid || WinGetClass(win) != "YYGameMakerYY" || WinGetProcessPath(win) != expected
    ExitApp(4)
WinShow(win)
WinActivate(win)
if !WinWaitActive(win,,3)
    ExitApp(5)
WinGetClientPos(,,&width,&height,win)
if !((width = 1280 && height = 720) || (width = 1440 && height = 900))
    ExitApp(6)
CoordMode("Mouse","Client")
MouseMove(Floor(width/2),Floor(height/2),0)
Sleep(80)
Loop Abs(count) {
    MouseGetPos(,,&under)
    if !WinActive(win) || DllCall("GetAncestor","Ptr",under,"UInt",2,"Ptr") != handle
        ExitApp(7)
    SendEvent(count > 0 ? "{WheelDown}" : "{WheelUp}")
    Sleep(200)
}
try FileAppend("Slot picker scrolled; inspect before selecting an Empty row.`n","*")
