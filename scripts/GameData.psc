Scriptname GameData Hidden

; ---- Skyshim の宣言(SKSE の GameData と同じ名前の関数。実装は Skyshim 側) ----
; 実装: le\papyrus\skse_api.cpp(LE だけ。XPMSE が使う)

; 指定した esp / esm の矢とボルトを返す。keywords を渡すと、そのキーワードをすべて持つものだけ。playable が真なら、プレイヤーが使えるものだけ。
Form[] Function GetAllAmmo(string modName, Keyword[] keywords = None, bool playable = true) global native
