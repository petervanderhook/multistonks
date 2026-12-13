#Requires AutoHotkey v2.0
#SingleInstance Off
DetectHiddenWindows(true)
; Observe the first native Exchange row and multiplier before invocation.
; Adjust that row by a single click. The separate deal mode requires an
; already observed pending basket and only clicks the native Deal button.
if A_Args.Length!=5
    ExitApp(2)
hwnd:=Integer(A_Args[1]),pid:=Integer(A_Args[2]),edition:=A_Args[3],ns:=A_Args[4],side:=A_Args[5]
if !RegExMatch(edition,"^(steam|gog)$") || !RegExMatch(ns,"^[a-z][a-z0-9-]{0,11}$") || !RegExMatch(side,"^(buy|sell|deal)$")
    ExitApp(3)
win:="ahk_id " hwnd
root:=A_ScriptDir "\build\smoke-" edition "-" ns
if WinGetPID(win)!=pid || WinGetClass(win)!="YYGameMakerYY" || WinGetProcessPath(win)!=root "\STONKS-9800.exe"
    ExitApp(4)
WinGetClientPos(,,&width,&height,win)
if width!=1280 || height!=720
    ExitApp(5)
WinActivate(win)
if !WinWaitActive(win,,3)
    ExitApp(6)
CoordMode("Mouse","Client")
; A regular 0.6-speed weekend can span roughly 36 seconds. Keep one bounded
; attempt alive through it; the 55 second wrapper still bounds this helper.
deadline:=A_TickCount+45000
while A_TickCount<deadline {
    if !WinActive(win)
        ExitApp(7)
    stream:=FileOpen(root "\native-bridge.log","r","UTF-8")
    stream.Seek(-Min(stream.Length,16384),2)
    tail:=stream.Read(),stream.Close()
    newest:="",tick:=0
    for line in StrSplit(tail,"`n") {
        if RegExMatch(line,"^(\d+) native_client_trade_ui exchange=present",&match)
            newest:=line,tick:=Integer(match[1])
    }
    if tick && A_TickCount>=tick && A_TickCount-tick<600
        && InStr(newest,"cutoff_stage=open") && InStr(newest,"ui_closed=zero") && InStr(newest,"ui_ready=one")
        && InStr(newest,"private_ban=zero") && RegExMatch(newest,"frame_weekday=[1-5] ") {
        ; Leave enough of the actual day for Register/Quote/Reserve RPCs.
        ; A fresh diagnostic near closing can still become stale in flight.
        if !RegExMatch(newest,"frame_timer=([0-9]+(?:\.[0-9]+)?) ",&timer) || Number(timer[1])>60 {
            Sleep(80)
            continue
        }
        WinGetClientPos(,,&w,&h,win)
        if w!=width || h!=height
            ExitApp(8)
        if side="deal"
            MouseMove(1063,585,0)
        else
            MouseMove(side="buy"?980:1105,166,0)
        Sleep(100)
        MouseGetPos(&pointerX,&pointerY,&under)
        if !WinActive(win) || DllCall("GetAncestor","Ptr",under,"UInt",2,"Ptr")!=hwnd {
            try FileAppend("Trade target unavailable at " pointerX "," pointerY ". No click sent.`n","**")
            ExitApp(9)
        }
        Click("Down")
        Sleep(100)
        Click("Up")
        try FileAppend(side="deal" ? "Native Deal clicked once. Verify the receipt.`n" : "One native first-row adjustment sent. Inspect the basket before confirmation.`n","*")
        ExitApp(0)
    }
    Sleep(80)
}
try FileAppend("No fresh open-market diagnostic before deadline; no click sent.`n","**")
ExitApp(10)
