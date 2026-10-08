Scriptname StringUtil Hidden
; Skyshim: SkyUI が使う部分だけの宣言(署名の互換性のためだけに書いたもの)。
; 実装は Skyshim 側(src\papyrus\register.cpp)にある。長さと位置は、文字数ではなくバイト数で数える。

; 文字列の一部を返す。startIndex は開始位置、len は長さ(-1 なら末尾まで)。
string Function Substring(string str, int startIndex, int len = 0) global native
; 文字列の長さを返す。
int Function GetLength(string str) global native

; 実装: src\papyrus\skse_api.cpp(SexLab が使う)
; index 番目の 1 文字。
string Function GetNthChar(string s, int index) global native
; 最初の 1 文字の種類。
bool Function IsLetter(string c) global native
bool Function IsDigit(string c) global native
bool Function IsPunctuation(string c) global native
bool Function IsPrintable(string c) global native
; toFind を探す(大文字と小文字は区別しない)。見つからなければ -1。
int Function Find(string s, string toFind, int startIndex = 0) global native
; 文字の番号と、番号の文字。
int Function AsOrd(string c) global native
string Function AsChar(int c) global native
; delim のどれかの文字で分ける。
string[] Function Split(string s, string delim) global native
