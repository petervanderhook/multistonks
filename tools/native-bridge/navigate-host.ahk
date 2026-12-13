#Requires AutoHotkey v2.0
#SingleInstance Off
DetectHiddenWindows(true)
; Two observed native layouts on the dedicated development PC. Stops at picker;
; never chooses a save slot. Caller must observe Intro/Menu before selecting mode.
if A_Args.Length < 4 || A_Args.Length > 6
    ExitApp(2)
handle := Integer(A_Args[1])
pid := Integer(A_Args[2])
edition := A_Args[3]
mode := A_Args[4]
port := A_Args.Length >= 5 ? A_Args[5] : "49312"
testNamespace := A_Args.Length = 6 ? A_Args[6] : EnvGet("STONKS_DEV_TEST_NAMESPACE")
if StrLen(testNamespace) > 12 || !RegExMatch(testNamespace,"^(?:[a-z][a-z0-9]*(?:-[a-z0-9]+)*)?\z")
    ExitApp(3)
namespaceSuffix := testNamespace = "" ? "" : "-" testNamespace
win := "ahk_id " handle
if !RegExMatch(edition,"^(gog|steam)$") || !RegExMatch(mode,"^(intro|menu|introform|menuform|introowned|menuowned)$")
    || !RegExMatch(port,"^[1-9][0-9]{3,4}$") || Integer(port) > 65535
    ExitApp(3)
if WinGetPID(win) != pid || WinGetClass(win) != "YYGameMakerYY"
    ExitApp(4)
expected := A_ScriptDir "\build\smoke-" edition namespaceSuffix "\STONKS-9800.exe"
if WinGetProcessPath(win) != expected
    ExitApp(5)
WinShow(win)
WinActivate(win)
if !WinWaitActive(win,,3)
    ExitApp(6)
WinGetClientPos(,,&width,&height,win)
if width = 1440 && height = 900 {
    main := [350,500], host := [900,195], create := [285,743], portField := [205,553]
} else if width = 1280 && height = 720 {
    main := [320,405], host := [785,149], create := [250,619], portField := [180,451]
} else {
    ExitApp(7)
}
SplitPath(expected,,&directory)
nativeLogPath := directory "\native-bridge.log"
baseline := FileGetSize(nativeLogPath)
CoordMode("Mouse","Client")
if mode = "intro" || mode = "introform" || mode = "introowned" {
    SendEvent("{Enter}")
    Sleep(1500)
    ; The native menu applies saved display settings after the intro.
    WinGetClientPos(,,&width,&height,win)
    if width = 1440 && height = 900 {
        main := [350,500], host := [900,195], create := [285,743], portField := [205,553]
    } else if width = 1280 && height = 720 {
        main := [320,405], host := [785,149], create := [250,619], portField := [180,451]
    } else {
        ExitApp(7)
    }
}
ClickObserved(main*)
ClickObserved(host*)
if port != "49312" {
    ClickObserved(portField*)
    Loop Parse port {
        if !WinActive(win)
            ExitApp(8)
        SendEvent("{" A_LoopField "}")
        Sleep(180)
    }
    SendEvent("{Enter}")
    Sleep(200)
}
if mode = "introform" || mode = "menuform"
    ExitApp(0) ; caller inspects/configures native world rules before creation
ClickObserved(create*)
deadline := A_TickCount+5000
while A_TickCount < deadline {
    content := FileRead(nativeLogPath,"UTF-8")
    update := SubStr(content,baseline+1)
    if (mode = "introowned" || mode = "menuowned") && InStr(update,"local_world_owner launched pid=") {
        try FileAppend("Owned-world launch accepted; observe its asynchronous handoff before selecting a character slot.`n","*")
        ExitApp(0)
    }
    if InStr(update,"host_creation phase=picking_slot") {
        try FileAppend("Host navigation reached native slot picker; no slot selected.`n","*")
        ExitApp(0)
    }
    if !WinActive(win)
        ExitApp(8)
    Sleep(100)
}
try FileAppend("Host navigation not confirmed; inspect the current game screen.`n","**")
ExitApp(9)
ClickObserved(x,y) {
    global win,handle,width,height
    if !WinActive(win)
        ExitApp(10)
    WinGetClientPos(,,&currentWidth,&currentHeight,win)
    if currentWidth != width || currentHeight != height
        ExitApp(12)
    MouseMove(x,y,0)
    Sleep(70)
    MouseGetPos(,,&under)
    if DllCall("GetAncestor","Ptr",under,"UInt",2,"Ptr") != handle
        ExitApp(11)
    Click("Down")
    Sleep(200)
    Click("Up")
    Sleep(450)
}
