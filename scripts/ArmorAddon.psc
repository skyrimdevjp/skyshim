Scriptname ArmorAddon extends Form Hidden
; Skyshim: 防具の見た目の部品(ARMA)。SKSE が加えるスクリプトで、NiOverride などが型として使う。
; 型の名前の登録と実装: src\papyrus\skse_api.cpp。

; 部品が使う部位のビットマスク(1.5.97 だけ)。
int Function GetSlotMask() native

; 部位のマスクにビットを足す、または取り除く。戻り値は書き換えたあとのマスク(1.5.97 だけ)。
int Function AddSlotToMask(int slotMask) native
int Function RemoveSlotFromMask(int slotMask) native
