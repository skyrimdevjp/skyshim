Scriptname ModEvent Hidden
; Skyshim: SKSE の ModEvent と同じ宣言。実装: src\papyrus\skse_api.cpp、src\events\events.cpp。
; Create で番号を受け取り、Push* で値を積み、Send で送る。受け取る関数には、積んだ値だけが順に渡される。

int Function Create(string eventName) global native
bool Function Send(int handle) global native
Function Release(int handle) global native
Function PushBool(int handle, bool value) global native
Function PushInt(int handle, int value) global native
Function PushFloat(int handle, float value) global native
Function PushString(int handle, string value) global native
Function PushForm(int handle, Form value) global native
