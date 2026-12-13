#Requires AutoHotkey v2.0
#SingleInstance Off
DetectHiddenWindows(true)

usage := "Usage: stonks-dev.ahk [open|open-native-test|open-native-gog-test|open-secondary|list|close|reload|focus-check|dismiss-crash|test-load-notices|title-probe|api-probe|socket-probe|world-probe|clock-state|host-session|guest-session|keys KEY ...|click X Y WIDTH HEIGHT]"
action := A_Args.Length ? A_Args[1] : "open"
if (action = "click" && A_Args.Length != 5) || (action = "keys" && A_Args.Length < 2)
    || (action != "click" && action != "keys" && A_Args.Length > 1) {
    Fail(usage)
}
if action = "dismiss-crash" {
    DismissCrash()
    ExitApp(0)
}
if !RegExMatch(action, "^(open|open-native-test|open-native-gog-test|open-secondary|list|close|reload|focus-check|test-load-notices|title-probe|api-probe|socket-probe|world-probe|clock-state|host-session|guest-session|keys|click)$") {
    Fail(usage)
}

gameWindow := "ahk_exe STONKS-9800.exe ahk_class YYGameMakerYY"
games := WinGetList(gameWindow)
if action = "open-native-test" || action = "open-native-gog-test" {
    if games.Length {
        Fail("Close the existing STONKS window before opening the isolated native test.")
    }
    directory := A_ScriptDir "\native-bridge\" (action = "open-native-gog-test" ? "smoke-gog" : "smoke")
    executable := directory "\STONKS-9800.exe"
    if !FileExist(executable) || !FileExist(directory "\mods\Native\AurieCore.dll") {
        Fail("Prepare the isolated native test copy first.")
    }
    Run('"' executable '" -inawindow', directory, , &testPid)
    testWindow := WinWait("ahk_pid " testPid " ahk_class YYGameMakerYY", , 45)
    if !testWindow {
        Fail("The isolated native test did not expose its GameMaker window; inspect aurie.log.")
    }
    if WinGetProcessPath(testWindow) != executable {
        Fail("The native test opened an unexpected executable.")
    }
    WinActivate(testWindow)
    FileAppend("Opened the isolated native test window.`n", "*")
    ExitApp(0)
}
if action = "list" {
    for handle in games {
        FileAppend(handle "`n", "*")
    }
    ExitApp(0)
}
if action = "open-secondary" {
    directory := A_ScriptDir "\.."
    executable := directory "\STONKS-9800.exe"
    Run('"' executable '" -inawindow', directory, , &pid)
    game := WinWait("ahk_pid " pid " " gameWindow, , 15)
    if !game {
        Fail("The game did not open another instance.")
    }
    FileAppend(game "`n", "*")
    ExitApp(0)
}
selectedWindow := EnvGet("STONKS_DEV_WINDOW")
; The isolated PowerShell helpers bind a process-local exact edition/namespace.
; Manual invocations without this binding retain their existing behavior.
testEdition := EnvGet("STONKS_DEV_TEST_EDITION")
testNamespace := EnvGet("STONKS_DEV_TEST_NAMESPACE")
isolatedExpected := ""
if testEdition != "" {
    if !RegExMatch(testEdition,"^(gog|steam)$") || StrLen(testNamespace) > 12
        || !RegExMatch(testNamespace,"^(?:[a-z][a-z0-9]*(?:-[a-z0-9]+)*)?\z") || selectedWindow = ""
        Fail("Invalid isolated edition/namespace/window binding.")
    namespaceSuffix := testNamespace = "" ? "" : "-" testNamespace
    isolatedExpected := A_ScriptDir "\native-bridge\build\smoke-" testEdition namespaceSuffix "\STONKS-9800.exe"
}
if selectedWindow != "" {
    if !RegExMatch(selectedWindow, "^\d+$") {
        Fail("Invalid STONKS-9800 window ID.")
    }
    game := WinExist("ahk_id " selectedWindow " " gameWindow)
    if !game {
        Fail("The selected STONKS-9800 window is closed.")
    }
} else if games.Length > 1 {
    Fail("More than one STONKS-9800 window is open.")
} else {
    game := games.Length = 1 ? games[1] : 0
}
if isolatedExpected != "" && (!game || WinGetProcessPath("ahk_id " game) != isolatedExpected)
    Fail("Isolated executable path does not match the requested edition/namespace.")
