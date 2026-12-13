#Requires AutoHotkey v2.0
#SingleInstance Off
DetectHiddenWindows(true)
; PREPARED ONLY: caller must inspect the target Intro/Menu, or the Join form
; before selecting form mode. Opens Multiplayer -> Join when needed and fills
; loopback/a validated local test port. The game's Paste invite
; button consumes the EXISTING clipboard; this script never reads clipboard
; content or logs it. STOPS BEFORE Connect and never creates/loads a world.
if A_Args.Length < 4 || A_Args.Length > 6
    ExitApp(2)
handle := Integer(A_Args[1])
pid := Integer(A_Args[2])
edition := A_Args[3]
mode := A_Args[4]
testNamespace := A_Args.Length >= 5 ? A_Args[5] : EnvGet("STONKS_DEV_TEST_NAMESPACE")
port := A_Args.Length = 6 ? A_Args[6] : "49313"
if !RegExMatch(port,"^[1-9][0-9]{3,4}$") || Integer(port) > 65535
    ExitApp(3)
if StrLen(testNamespace) > 12 || !RegExMatch(testNamespace,"^(?:[a-z][a-z0-9]*(?:-[a-z0-9]+)*)?\z")
    ExitApp(3)
namespaceSuffix := testNamespace = "" ? "" : "-" testNamespace
win := "ahk_id " handle
if !RegExMatch(edition,"^(gog|steam)$") || !RegExMatch(mode,"^(intro|menu|form)$")
    ExitApp(3)
if WinGetPID(win) != pid || WinGetClass(win) != "YYGameMakerYY"
    ExitApp(4)
expected := A_ScriptDir "\build\smoke-" edition namespaceSuffix "\STONKS-9800.exe"
if WinGetProcessPath(win) != expected
    ExitApp(5)
; Restore before measuring: minimized native windows can report480x270.
if WinGetMinMax(win) = -1
    WinRestore(win)
WinShow(win)
WinActivate(win)
if !WinWaitActive(win,,5)
    ExitApp(6)
Sleep(160)
WinGetClientPos(,,&width,&height,win)
if width = 1440 && height = 900 {
    main := [350,500], join := [900,249]
} else if width = 1280 && height = 720 {
    main := [320,405], join := [785,194]
} else {
    ExitApp(7)
}
; Main points are the same observed native rows as navigate-host.ahk. Join is
; the SECOND exported native submenu row (18px nominal native row pitch).
; The setup form itself uses the exact centered480x270 drawing transform.
scale := Min(width/480,height/270)
offsetX := (width-480*scale)/2
offsetY := (height-270*scale)/2
started := A_TickCount
WinShow(win)
WinActivate(win)
if !WinWaitActive(win,,3)
    ExitApp(6)
CoordMode("Mouse","Client")
SetKeyDelay(100,80)
if mode = "intro" {
    Guard()
    SendEvent("{Enter}")
    Sleep(1500)
    ; Native saved display settings are applied on leaving the intro. Rebind
    ; only the two observed menu layouts before any coordinate-based input.
    WinGetClientPos(,,&width,&height,win)
    if width = 1440 && height = 900 {
        main := [350,500], join := [900,249]
    } else if width = 1280 && height = 720 {
        main := [320,405], join := [785,194]
    } else {
        ExitApp(7)
    }
    scale := Min(width/480,height/270)
    offsetX := (width-480*scale)/2
    offsetY := (height-270*scale)/2
}
if mode != "form" {
    ClickObserved(main*)
    ClickObserved(join*)
}
ClickLogical(351,70) ; Address edit; first typed character replaces selection.
TypeDigitsAndDots("127.0.0.1")
FinishField()
ClickLogical(73,108) ; Port edit, never the Connect button below.
TypeDigitsAndDots(port)
FinishField()
ClickLogical(345,134.5) ; Observed left side avoids right-edge OS notifications; no clipboard read.
; No Enter/Connect/action follows this point.
try FileAppend("Join setup navigation finished; Connect was not pressed. Inspect the masked invite and fields before continuing.`n","*")
ExitApp(0)

Guard() {
    global win,handle,pid,expected,width,height,started
    if A_TickCount-started > 25000 || !WinActive(win) {
        try FileAppend("Join guard stopped: elapsed=" (A_TickCount-started) "ms foreground_pid=" WinGetPID("A") " foreground_class=" WinGetClass("A") " target_pid=" pid "`n", "**")
        ExitApp(8)
    }
    if WinGetPID(win) != pid || WinGetClass(win) != "YYGameMakerYY" || WinGetProcessPath(win) != expected
        ExitApp(9)
    WinGetClientPos(,,&currentWidth,&currentHeight,win)
    if currentWidth != width || currentHeight != height
        ExitApp(10)
}
ClickObserved(x,y) {
    global handle
    Guard()
    MouseMove(x,y,0)
    Sleep(70)
    MouseGetPos(,,&under)
    if DllCall("GetAncestor","Ptr",under,"UInt",2,"Ptr") != handle
        ExitApp(11)
    Guard()
    Click("Down")
    Sleep(160)
    Click("Up")
    Sleep(500)
}
ClickLogical(x,y) {
    global scale,offsetX,offsetY
    ClickObserved(Round(offsetX+x*scale),Round(offsetY+y*scale))
}
TypeDigitsAndDots(text) {
    Loop Parse text {
        Guard()
        if A_LoopField = "."
            SendEvent("{vkBE}")
        else if RegExMatch(A_LoopField,"^[0-9]$")
            SendEvent("{" A_LoopField "}")
        else
            ExitApp(12)
        Sleep(140)
    }
}
FinishField() {
    Guard()
    SendEvent("{Enter}")
    Sleep(250)
}
