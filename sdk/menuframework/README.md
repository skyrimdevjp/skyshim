# Skyshim のメニューの SDK

SKSE プラグインに、ゲームの中の設定画面(Mod Control Panel)を付けるための SDK です。[SKSE Menu Framework SDK](https://github.com/Thiago099/SKSE-Menu-Framework-SDK)(Thiago Kaique、MIT)を Skyshim 用に移植したもので、関数の名前と使い方は同じです。

元の SDK との違いは次の 3 つです。

- 画面を描く DLL が `skyshim_menuframework.dll` になりました。Skyshim に付いているので、利用者が別に入れるものはありません。`SKSEMenuFramework.dll` と `imgui.dll` は使いません。
- ImGui の版が 1.90.7 から 1.92.9(docking 版)に上がりました。
- 動くのは Skyshim の Skyrim SE 1.5.97 だけです。

**元の SDK でビルドした DLL は、そのままでは動きません。** この SDK でビルドし直してください。

## プラグインに組み込む

CMake に次の 2 行を足します。

```cmake
include("<この SDK のフォルダ>/cmake/SkyshimMenuFramework.cmake")
addMenuFramework(${PROJECT_NAME})
```

元の書き方 `addMenuFramework("$ENV{SKYRIM_MODS_FOLDER}" "$ENV{IMGUI_LIB_FOLDER}")` のままでも動きます。その場合、渡したフォルダは使わず、`${PROJECT_NAME}` に組み込みます。CMakeLists.txt の中にある元の `function(addMenuFramework ...)` は消してください。

CMake を使わないときは、`include` をヘッダーの検索先に足し、`lib/skyshim_menuframework.lib` をリンクします。

## 使い方

```cpp
#include "SKSEMenuFramework.h"

void __stdcall Render() {
    static bool enabled = true;
    ImGui::Checkbox("Enabled", &enabled);
}

// SKSEPlugin_Load などで 1 回だけ呼ぶ
void Register() {
    SKSEMenuFramework::SetSection("My Mod");
    SKSEMenuFramework::AddSectionItem("Settings", Render);
}
```

| 関数 | 働き |
| :-- | :-- |
| `SKSEMenuFramework::SetSection(名前)` | この後に足す項目の節。MOD の名前にする |
| `SKSEMenuFramework::AddSectionItem(名前, 関数)` | 項目を足す。名前を `/` で区切ると、段を分けられる |
| `SKSEMenuFramework::AddWindow(関数)` | 独立したウィンドウを足す。戻り値(`MENU_WINDOW`)の `IsOpen` を `true` にすると開く |
| `FontAwesome::PushSolid()`、`PushRegular()`、`PushBrands()`、`Pop()` | Font Awesome のアイコンを出せるようにする。使い終わったら `Pop()` を呼ぶ |
| `FontAwesome::UnicodeToUtf8(番号)` | アイコンの番号を文字列にする |

動く例が [example/plugin.cpp](example/plugin.cpp) にあります。

登録した関数は、画面を描くスレッドから呼ばれます。ゲームの状態を変える処理は、SKSE の `TaskInterface` でメインスレッドに回してください。

- 登録は、どのスレッドからでも、描いている途中でもできます。
- 登録する関数は、`SKSEMenuFramework.h` を読み込んだ DLL の中に置きます。ほかの DLL の関数は登録できません。
- 登録したプラグインの DLL は、ゲームが終わるまで解放されません。

## ImGui 1.90.7 から移すとき

多くのコードは、ビルドし直すだけで動きます。直す必要があるのは、主に次の場所です。

| 1.90.7 での書き方 | 1.92.9 での書き方 |
| :-- | :-- |
| `ImGui::Image(srv, size)`(`srv` は `ID3D11ShaderResourceView*`) | `ImGui::Image((ImTextureID)(intptr_t)srv, size)`。`ImTextureID` がポインターから 64 ビットの整数に変わった。`ImageButton` と `AddImage` も同じ |
| `ImageButton(srv, size, ...)`(名前なし) | `ImageButton("名前", ...)` |
| `Image` の色の引数(`tint_col`) | `ImageWithBg` |
| `font->FontSize` | `font->LegacySize` |
| `io.FontGlobalScale` | `style.FontScaleMain`。ただし、Skyshim が画面の高さに合わせて設定するので、プラグインからは変えない |

`imgui_internal.h` を使っているコードは、ほかにも直す場所があるかもしれません。

別の版の ImGui のヘッダーでビルドすると、コンパイルの時点でエラーになります。

版が同じでも、`imconfig.h` を変えたり、`IMGUI_USE_WCHAR32` などを定義したりすると、構造体の形が変わります。Skyshim は登録のときにこれを確かめ、合わないプラグインの画面は出しません。プラグインとゲームは、そのまま動きます。理由は `skyshim.log` の `MENU_FRAMEWORK warning:` の行に出ます。

## 利用者の設定

- 開くキーは F1 です。項目が 1 つも無いときは開きません。Esc で閉じます。
- 設定は `Data\SKSE\Plugins\SkyshimMenuFramework.ini` で変えられます([見本](SkyshimMenuFramework.ini))。項目は元の `SKSEMenuFramework.ini` と同じで、文字の大きさ(`FontSize`)を足しました。
- アイコンのフォント(`fa-solid-900.ttf`、`fa-regular-400.ttf`、`fa-brands-400.ttf`)は `Data\SKSE\Plugins\Fonts` に置きます。同じ場所に `SkyrimMenuFont.ttf` があれば、本文の文字に使います。
- 日本語は表示できますが、IME を使った入力はできません。

## ライセンス

[licenses](licenses) を見てください。元の SDK と Dear ImGui は、どちらも MIT ライセンスです。
