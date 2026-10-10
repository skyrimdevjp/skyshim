Scriptname ColorForm extends Form Hidden
; Skyshim: Enhanced Character Edit が使う部分だけの宣言(署名の互換性のためだけに書いたもの)。
; 実装は Skyshim 側(src\papyrus\form_api.cpp、1.5.97 だけ)にある。

; 色(0xAARRGGBB の整数)の読み書き。
int Function GetColor() native
Function SetColor(int color) native
