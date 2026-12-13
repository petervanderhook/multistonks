#Requires AutoHotkey v2.0
#SingleInstance Off
; Caller must observe both estate Exchange baskets with a single pending
; purchase of one share of the same issuer. Click native Deal once each.
; Never changes quantities, portfolios, time, focus-loss settings or packets.
if A_Args.Length!=4
    ExitApp(2)
targets:=[{hwnd:Integer(A_Args[1]),pid:Integer(A_Args[2]),edition:"steam"},
          {hwnd:Integer(A_Args[3]),pid:Integer(A_Args[4]),edition:"gog"}]
for target in targets {
    target.win:="ahk_id " target.hwnd
    target.root:=A_ScriptDir "\build\smoke-" target.edition "-estate"
    Guard(target)
}
CoordMode("Mouse","Client")
SetWinDelay(-1)
SetMouseDelay(-1)
WinActivate(targets[1].win)
if !WinWaitActive(targets[1].win,,3)
    ExitApp(4)
deadline:=A_TickCount+45000
while A_TickCount<deadline {
    if !WinActive(targets[1].win)
        ExitApp(5)
    first:=OpenDay(targets[1]),second:=OpenDay(targets[2])
    if first!="" && first=second {
        ticks:=[]
        for target in targets {
            Guard(target)
            if OpenDay(target)!=first
                ExitApp(6)
            WinActivate(target.win)
            if !WinWaitActive(target.win,,2)
                ExitApp(7)
            Guard(target)
            MouseMove(1063,585,0)
            MouseGetPos(,,&under)
            if DllCall("GetAncestor","Ptr",under,"UInt",2,"Ptr")!=target.hwnd
                ExitApp(8)
            ticks.Push(A_TickCount)
            Click("Down")
            Sleep(25)
            Click("Up")
        }
        try FileAppend("One native Deal per client; first_tick=" ticks[1] " second_tick=" ticks[2] " delta_ms=" (ticks[2]-ticks[1]) ". Verify native overlap and receipts before retrying.`n","*")
        ExitApp(0)
    }
    Sleep(40)
}
ExitApp(9)
Guard(target) {
    if WinGetPID(target.win)!=target.pid || WinGetClass(target.win)!="YYGameMakerYY" || WinGetProcessPath(target.win)!=target.root "\STONKS-9800.exe"
        ExitApp(10)
    WinGetClientPos(,,&width,&height,target.win)
    if width!=1280 || height!=720
        ExitApp(11)
}
OpenDay(target) {
    stream:=FileOpen(target.root "\native-bridge.log","r","UTF-8")
    stream.Seek(-Min(stream.Length,16384),2)
    tail:=stream.Read(),stream.Close()
    newest:="",tick:=0
    for line in StrSplit(tail,"`n") {
        if RegExMatch(line,"^(\d+) native_client_trade_ui exchange=present",&match)
            newest:=line,tick:=Integer(match[1])
    }
    if !tick || A_TickCount<tick || A_TickCount-tick>500
        return ""
    if !InStr(newest,"cutoff_stage=open") || !InStr(newest,"ui_closed=zero") || !InStr(newest,"ui_ready=one") || !InStr(newest,"private_ban=zero") || !RegExMatch(newest,"frame_weekday=[1-5] ")
        return ""
    if !RegExMatch(newest,"frame_timer=([0-9]+(?:\.[0-9]+)?) ",&timer) || Number(timer[1])>55
        return ""
    if !RegExMatch(newest,"frame_date=([0-9]+(?:\.[0-9]+)?) ",&date)
        return ""
    return date[1]
}
