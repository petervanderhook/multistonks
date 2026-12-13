#Requires AutoHotkey v2.0
#SingleInstance Off
DetectHiddenWindows(true)
; Observed 1440x900 and 1280x720 native registration layouts.
; Caller MUST just observe the requested native form stage. Default is
; PERSONAL IDENTIFICATION; an explicit stage resumes interrupted navigation.
; Creates random TEST names and selects Driver (unlocked profile) or three
; starter traits (fresh profile); stops at the final native Yes/No.
; Never confirms gostart, loads a save, or changes an existing character.
if A_Args.Length < 3 || A_Args.Length > 6
    ExitApp(2)
handle := Integer(A_Args[1])
pid := Integer(A_Args[2])
edition := A_Args[3]
traits := A_Args.Length >= 4 ? A_Args[4] : "driver"
testNamespace := A_Args.Length >= 5 ? A_Args[5] : EnvGet("STONKS_DEV_TEST_NAMESPACE")
stage := A_Args.Length = 6 ? A_Args[6] : "registration"
if !RegExMatch(stage,"^(registration|name|appearance|perks)$")
    ExitApp(3)
if StrLen(testNamespace) > 12 || !RegExMatch(testNamespace,"^(?:[a-z][a-z0-9]*(?:-[a-z0-9]+)*)?\z")
    ExitApp(3)
namespaceSuffix := testNamespace = "" ? "" : "-" testNamespace
win := "ahk_id " handle
if !RegExMatch(edition,"^(gog|steam)$") || !RegExMatch(traits,"^(driver|starter)$")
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
    advance := [1070,784], surname := [627,309], firstName := [1270,309]
    nextPage := [430,694], firstTrait := [89,207], parents := [86,376], book := [86,489]
} else if width = 1280 && height = 720 {
    advance := [940,640], surname := [568,240], firstName := [1105,240]
    nextPage := [400,563], firstTrait := [114,158], parents := [110,299], book := [110,395]
} else {
    ExitApp(7)
}
CoordMode("Mouse","Client")
if stage = "registration" {
    ClickObserved(advance*) ; registration -> name
    stage := "name"
}
if stage = "name" {
    ClickObserved(surname*) ; random test surname
    ClickObserved(firstName*) ; random test first name
    ClickObserved(advance*) ; name -> appearance
    stage := "appearance"
}
if stage = "appearance"
    ClickObserved(advance*) ; appearance -> perks
if traits = "driver" {
    ClickObserved(nextPage*) ; perks page2
    ClickObserved(nextPage*) ; perks page3
    ClickObserved(firstTrait*) ; Driver (must already be unlocked)
} else if traits = "starter" {
    ClickObserved(firstTrait*) ; Corporate friend
    ClickObserved(parents*) ; Rich Parents
    ClickObserved(book*) ; Bookworm
}
ClickObserved(advance*) ; summary
ClickObserved(advance*) ; native final confirmation; STOP
try FileAppend("Test character navigation finished; inspect final confirmation before input.`n","*")
ExitApp(0)
ClickObserved(x,y) {
    global win,handle,pid
    if !WinActive(win) {
        try FileAppend("Character navigation stopped: foreground_pid=" WinGetPID("A") " foreground_class=" WinGetClass("A") " target_pid=" pid "`n","**")
        ExitApp(10)
    }
    MouseMove(x,y,0)
    ; Let the native hover row settle before pressing. The runner can take
    ; several frames to finish a form transition while both clients load.
    Sleep(250)
    MouseGetPos(,,&under)
    if DllCall("GetAncestor","Ptr",under,"UInt",2,"Ptr") != handle
        ExitApp(11)
    Click("Down")
    Sleep(300)
    Click("Up")
    Sleep(3000)
}
