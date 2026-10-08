Scriptname Camera Hidden
; Skyshim: SexLab が使う部分だけの宣言。実装: src\papyrus\skse_api.cpp(1.5.97 だけ)。

; カメラの状態(0 = 一人称、8 = 三人称 など)。分からなければ -1。
int Function GetCameraState() global native
