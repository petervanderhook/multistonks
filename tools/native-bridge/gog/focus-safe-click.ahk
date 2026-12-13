#Requires AutoHotkey v2.0
#SingleInstance Off
if A_Args.Length != 1
    ExitApp(2)
handle := Integer(A_Args[1])
win := "ahk_id " handle
if WinGetClass(win) != "YYGameMakerYY" || !RegExMatch(WinGetProcessPath(win), "i)\\native-bridge\\smoke-gog\\STONKS-9800\.exe$")
    ExitApp(3)
WinGetClientPos(&cx,&cy,&w,&h,win)
if w != 2560 || h != 1440
    ExitApp(4)
; Observed inert lower-right Art Collection panel on the Home screen.
CoordMode("Mouse","Screen")
MouseMove(cx+2300,cy+1000,0)
MouseGetPos(,,&under)
root := DllCall("GetAncestor","Ptr",under,"UInt",2,"Ptr")
if root != handle
    ExitApp(5)
Click("Down")
Sleep(50)
Click("Up")
if !WinWaitActive(win,,2)
    ExitApp(6)
FileAppend("GOG focused through observed Home panel; placement unchanged.`n","*")