if action = "close" {
    if game {
        game := "ahk_id " game
        WinClose(game)
        if !WinWaitClose(game, , 5) {
            Fail("STONKS-9800 is still open and may require an in-game confirmation.")
        }
    }
    ExitApp(0)
}
if !game {
    Run("steam://rungameid/1539140")
    game := WinWait(gameWindow, , 45)
}
if !game {
    Fail("Steam did not open a STONKS-9800 window.")
}

game := "ahk_id " game
if WinGetMinMax(game) = -1
    WinRestore(game)
WinShow(game)
WinActivate(game)
if !WinWaitActive(game, , 5) {
    Fail("Could not focus STONKS-9800.")
}
Sleep(160)
if !WinActive(game) {
    active := DllCall("GetForegroundWindow", "Ptr")
    detail := " foreground_hwnd=" active
    if active {
        try detail .= " pid=" WinGetPID("ahk_id " active) " class=" WinGetClass("ahk_id " active)
    }
    Fail("STONKS-9800 lost focus while restoring its window." detail)
}
if action = "open" {
    ExitApp(0)
}
if action = "focus-check" {
    SendEvent("!{Tab}")
    Sleep(1200)
    if WinActive(game) {
        Fail("Focus did not move away from STONKS; no background-window result.")
    }
    if WinGetMinMax(game) = -1 {
        Fail("STONKS minimized after switching away.")
    }
    FileAppend("STONKS lost focus and stayed visible without minimizing.`n", "*")
    ExitApp(0)
}

if action = "click" {
    for index, coordinate in A_Args {
        if index > 1 && !RegExMatch(coordinate, "^\d{1,5}$") {
            Fail(usage)
        }
    }
    x := Integer(A_Args[2])
    y := Integer(A_Args[3])
    width := Integer(A_Args[4])
    height := Integer(A_Args[5])
    ClickGame(game, x, y, width, height)
    ExitApp(0)
}

SetKeyDelay(0, 60)
if action = "keys" {
    for index, gameKey in A_Args {
        if index > 1 && !RegExMatch(gameKey, "i)^(Enter|Escape|Up|Down|Left|Right|WheelUp|WheelDown|Space|Backspace|F5|F6|F7|F8|F9|F10|F11|[0-9A-Z])$") {
            Fail("Unsupported game key: " gameKey)
        }
    }
    for index, gameKey in A_Args {
        if index > 1 {
            if !WinActive(game) {
                Fail("The game lost focus before the key sequence finished.")
            }
            SendEvent("{" gameKey "}")
            Sleep(180)
        }
    }
    ExitApp(0)
}

