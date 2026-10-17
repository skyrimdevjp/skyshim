Scriptname NetImmerse Hidden
; Skyshim: SOS(Schlongs of Skyrim)が使う部分だけの宣言(署名の互換性のためだけに書いたもの)。
; 実装は Skyshim 側(src\papyrus\skse_api.cpp、1.5.97 だけ)にある。

; 参照の 3D(firstPerson が真なら一人称の 3D)に、その名前のノードがあるか。3D が読み込まれていなければ偽。
bool Function HasNode(ObjectReference ref, string node, bool firstPerson) global native

; 実装: le\papyrus\skse_api.cpp(LE だけ。XPMSE が使う)
; ノードの大きさ(拡大率)を読む、変える。
float Function GetNodeScale(ObjectReference ref, string node, bool firstPerson) global native
Function SetNodeScale(ObjectReference ref, string node, float scale, bool firstPerson) global native