logPath := EnvGet("LOCALAPPDATA") "\STONKS_9800\stonks-multiplayer-probe.log"
SplitPath(WinGetProcessPath(game), , &nativeDirectory)
if FileExist(nativeDirectory "\native-clock-probe.enabled") && FileExist(nativeDirectory "\native-bridge.log") {
    logPath := nativeDirectory "\native-bridge.log"
}
if action = "test-load-notices" {
    for notice in [{field: "text=load notice", y: 865}, {field: "title=save mods notice", y: 965}] {
        if !WinActive(game) || !FileExist(logPath) {
            Fail("Focus the test game with the multiplayer prototype enabled.")
        }
        previousSize := FileGetSize(logPath)
        SendEvent("{F9}")
        update := WaitForLog(logPath, previousSize, "clock popup owner 1 notice fields", 1500)
        if !InStr(update, notice.field) {
            Fail("The expected load notice was not identified: " notice.field)
        }
        ClickGame(game, 1300, notice.y, 2560, 1440)
        Sleep(400)
    }
    previousSize := FileGetSize(logPath)
    SendEvent("{F9}")
    if !WaitForLog(logPath, previousSize, "clock pause owner count 0", 1500) {
        Fail("The host clock still has a pause owner.")
    }
    FileAppend("Dismissed both test-load notices and verified the pause owner cleared.`n", "*")
    ExitApp(0)
}
previousSize := FileExist(logPath) ? FileGetSize(logPath) : 0
switch action {
    case "title-probe":
        key := "{F8}"
        success := "title layer rendered"
    case "api-probe":
        key := "+{F7}"
        success := "api capability probe finished"
    case "clock-state":
        key := "{F9}"
        success := "clock probe"
    case "socket-probe":
        key := "{F10}"
        success := "loopback round trip verified"
    case "world-probe":
        key := "{F10}"
        success := "loopback market snapshot verified"
    case "host-session":
        key := "{h}"
        success := "session accepted host"
    case "guest-session":
        key := "{j}"
        success := "session accepted guest"
    default:
        key := "{F6}"
        success := "dev reload finished"
}
if action = "host-session" || action = "guest-session" {
    ticket := EnvGet("STONKS_DEV_TICKET")
    if !RegExMatch(ticket, "^[a-f0-9]{32}$") {
        Fail("Set STONKS_DEV_TICKET to a local relay ticket.")
    }
    previousClipboard := ClipboardAll()
    try {
        A_Clipboard := ticket
        if !WinActive(game) {
            throw Error("The game lost focus before entering the ticket.")
        }
        SendEvent(key)
        Sleep(220)
    } finally {
        A_Clipboard := previousClipboard
    }
} else {
    SendEvent(key)
}
if !WaitForLog(logPath, previousSize, success, 5000) {
    Fail("No confirmation for " action ". Check the prototype log and the game’s title menu.")
}
FileAppend(success "`n", "*")
ExitApp(0)

WaitForLog(logPath, previousSize, success, timeout) {
    deadline := A_TickCount + timeout
    while A_TickCount < deadline {
        if FileExist(logPath) {
            stream := FileOpen(logPath, "r", "UTF-8")
            stream.Pos := Min(previousSize, stream.Length)
            update := stream.Read()
            stream.Close()
            if InStr(update, success) {
                return update
            }
            if InStr(update, "dev reload failed") || InStr(update, "loopback probe failed") || InStr(update, "session closed:") {
                Fail(update)
            }
        }
        Sleep(100)
    }
    return ""
}

ClickGame(game, x, y, width, height) {
    WinGetClientPos(,, &clientWidth, &clientHeight, game)
    if x >= width || y >= height || clientWidth != width || clientHeight != height {
        Fail("The game client size or click coordinates no longer match the screenshot.")
    }
    CoordMode("Mouse", "Client")
    MouseMove(x, y, 0)
    Sleep(60)
    MouseGetPos(,, &underPointer)
    underRoot := DllCall("GetAncestor", "Ptr", underPointer, "UInt", 2, "Ptr")
    if !WinActive(game) || "ahk_id " underRoot != game {
        Fail("The click target is no longer the focused game window.")
    }
    Click("Down")
    ; A native settlement may briefly block the game thread. Hold long enough
    ; for the next input sample without sending a repeated click.
    Sleep(200)
    Click("Up")
}

Fail(message) {
    FileAppend(message "`n", "**")
    ExitApp(1)
}

DismissCrash() {
    for dialog in WinGetList("ahk_class #32770 ahk_exe STONKS-9800.exe") {
        target := "ahk_id " dialog
        content := WinGetText(target)
        if !InStr(content, "Sorry, an error occurred and STONKS-9800 had to close.")
            || !InStr(content, "Would you like to submit this error and your save file as a bug report?") {
            continue
        }
        decline := ControlGetHwnd("Button2", target)
        declineId := DllCall("GetDlgCtrlID", "Ptr", decline, "Int")
        if ControlGetText(decline, target) != "No" || declineId != 1067 {
            Fail("The crash dialog matched, but its No button could not be verified.")
        }
        ; WM_COMMAND with BN_CLICKED works without activating the crash dialog.
        PostMessage(0x0111, declineId, decline, , target)
        if !WinWaitClose(target, , 5) {
            Fail("The crash dialog did not close.")
        }
        FileAppend("Dismissed the STONKS-9800 crash dialog with No.`n", "*")
        return
    }
    FileAppend("No STONKS-9800 crash dialog is open.`n", "*")
}
