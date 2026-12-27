# ビルドと動作確認の手順

SkyUI を SKSE なしで動かすための Skyshim(`skyshim.dll` と `skyshim_loader.exe`)を、
Skyrim Special Edition 1.5.97 向けにビルドして動かす手順。
問題が出たときは、`PROBLEMS.md` を参照する。

## 1. 必要なもの

| 項目 | 内容 |
|---|---|
| Visual Studio | 2022(17.8 以降)または 2026。ワークロード「C++ によるデスクトップ開発」(MSVC、Windows SDK、CMake、Ninja を含む) |
| CMake | 3.24 以降(Visual Studio 付属で足りる) |
| Git | リポジトリの取得に使用 |
| vcpkg | 依存ライブラリ(`rsm-binary-io`、`spdlog`)の取得に使用。インターネット接続が必要 |

vcpkg の準備(例):

```
cd /d D:\work
git clone https://github.com/microsoft/vcpkg.git
D:\work\vcpkg\bootstrap-vcpkg.bat
```

`bootstrap-vcpkg.bat` が無いときは、clone に失敗している。Visual Studio 付属の vcpkg には、このファイルが含まれないので、別に clone する。

## 2. ビルド(Skyrim 1.5.97 用)

**「x64 Native Tools Command Prompt for VS」** で行う。通常のコマンドプロンプトでは、コンパイラと Ninja が見つからない。

### 2.1 コンパイラの版を揃える(重要)

同じ Visual Studio の中に複数のツールセットが入っていると、vcpkg が使う版と、プロンプトの既定の版が違うことがある。
違うと、`spdlog.lib` のリンクで未解決のシンボル(`__std_find_first_of_trivial_pos_1`)が出る。

```
dir "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Tools\MSVC"
findstr /s /c:"compiler identification" <vcpkg のフォルダ>\buildtrees\spdlog\*.log
```

2 行目に出た版(例: `MSVC 19.44`)に合わせて、プロンプトを初期化する。

```
call "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat" -vcvars_ver=14.44
cl
```

`cl` が `Version 19.44.xxxxx` と表示されることを確認する。ビルドのたびに、この手順を行う。

> **毎回、`-vcvars_ver=14.44` を付けた `vcvars64.bat` を、実行してからビルドする。** 付けずに(既定のツールセットで)ビルドすると、`__std_find_last_trivial_1` や `__std_remove_8` などの未解決のシンボルで、リンクに失敗する(`PROBLEMS.md` の問題 16)。
>
> 毎回、同じ手順になるように、次のような `build.bat` を作っておくと、間違いが減る。
>
> ```
> @echo off
> call "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat" -vcvars_ver=14.44
> cd /d <skyshim のフォルダ>
> cmake --build build-se
> ```

### 2.2 設定とビルド

```
cd /d <skyshim のフォルダ>
cmake -S . -B build-se -G Ninja -DCMAKE_BUILD_TYPE=Release ^
  -DCMAKE_TOOLCHAIN_FILE=<vcpkg のフォルダ>/scripts/buildsystems/vcpkg.cmake ^
  -DVCPKG_TARGET_TRIPLET=x64-windows-static-md ^
  -DSKYRIM_SUPPORT_AE=OFF
cmake --build build-se
```

- 成果物: `build-se\skyshim.dll` と `build-se\skyshim_loader.exe`(同じフォルダに置いたまま使う)
- 初回は、vcpkg が依存ライブラリをビルドするため、時間がかかる。
- `cmake --preset se-1-5-97` は、`CMakePresets.json` の `toolchainFile` がこのリポジトリの作者の環境のパスを指しているため、そのままでは使えない。プリセットを使うなら、そのパスを書き換える。
- 2026-10-07: 作者の環境で、プラグインなどのソースのフォルダが `E:\work\work_skyrim\src\SE`(SE 用)と `src\LE`(LE 用)に分けられた。vcpkg は `E:\work\work_skyrim\src\SE\skse\vcpkg`。`CMakePresets.json` の `toolchainFile` もこの場所に直した。この PC の環境変数 `VCPKG_ROOT` は古い場所(`E:\work\work_skyrim\skse\vcpkg`)のままなので、ビルドの前に `set VCPKG_ROOT=E:\work\work_skyrim\src\SE\skse\vcpkg` とする。場所を変えたあとは `cmake --preset <名前> --fresh` で設定をやり直す(ビルドの場所に、古い vcpkg の場所が記録されているため)。
- ビルドの出力に `Performing Test CMAKE_HAVE_LIBC_PTHREAD - Failed` と出るのは、Windows に pthread が無いことの確認で、エラーではない。
- 日本語環境では、`メモ: インクルード ファイル:` の行が大量に出る場合がある。エラーではない。失敗の判断は、`error` と `FAILED` で行う。
- 設定をやり直すときは、`build-se` を削除してから `cmake` を実行する。

## 3. 動作確認の前提

1. Skyrim Special Edition **1.5.97**(1.6 以降は未対応)。
2. **Address Library**(`version-1-5-97-0.bin`)を、ゲームの `Data\SKSE\Plugins` に置く。MO2 なら、Address Library の MOD を、使うプロファイルで有効にする(プロファイルごとに、有効かどうかが別)。
3. SkyUI 5.2 SE を有効にする(`SkyUI_SE.esp` と `SkyUI_SE.bsa`)。
4. `Documents\My Games\Skyrim Special Edition\Skyrim.ini` の `[Papyrus]` に、次の 3 行を入れる。

```
iMinMemoryPageSize=128
iMaxMemoryPageSize=512
iMaxAllocatedMemoryBytes=1048576
```

5. **SKSE では起動しない**(SKSE が入っていると、検証にならない)。
6. SKSE プラグイン(`Data\SKSE\Plugins` の DLL)が、プリローダー経由でプロセスに読み込まれる環境では、そのプラグインがクラッシュする場合がある。例: SSE Engine Fixes(`EngineFixes.dll` と `d3dx9_42.dll`)。切り分けのため、一時的に外して試す。

## 4. 起動方法

### 4.1 MO2 を使う場合

「実行ファイルを編集」で、次のように登録する。

| 項目 | 値 |
|---|---|
| Binary | `build-se\skyshim_loader.exe` のパス |
| Start in | MO2 が使うゲームフォルダ(`ModOrganizer.ini` の `gamePath` と同じ値) |
| Arguments | 空欄 |

「Apply」を押してから「OK」で閉じる。Apply を押さないと、保存されない。

### 4.2 MO2 を使わない場合

```
build-se\skyshim_loader.exe "<ゲームフォルダ>"
```

## 5. 確認するログ

| ファイル | 内容 |
|---|---|
| `Documents\My Games\Skyrim Special Edition\Skyshim\skyshim.log` | Skyshim のログ。起動のたびに上書きされる |
| `build-se\loader.log` | ローダーが受け取った引数、作業フォルダ、起動する `SkyrimSE.exe` のパス |
| `Documents\My Games\Skyrim Special Edition\Logs\Script\Papyrus.0.log` | Papyrus のログ(`Skyrim.ini` の `[Papyrus]` の `bEnableLogging=1` と `bEnableTrace=1` が必要。`Logs\Script` フォルダが無いと出ないので、手で作る) |

`skyshim.log` の正常時の主な行:

```
ADDRESS_DB_FILE=PASS ...
REL_MODULE=PASS
ADDRESS_LIBRARY=PASS
MAIN_THREAD_HOOK=PASS
PAPYRUS_NATIVES_REGISTERED=PASS
TRANSLATIONS_IMPORTED=PASS files=N entries=M
SKSE_JS_INJECT=PASS wrapped N menu creators
EVENT_SINKS_INSTALLED=PASS
```

致命的な例外(アクセス違反など)が起きると、`EXCEPTION code=... module=... +0x...` の行が出る。`module=` が Skyshim 以外の DLL なら、その DLL が原因の候補になる。

## 6. 動作確認の項目

- システムメニューに「MOD設定」が出て、SkyUI の設定項目が表示される(日本語のページ名)
- MCM のキー割り当てが動く
- インベントリ、魔法、お気に入り(グループ含む)、コンテナ、売買が SkyUI の見た目で動く
- アクティブ効果ウィジェットが、画面に出る
- 錬金メニューが SkyUI の見た目になる
- マップが動く(ホイールのズームは動く。場所検索は、アイコンの選択のみで、地図の移動はしない)
- セーブしてからロードしても、お気に入りのグループや MCM の設定が保たれる

## 7. 未実装・既知の制限

- 仮の実装(呼ばれると、ログに `SKSE_JS_STUB_CALLED <名前>` を 1 回出す): `ExtendData`、`ForceContainerCategorization`、`ExtendAlchemyCategories`、`ShowOnMap`、`EnableMapMenuMouseWheel`、`GetLastControl`、`GetMappedKey`、`ExtendForm`
- Skyrim 1.7.104(`-DSKYRIM_SUPPORT_AE=ON`)は、実機で未確認。AE 版では、メインスレッドのフックを付けない。
- SKSE プラグイン(`Data\SKSE\Plugins` の DLL)は、読み込む(10 章)。プラグインに渡す機能の未実装の部分は、10.3 の表を参照する。
- ゲームパッドのボタンによるキー割り当ては、未対応。
- 進捗の詳細は、`STATUS.md` を参照する。

## 8. スクリプト(.pex)のビルド

Skyshim が登録したネイティブ関数は、スクリプト(`.pex`)の側に宣言が無いと、Papyrus に結び付かない。
SKSE を入れていない環境では、SKSE が提供していた次の `.pex` が無いので、ここで作る。

| 種類 | スクリプト | 作り方 |
|---|---|---|
| 新規 | `SKSE`、`UI`、`Input`、`StringUtil`、`EquipSlot`、`Camera`、`ModEvent`、`ArmorAddon` | `scripts\*.psc` を、そのままコンパイルする |
| バニラの拡張 | `Form`、`Game`、`Utility`、`Math`、`Actor`、`Armor`、`Weapon`、`Spell`、`Quest`、`Alias`、`ActiveMagicEffect`、`ObjectReference`、`Enchantment`、`Potion`、`Ingredient`、`Scroll`、`Race` | バニラの `.psc` に、`scripts\additions\<名前>.txt`(自作の最小限の宣言)を足して、コンパイルする |

- バニラの `.psc` は、このリポジトリに含めない。Creation Kit 付属の `Data\Source\Scripts` のものを使う。
- SKSE が入れた完全版(`Data\Scripts\Source` の `Form.psc` など)は、SkyUI が使わない関数と SKSE の説明を含むため、使わない。

実行(PowerShell):

```
.\scripts\build_pex.ps1 `
  -Compiler "<Creation Kit>\Papyrus Compiler\PapyrusCompiler.exe" `
  -VanillaSource "<Creation Kit のあるゲームフォルダ>\Data\Source\Scripts" `
  -Out "<出力先>" `
  -SkyUISource "<SkyUI-Community>\source\scripts"
```

- `-SkyUISource` は省略できる。指定すると、SkyUI の全スクリプトを、この追加宣言だけでコンパイルして、足りない SKSE の関数が無いかを確認する。
- 成功すると、`OK  Form.pex (...)` など 32 行(2026-10-08 の SexLab 対応で 13 個から 25 個、2026-10-10 の AddItemMenuSE と ECE の対応で 27 個、2026-10-12 の SOS 対応で 29 個、同日の LE の MOD 対応(10.27)で 32 個)と、「追加した宣言は、すべて .pex に入っています。」が出る。出力先の `.pex` を、MOD の `Scripts` フォルダに置いて使う。出力先には絶対パスも渡せる(以前は、絶対パスを渡すと壊れたパスになって止まった)。
- `-CheckSource <フォルダ>`(複数可)と `-CheckImport <フォルダ>`(複数可)を指定すると、そのフォルダの `.psc` を、この追加宣言だけでコンパイルして、足りない SKSE の関数が無いかを確認する(`-SkyUISource` と同じ考え方)。`-CheckImport` は、コンパイルに要るほかの MOD のスクリプト(コンパイルはしない)。SexLab の確認の例(2026-10-08、52 個がすべてコンパイルできた):
  ```
  & .\scripts\build_pex.ps1 -Compiler "E:\work\work_skyrim\skyrimSECK\Papyrus Compiler\PapyrusCompiler.exe" `
    -VanillaSource "E:\work\work_skyrim\skyrimSECK\Data\Source\Scripts" -Out <出力先> `
    -CheckSource @("<SexLab>\Source\Scripts", "<FNIS Behavior SE>\source\scripts") `
    -CheckImport @("E:\work\work_skyrim\SkyUI-Community\source\scripts", "<NetImmerse Override>\Scripts\Source", "<FNIS Creature Pack SE 7.0>\source\scripts")
  ```
  配列を渡すので、`powershell -File` ではなく、PowerShell の中から `&` で呼ぶ。
- LE の `.pex` も同じスクリプトで作るので、同じ 29 個になる。LE の Skyshim は、SexLab 対応で加えた関数を実装していない(呼ぶと Papyrus のログに `Unbound native function`)。
- スクリプトは、できた `.pex` に、`additions` の宣言が入っているかを、自分で検証する。入っていなければ、エラーで止まる。
- 追加する宣言を増やしたとき(新しいネイティブ関数を実装したとき)は、`additions\<名前>.txt` に宣言を足して、ビルドし直す。

注意(詳しくは `PROBLEMS.md` の問題 18〜20):
- **ソースのコメントは日本語だが、Papyrus のコンパイラは、日本語のコメントを正しく読めない。** `build_pex.ps1` は、コンパイル用の一時コピーから、コメントだけの行を取り除く。`scripts` のファイルを、直接 `PapyrusCompiler.exe` に渡さない。
- コンパイラは、作業フォルダにある同名の `.psc` を優先する。`build_pex.ps1` は、作業フォルダを一時フォルダにして、追加宣言付きの版が使われるようにしている。
- `build_pex.ps1` は、日本語を含むため、BOM 付き UTF-8 で保存してある(Windows PowerShell 5.1 は、BOM が無いと、日本語を正しく読めない)。編集したあとも、BOM 付きで保存する。
- 生成した `.pex` を、SKSE のスクリプトを一度も入れていない環境で動かす確認は、`build_pex.ps1` の修正(問題 19)のあとに、やり直す必要がある。

## 9. Skyrim LE(1.9.32、32 ビット)用のビルド

LE 用は `le\` 以下の独自のコードだけで作る(CommonLib と vcpkg は使わない。アドレスは 1.9.32.0.8 の固定値)。**32 ビットのツールチェーン**で設定する。

```
call "D:\vs2026\VC\Auxiliary\Build\vcvarsamd64_x86.bat"
cd /d E:\work\work_skyrim\独自SKSE\skyshim
cmake --preset le-1-9-32
cmake --build build-le
```

- 成果物: `build-le\skyshim_le.dll` と `build-le\skyshim_loader_le.exe`(同じフォルダに置いたまま使う)
- MO2(インスタンス「Skyrim LE」)の登録: Binary = `build-le\skyshim_loader_le.exe`、Start in = `E:\work\work_skyrim\skyrimLE`、引数なし
- ログ: `<Documents>\My Games\Skyrim\Skyshim\skyshim.log`(SE 版と別のフォルダ)、`build-le\loader_le.log`
- 64 ビットの環境(`vcvars64.bat`)で設定するとエラーで止まる(`le\CMakeLists.txt` の検査)
### 9.1 LE 版の構成と、起動時に確認するログ

LE 版は、SKSE 1.7.3 と同じ場所(固定アドレス)に割り込む。各割り込みは、設置の前に、その場所の命令列(`call` の飛び先や、置き換えるバイト列)が想定どおりかを確かめ、違えば `FAIL` を出して何もしない。起動後の `skyshim.log` で、次の行がすべて `PASS` であることを確認する。

| 行 | 内容(割り込み先) |
|---|---|
| `WINMAIN_HOOK=PASS` / `RUNTIME_VERSION=1.9.32.0` / `KNOWN_ADDRESS_CHECK=PASS` | 読み込みと版の確認(L1) |
| `PAPYRUS_HOOK=PASS` / `PAPYRUS_NATIVES_REGISTERED=PASS` / `EQUIPSLOT_TYPE ... resolved=1` | ネイティブ関数の登録(`RegisterPapyrusFunctions` の呼び出し 0x008D83CB)(L2、L5) |
| `SCALEFORM_HOOK=PASS` / `SKSE_JS_INJECT=PASS view=...` | SWF ごとの `_global.skse` の注入(0x00A60C80+0xB8)(L3) |
| `MAIN_THREAD_HOOK=PASS` | メインスレッドでの処理(`UIManager::ProcessEventQueue` の呼び出し 0x00A5DB78)(L4) |
| `EVENT_HOOK=PASS` / `EVENT_SINKS_INSTALLED=PASS (menu=1 input=1)` | メニュー開閉と入力の受け口(`PlayerControls` の構築 0x0069C82F の直後)(L4) |
| `TRANSLATION_HOOK=PASS` / `TRANSLATIONS_IMPORTED=PASS files=... entries=...` | 翻訳ファイルの読み込み(`GFxLoader` の構築 0x0069D9A7 の直後)。SkyUI を入れると `files` が 1 以上になる(L4) |
| `EXTEND_*_HOOK=PASS` ×9、`CONTAINER_CATEGORY_HOOK=PASS`、`MAP_WHEEL_HOOK=PASS`、`EXTEND_DATA_HOOKS=PASS` | 一覧の項目への拡張データの付与など(L5)。1 つでも `FAIL` なら、拡張データ全体を `FAIL` と表示する(他の割り込みは有効のまま) |

- SE 版と違い、`skse` の注入は SWF の読み込み時(SKSE と同じタイミング)なので、`RefreshPlatform` の呼び直しや、メニューの `ProcessMessage` への割り込みは要らない。
- 診断行(`DIAG_*`)は SE 版と同じく、`<Documents>\My Games\Skyrim\Skyshim\diag.txt` を置いたときだけ出す。

### 9.2 LE 用のスクリプト(.pex)

SE 版と同じ `scripts\` の宣言(自作)を、LE の Papyrus コンパイラでコンパイルする(SKSE の .pex は使わない)。

```
powershell -ExecutionPolicy Bypass -File .\scripts\build_pex.ps1 `
  -Compiler "E:\work\work_skyrim\skyrimLE\Papyrus Compiler\PapyrusCompiler.exe" `
  -VanillaSource "E:\work\work_skyrim\skyrimLE\Data\Scripts\Source" `
  -Out ".\build-le\Scripts"
```

- できた `build-le\Scripts\*.pex`(32 個。2026-10-12 の LE の MOD 対応から。10.27)を、MO2「Skyrim LE」の MOD(例: `Skyshim LE Scripts`)の `Scripts\` に置き、SkyUI 5.1(LE 版)より下(優先)にして有効化する。
- `-SkyUISource` に SkyUI LE 版の `.psc` のフォルダを渡すと、SkyUI のスクリプトが足りない関数なしでコンパイルできるかも確かめられる。

### 9.3 LE 版の未確認・未実装(2026-10-03)

- 画面上の確認: MO2「Skyrim LE」に、SkyUI(LE 版)と `Skyshim LE Scripts` を入れた構成で、ユーザーが起動と動作を確認した(2026-10-03)。
- ゲームを終了すると、`skyshim.log` に `EXCEPTION code=C0000005 addr=0055E05F` が記録され、終了コードが `0xC0000005` になる。ゲーム本体の終了処理(`TESIdleForm` のデストラクター)の中で起き、遊んでいる間の動作には影響しない。Skyshim なしでも起きるかは未確認(`docs\PROBLEMS.md` の問題 38)。
- `skse.ExtendForm`、`RequestActorValues`、クリップボード、`GetPlayerSex` は、呼ばれたことを記録するだけ(現行の SkyUI は使わない)。
- `EquipItemById` は SE 版と同じ簡略版(SKSE の二刀流の場合分けは省いている)。

## 10. SKSE プラグイン(`Data\SKSE\Plugins` の DLL)の読み込み(SE/AE/LE)

Skyshim は、SKSE と同じ手順で SKSE プラグインを読み込む。SE(1.5.97)と AE(1.7.104)は `src\plugins\`、LE(1.9.32)は `le\plugins\`。10.1〜10.3 は SE/AE、LE の違いは 10.4。

目標は、次のプラグインが動くこと。

- SE: Address Library、SSE Engine Fixes、Bug Fixes SSE、powerofthree's Tweaks、Scrambled Bugs、SSE Display Tweaks、Animation Queue Fix、Actor Limit Fix、Crash Logger
- LE: SKSE Plugin Preloader、Crash Fixes v12、Bug Fixes、Load Game CTD Fix、Animation Limit Crash Fix LE、Hyperion Suite V5

SE の 9 個のうち 7 個(SSE Engine Fixes、powerofthree's Tweaks、Bug Fixes SSE、Actor Limit Fix、Scrambled Bugs、Crash Logger、SSE Display Tweaks)は、1.5.97 で、読み込みと、ゲームの中でのセーブとロードまでを確認した(2026-10-04 の自動の確認(10.8)と、2026-10-05 のユーザーの MO2 からの起動)。Animation Queue Fix は、DLL が無く未確認(10.5)。Address Library はデータだけ。LE の 6 個は、DLL が無く未確認(ゲームのフォルダに、プリローダーの `d3dx9_42.dll` があるだけ)。確認の経過:

- SE(1.5.97): 手元にあった別のプラグイン 4 個(`BackportedESLSupport.dll`、`hide_remote_desktop.dll`、`PapyrusUtil.dll`、`po3_ConsolePlusPlus.dll`)を、メインメニューまで読み込めた。
- SE(1.5.97): 目標のうち powerofthree's Tweaks 1.15.1 を、ソースからビルドして読み込めた(10.5)。プラグインのログに、修正の設置、Papyrus の関数の登録、データの読み込み後の処理が出て、メインメニューまで起動し、正常に終了した。ゲームの中での動作は未確認。
- SE(1.5.97): 目標のうち SSE Engine Fixes 7.0.20 を、配布物の DLL(1.5.97 用)で読み込めた(10.7)。Skyshim のプリロードで `Initialize` が呼ばれ、`EngineFixes.log` に、メモリの割り当て処理の差し替えと約 50 個の修正の設置が出て、メインメニューまで起動し、正常に終了した。ゲームの中での動作は未確認。
- LE(1.9.32): 確認用に作ったプラグイン(`tests\le_plugin`)で、読み込み、メッセージ、Papyrus、Scaleform、タスクが動いた(10.4)。

### 10.1 使い方

- MO2 に MOD を入れて有効化する(`Data\SKSE\Plugins\*.dll` として見える状態にする)。Skyshim の側の設定は要らない。
- 読み込みの時点は、SKSE と同じ `WinMain` の前(Skyshim の割り込みの設置の直後)。ファイル名の順に読み込む。
- 1.5.97 では `SKSEPlugin_Query` と `SKSEPlugin_Load` を呼ぶ。1.7.104 では `SKSEPlugin_Version`(データ)を確かめて `SKSEPlugin_Load` を呼ぶ。
- プラグイン自身のログは、SKSE のときと同じ `<Documents>\My Games\Skyrim Special Edition\SKSE\` に出る(フォルダは Skyshim が作る)。

切り分け用の切り替え:

| 方法 | 効果 |
|---|---|
| ログのフォルダ(`...\Skyshim\`)に `noplugins.txt` を置く、または環境変数 `SKYSHIM_NO_PLUGINS` | プラグインを読み込まない(`skyshim.log` に `PLUGINS=off`) |
| 環境変数 `SKYSHIM_PLUGIN_DIR=<フォルダ>` | そのフォルダの DLL も読み込む(MO2 を使わずに試すとき用) |

### 10.2 `skyshim.log` の行

| 行 | 意味 |
|---|---|
| `PLUGIN_PRELOAD_HOOK=PASS (_initterm_e hooked)` | プリロードのための割り込みを設置した(10.7) |
| `PLUGIN_PRELOAD file=<DLL> status=Initialize called` | 目印のあるプラグインを先に読み込み、`Initialize` を呼んだ。`PLUGIN_PRELOAD=skipped ...` は、ゲームのフォルダの `d3dx9_42.dll` に任せた |
| `PLUGIN_DIR=<フォルダ> dlls=<数>` | 探したフォルダと、見つけた DLL の数 |
| `PLUGIN file=<DLL> name=<名前> version=... handle=<番号> status=loaded` | 読み込みに成功 |
| `PLUGIN file=<DLL> ... status=<理由>` | 読み込まなかった。`not an SKSE plugin`(公開関数が無い)、`reported as incompatible during query/load`(プラグインが偽を返した)、`disabled: exception in ...`(例外)、`FAILED (LoadLibrary error <番号>)`(126 は、依存する DLL が無い) |
| `PLUGINS_LOADED=<成功> of <全体>` | 読み込みの合計。プラグインに知らせた SKSE とゲームの版も出る |
| `PLUGIN_INPUT_LOADED_HOOK=PASS site=... (function +0x...)` など | メッセージを送るための割り込みを設置した(10.6)。`FAIL` は、呼び出し元の関数の中に、目当ての呼び出しが見つからなかった |
| `PLUGIN_MESSAGE <種類> listeners=<数>` | SKSE のメッセージを送った |
| `PLUGIN_TRAMPOLINE branch pool=<アドレス> size=...` | プラグイン用の中継メモリを確保した(アドレスが 0 なら失敗。問題 39) |
| `PLUGIN_PAPYRUS callbacks=<数>` | プラグインの Papyrus 関数を登録させた |
| `PLUGIN_API_NOT_IMPLEMENTED <機能> (plugin handle=...)` | 未実装の機能を、そのプラグインが使った(機能とプラグインの組ごとに 1 回) |

### 10.3 プラグインに渡す機能の状態

| 機能 | 状態 |
|---|---|
| `SKSEInterface`(版、`QueryInterface`、`GetPluginHandle`、`GetReleaseIndex`、`GetPluginInfo`) | 実装。SKSE の版は、1.5.97 で 2.0.20、1.7.104 で 2.2.6 と知らせる |
| メッセージ(`RegisterListener`、`Dispatch`) | 実装。SKSE から送るメッセージの種類と場所は 10.6 |
| タスク(`AddTask`、`AddUITask`) | 実装(メインスレッドの毎フレームの処理で実行する) |
| トランポリン(`AllocateFromBranchPool`、`AllocateFromLocalPool`) | 実装(実行ファイルの手前に 256 KB、`skyshim.dll` の手前に 64 KB) |
| Papyrus(`Register`) | 実装(Skyshim の関数の登録の直後に呼ぶ) |
| Scaleform(`Register`) | 実装(`skse.plugins.<名前>`)。`RegisterForInventory` は、登録を受けるだけで呼ばない |
| イベントの送り元(`GetEventDispatcher`) | MOD イベントだけ送る。カメラ、照準の対象、アクターの動作、NiNode の更新は、受け口の登録を受けるだけ |
| セーブへの保存(Serialization) | 実装(10.8)。SKSE64 と同じ形式の `.skse` を読み書きする。フォームが消えたときの通知(`SetFormDeleteCallback`)は、登録を受けるだけで送らない |
| Object(SKSE 内部のオブジェクト) | 未実装(0 で埋めた領域を返す。使うと落ちる) |
| プリロード(目印 `<名前>_preload.txt` と、公開関数 `Initialize`) | 実装(10.7)。SKSE には無く、SSE Engine Fixes の Part 2(`d3dx9_42.dll`)が行っている処理 |
| `SKSEPlugin_Preload` | 呼ばない(公開しているプラグインがあれば、ログに出す) |

SKSE との違い:

- メッセージは、すべて SKSE64 と同じ場所で送る(10.6)。割り込みの設置に失敗したときだけ、`InputLoaded` と `DataLoaded` を、メインメニューが開いた時点でメインスレッドから送り、`PostLoadGame` をゲームのイベント(`TESLoadGameEvent`)で代用する。
- co-save を書く時点が少し違う。SKSE64 は、ゲームのセーブの途中(Papyrus の保存のとき)に書く。Skyshim は、ゲームのセーブの処理が戻った直後に書く。読み込みも同じで、SKSE64 はロードの途中、Skyshim はロードの処理が成功して戻った直後(`PostLoadGame` の前)。プラグインから見た順番(`PreLoadGame` → 初期化 → 読み込み → `PostLoadGame`)は同じ。
- 1.7.104 でも、同じ割り込みと co-save が動くことを、確認用のプラグインで確かめた(10.8)。目標のプラグインは、1.7.104 では試していない。

### 10.4 LE 版(1.9.32)

LE 版は、SKSE 1.7.3 の `PluginAPI.h` と同じ配置で、SKSE 1.7.3 と同じ場所に割り込んでメッセージを送る。使い方と切り替え(`noplugins.txt`、`SKYSHIM_NO_PLUGINS`、`SKYSHIM_PLUGIN_DIR`)は SE と同じ。フォルダは `<Documents>\My Games\Skyrim\Skyshim\`(Skyshim のログと `noplugins.txt`)と、`<Documents>\My Games\Skyrim\SKSE\`(プラグインのログ)。

SE/AE との違い:

- `SKSEPlugin_Query` と `SKSEPlugin_Load` を呼ぶ。プラグインには、SKSE 1.7.3(`0x01070030`、リリース番号 48)、ゲーム 1.9.32.0(`0x09200000`)と知らせる。
- 渡す機能は、SKSE 1.7.3 と同じ 5 種類(Scaleform、Papyrus、Serialization、Task、Messaging)。トランポリンと Object は、SKSE 1.7.3 に無い。実装の状態は 10.3 の表と同じ(Serialization は 2026-10-07 に実装。10.17。`RegisterForInventory` は呼ばない、イベントの送り元は MOD イベントだけ)。
- メッセージは、SKSE と同じ時点で、すべて送る。`Data\SKSE\Plugins` に DLL が 1 つでもあると、プラグインを読み込む前に、次の割り込みを設置する(プラグインが同じ場所に割り込んでも、つながるようにするため)。

| `skyshim.log` の行 | 割り込み先(SKSE 1.7.3 の参照元) | 送るメッセージ |
|---|---|---|
| `PLUGIN_DATA_LOADED_HOOK=PASS` | 0x00699100 + 0x280 の `call DataHandler::LoadScripts`(0x0043D100)(`Hooks_Data.cpp`) | 後に `DataLoaded`(データの読み込み用のスレッド) |
| `PLUGIN_SAVE_GAME_HOOK=PASS` | 0x006814D0 + 0x1E2 の call(0x00679200)(`Hooks_SaveLoad.cpp`) | 前に `SaveGame`(データはセーブの名前) |
| `PLUGIN_LOAD_GAME_HOOK=PASS` | 0x006821C0 + 0xB5 の call(0x0067B720) | 前に `PreLoadGame`、後に `PostLoadGame`(データは成否) |
| `PLUGIN_NEW_GAME_HOOK=PASS` | 0x00876710 + 0x57 の call(0x00575A20) | 後に `NewGame`(データはクエスト) |
| `PLUGIN_DELETE_GAME_HOOK=PASS`、`PLUGIN_DELETE_GAME_HOOK2=PASS` | 0x00677600 + 0x10 と 0x00677890 + 0x73 の call(0x00680350) | 前に `DeleteGame` |
| `EVENT_HOOK=PASS`(既存) | 0x0069C82F(`PlayerControls` の構築)(`Hooks_Event.cpp`) | 後に `InputLoaded` |

- プリロード(SKSE Plugin Preloader と同じ働き)は、2026-10-06 から Skyshim LE が自分で行う(10.14)。ゲームのフォルダにプリローダーの `d3dx9_42.dll` が置いてあれば、そちらに任せる。どちらの場合も、Skyshim は、そのあとで同じ DLL に `SKSEPlugin_Query` と `SKSEPlugin_Load` を呼ぶ。

確認用のプラグイン(`tests\le_plugin\test_plugin.cpp` → `build-le\test_plugins\skyshim_le_test_plugin.dll`):

```
set SKYSHIM_PLUGIN_DIR=E:\work\work_skyrim\独自SKSE\skyshim\build-le\test_plugins
cd /d E:\work\work_skyrim\skyrimLE
E:\work\work_skyrim\独自SKSE\skyshim\build-le\skyshim_loader_le.exe
```

メインメニューまで起動すると、`<Documents>\My Games\Skyrim\SKSE\skyshim_test_plugin.log` に、次の行が出る(2026-10-03 に確認)。

| 行 | 意味 |
|---|---|
| `QUERY skse=01070030 runtime=09200000 editor=0 release=48` | `SKSEPlugin_Query` が呼ばれた |
| `LOAD handle=1 scaleform=2 papyrus=1 serialization=4 task=2 messaging=2` | 5 種類の機能を取得できた(数字は機能の版) |
| `MESSAGE type=0`、`type=1`、`type=6`、`type=8` | `PostLoad`、`PostPostLoad`、`InputLoaded`、`DataLoaded` が届いた |
| `PAPYRUS registry=...` | Papyrus の関数の登録の機会が来た |
| `SCALEFORM view=... root=...` | SWF ごとに `skse.plugins.skyshim_test_plugin` を作る機会が来た |
| `TASK Run thread=...`、`TASK Dispose` | `AddTask` で頼んだ処理が、メインスレッドで実行された |

セーブ、ロード、ニューゲーム、セーブの削除のメッセージは、割り込みの設置(`PASS`)までを確認した。ゲームの中での確認は、まだしていない。

### 10.5 目標のプラグインが SKSE に求めるもの(SE/AE。ソースで確認、2026-10-03)

ソースは `E:\work\work_skyrim\src`(ユーザーが置いたもの。Skyshim のリポジトリには含めない)。

| プラグイン | ソース | 公開している関数 | 使う SKSE の機能 | Skyshim で足りないもの |
|---|---|---|---|---|
| SSE Engine Fixes 7.0.20 | `EngineFixesSkyrim64` | `Initialize`、`SKSEPlugin_Query`(1.5.97 用のビルド)または `SKSEPlugin_Version`(AE 用)、`SKSEPlugin_Load` | メッセージ(`DataLoaded`、`PostLoadGame`)、タスク | なし。`Initialize` が先に呼ばれていること(プリロード)が必須で、呼ばれていないと、プラグイン自身がメッセージを出してゲームを終了するが、Skyshim が `EngineFixes_preload.txt` の目印を見て呼ぶ(10.7)。別配布の Part 2(`d3dx9_42.dll`)は要らない。配布物(7.0.20 の 1.5.97 用の DLL)で、1.5.97 の起動を確認した |
| powerofthree's Tweaks 1.15.1 | `skse\po3-Tweaks` | `SKSEPlugin_Query`(1.5.97 用)または `SKSEPlugin_Version`(AE 用)、`SKSEPlugin_Load` | トランポリン(450 バイト)、Papyrus、メッセージ(`PostLoad`、`PostPostLoad`、`DataLoaded`) | なし(1.5.97 で読み込みを確認) |
| Bug Fixes SSE 10、Actor Limit Fix、Scrambled Bugs 22(AE 用) | `SKSE64Plugins` の `main`(2024-09-22) | `SKSEPlugin_Version`(AE 用の構成だけ)と `SKSEPlugin_Load`。`SKSEPlugin_Query` は無い | トランポリン(SKSE の領域から確保)、メッセージ(`PostLoad`)。Scrambled Bugs は、セーブへの保存も使う | `main` は、この 3 個については AE 用(下の注)。セーブへの保存は未実装 |
| Bug Fixes SSE 6、Actor Limit Fix 5、Scrambled Bugs 17(1.5.97 用) | `SKSE64Plugins` のコミット `1183d0b`(2022-03-10) | `SKSEPlugin_Query`(ゲーム 1.5.39 以上を確認)と `SKSEPlugin_Load` | メッセージ、タスク、セーブへの保存(Scrambled Bugs)。トランポリンの機能は使わない | なし。ビルドして、1.5.97 で読み込みと、ゲームの中でのセーブとロードを確認した(10.8) |
| SSE Display Tweaks | `SSEDisplayTweaks` | `SKSEPlugin_Query`、`SKSEPlugin_Version`、`SKSEPlugin_Load`(1 つの DLL で 1.5.x と 1.6.x) | メッセージ(`InputLoaded`、`PostPostLoad`、`DataLoaded`、`NewGame`、`PreLoadGame`、`PostLoadGame`)、トランポリン | なし。ユーザーが MO2 に入れた配布物(0.5.25)で、1.5.97 の MO2 からの起動、メインメニュー、セーブのロードまで確認した(2026-10-05。ログに 8 個の機能の初期化、トランポリンは Skyshim の領域から確保)。ソースからのビルドは、要る `sse-build-resources` が GitHub で「Repository not found」のため、できない |
| Crash Logger SSE 1.25.0 | `CrashLoggerSSE` | `SKSEPlugin_Query`、`SKSEPlugin_Version`、`SKSEPlugin_Load`(CommonLibSSE-NG) | Papyrus、メッセージ(全種類) | なし。ビルドして、1.5.97 で読み込みを確認した(`CrashLogger.log` に `installed crash handlers`) |
| Animation Queue Fix | `src\SE\AnimationQueueFix`(GPL-3.0。写さず、同じ働きを `src\animqueuefix` に自作。10.18) | 内蔵: 確認(自動の確認) | 内蔵: 確認(自動の確認) | 未確認 |
| Address Library | (データだけ) | — | — | `mod_se\mods\0000(system)Address Library All in One` に、1.5.x、1.6.x、1.7.104 用がある |

注(`SKSE64Plugins` の版。2026-10-04 に履歴で確認):

- リポジトリには `main` ブランチしか無く、タグも無い。1.5.97 用と AE 用は、ブランチではなく、履歴の中の時期で分かれている。
- Bug Fixes SSE、Actor Limit Fix、Scrambled Bugs の 3 個は、コミット `b559a6c`(2022-03-27、「SKSE64Plugins Anniversary Edition」)で、`SKSEPlugin_Query` をやめて `SKSEPlugin_Version` に切り替えた。それ以降の `main` には、この 3 個の 1.5.97 用の入口が無い(同じリポジトリのほかのプラグインは、1.5.97 用の構成で `SKSEPlugin_Query` を持つ)。
- 1.5.97 用の最後のソースは、その 1 つ前のコミット `1183d0b`(2022-03-10)。調べ方: `git log -S"SKSEPlugin_Query" -- <ファイル>` と、各コミットに対する `git grep -c SKSEPlugin_Query <コミット> -- <フォルダ>`。
- 取り出すときは、ユーザーのリポジトリを切り替えずに、`git archive 1183d0b` で別のフォルダへ出す。

確認用にソースからビルドした手順(powerofthree's Tweaks。作業用のフォルダに出力し、ソースのフォルダは変えない):

```
call "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat" -vcvars_ver=14.44
set VCPKG_ROOT=E:\work\work_skyrim\src\SE\skse\vcpkg
cmake -S E:/work/work_skyrim/src/SE/skse/po3-Tweaks -B <作業用のフォルダ> -G Ninja -DCMAKE_BUILD_TYPE=Release ^
  -DCMAKE_TOOLCHAIN_FILE=E:/work/work_skyrim/src/SE/skse/vcpkg/scripts/buildsystems/vcpkg.cmake -DVCPKG_TARGET_TRIPLET=x64-windows-static ^
  -DVCPKG_OVERLAY_PORTS=E:/work/work_skyrim/src/SE/skse/po3-Tweaks/cmake/ports/ -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded ^
  "-DCMAKE_CXX_FLAGS=/EHsc /MP /W4 /external:W0 /DUNICODE /D_UNICODE" "-DCMAKE_CXX_FLAGS_RELEASE=/O2 /DNDEBUG" -DCOPY_BUILD=OFF -DBUILD_SKYRIMAE=OFF
cmake --build <作業用のフォルダ>
```

- `/DUNICODE /D_UNICODE` が無いと、`GetModuleHandle(L"...")` がコンパイルできない(Visual Studio のプロジェクトでは既定で付くが、Ninja では付かない)。
- `-vcvars_ver=14.44` が無いと、リンクで `__std_find_first_of_trivial_pos_1` が未解決になる(vcpkg が作る `spdlog.lib` が 14.44 の標準ライブラリを使うため。問題 16 と同じ)。
- できた `po3_Tweaks.dll` を別のフォルダに置き、`SKYSHIM_PLUGIN_DIR` で指定して起動する。プラグインは、初回に `Data\SKSE\Plugins\po3_Tweaks.ini` を作る。

### 10.6 メッセージを送る場所(SE/AE)

SKSE64 は、ゲームの関数の中の call 命令を書き換えて、その前後でメッセージを送る。Skyshim も同じ場所に割り込む(`src\plugins\plugin_host.cpp` の `InstallMessageHooks`)。
場所は「呼び出し元の関数の ID」と「呼び出し先の関数の ID」の組で持ち、起動時に、呼び出し元の先頭から 0x1000 バイトの中で、呼び出し先への最初の call を探す(関数の中の位置を、版ごとに書かなくて済む)。
`Data\SKSE\Plugins` に DLL が 1 つでもあると、プラグインを読み込む前に設置する。

| メッセージ | 呼び出し元(SE の ID / AE の ID) | 呼び出し先(SE / AE) | 関数の中の位置(1.5.97 / 1.6.1170 と 1.7.104) | 対応 |
|---|---|---|---|---|
| `InputLoaded`(後) | 35546 / 36545 | `PlayerControls` の構築 41257 / 42336 | +0xD4B / +0xD7A | SE、AE |
| `DataLoaded`(後) | 35554 / 36553 | `TESDataHandler` のスクリプトの読み込み 13657 / 13766 | +0x3E8 / +0x3F7 | SE、AE |
| `NewGame`(後) | 51246 / 52118 | `TESQuest` のニューゲームの処理 24481 / 25003 | +0x59 / +0x59 | SE、AE |
| `SaveGame`(前)、co-save の書き込み(後) | 34818 と 34823 / 35727 | セーブの本体 34676 / 35599 | +0x18B と +0x138 / +0x2B3 | SE、AE |
| `PreLoadGame`(前)、co-save の読み込みと `PostLoadGame`(後) | 34872 / 442580 | ロードの本体 34677 / 35600 | +0x26C / +0x34F | SE、AE |
| `DeleteGame`(前)、co-save の削除(後) | 34613 と 34615 / 35533 と 35535 | セーブの削除 34817 / 35726 | +0x77 と +0x17 / +0x77 と +0x17 | SE、AE |

セーブの本体とロードの本体には、セーブの設定を持つ構造体が渡される。セーブの名前は、その `+0xBB0` のポインタの先にある(SKSE64 2.2.6 が 1.6.1170 で使っている位置。1.5.97 と 1.7.104 でも、呼び出しの前後で同じ構造体の `+0xBC4` と `+0xBC8` を同じ形で使っている)。1.5.97 では、セーブで `SkyshimSelfTest`、ロードで `SkyshimSelfTest.ess` が読めることを確認した。
ロードの本体の引数は、1.5.97 と 1.6.1170 では 5 個、1.7.104 では 6 個(呼び出しの前の命令で確認)。割り込みの関数は、6 個ぶんをそのまま渡す。

調べ方:

- AE の ID: SKSE64 2.2.6 のソース(`E:\work\work_skyrim\src\SE\skse\skse64`。1.6.1170 用)の `Hooks_Event.cpp`、`Hooks_Data.cpp`、`Hooks_SaveLoad.cpp`、`GameData.h`、`GameForms.h` にあるアドレスを、`versionlib-1-6-1170-0.bin` で ID に直した(`tools\addrlib_lookup.ps1` は、形式 2 もそのまま読める)。
- 1.7.104: 上の ID が `versionlib-1-7-104-0.bin` にすべてあること、呼び出し元の中の call の位置が 1.6.1170 と同じであることを、逆アセンブルで確かめた。起動しても、7 か所すべてが `PASS`(+0xD7A、+0x3F7、+0x59、+0x2B3、+0x34F、+0x77、+0x17)になる(2026-10-04)。
- SE の ID: CommonLib で SE と AE の ID が対になっている関数(`PlayerControls` の構築、スクリプトの読み込み、ニューゲームの処理、セーブ)を手がかりに、1.5.97 の逆アセンブルから、その関数を呼ぶ call を探して、呼び出し元の ID を求めた。1.5.97 では、`PLUGIN_INPUT_LOADED_HOOK`、`PLUGIN_DATA_LOADED_HOOK`、`PLUGIN_NEW_GAME_HOOK` が `PASS` になり、`InputLoaded` → `DataLoaded` の順で、メインメニューの前に届くことを確認した。
- 1.5.97 のセーブ、ロード、セーブの削除: 1.7.104 のセーブの関数(35727)と 1.5.97 のセーブの関数(34818)の中の call の並びを比べると、同じ順で対応する(1.7.104 の 0x622390 → 0x61E9E0 → 0x618260 が、1.5.97 の 0x5869E0 → 0x583800 → 0x57CCC0)。これで、セーブの本体が 34676 と分かる。その次の関数 34677 がロードの本体で、呼ぶのは 34872 の 1 か所だけ。セーブの削除は、1.7.104 の 35533・35535 と同じ形の関数 34613・34615 が、セーブの関数の直前の関数 34817 を呼ぶ。1.5.97 には、セーブの本体を呼ぶ場所がもう 1 つある(34823)。
- 1.5.97 で、8 か所すべてが `PASS` になり、ゲームの中でのセーブとロードで、メッセージと co-save が動くことを確認した(10.8)。

### 10.7 プリロード(SE/AE。`<名前>_preload.txt` と `Initialize`)

SSE Engine Fixes は、ゲームが最初のメモリの割り当てをする前に、割り当て処理を差し替える必要がある。そのため、SKSE が読み込むより前(プリロード)に、
公開関数 `Initialize` を呼んでもらう作りになっている。SKSE にはこの仕組みが無く、ふつうは、別配布の Part 2(ゲームのフォルダに置く `d3dx9_42.dll`)が行う。
MOD 本体(Part 1)の書庫に入っているのは、`EngineFixes.dll`、`EngineFixes.toml`、`EngineFixes_SNCT.ini` と、目印の `EngineFixes_preload.txt`(空のファイル)だけで、`d3dx9_42.dll` は入っていない。

Skyshim は、この役目を自分で行う(`src\runtime.cpp` の `PreloadPlugins`)。`d3dx9_42.dll` は要らない。

- 時点: 実行ファイルの起動処理が呼ぶ `_initterm_e`(C ランタイムの初期化。静的な初期化の直前)に割り込み、最初の 1 回で行う。
  実行ファイルの展開は済んでいて、ゲームのコードはまだ動いていない。Skyshim のほかの初期化(割り込みの設置、プラグインの読み込み)は、このあとの `WinMain` の直前。
- 対象: `Data\SKSE\Plugins`(と `SKYSHIM_PLUGIN_DIR`)の中の、目印 `<名前>_preload.txt` に対応する `<名前>.dll`。`LoadLibrary` して、公開関数 `Initialize` があれば呼ぶ。
- ゲームのフォルダに `d3dx9_42.dll` が読み込まれているときは、そちらがプリロードするので、Skyshim は何もしない(`Initialize` を 2 回呼ばないため)。ログは `PLUGIN_PRELOAD=skipped ...`。
- `noplugins.txt` / `SKYSHIM_NO_PLUGINS` で、プリロードも止まる。
- そのあと、`WinMain` の直前に、同じ DLL へ `SKSEPlugin_Query` と `SKSEPlugin_Load` を呼ぶ(10.1)。

確認(2026-10-04、1.5.97、ゲームのフォルダからの直接の起動、`SKYSHIM_PLUGIN_DIR` で指定):

- 確認用のプラグイン(`tests\se_plugin\test_plugin.cpp` → `build-se\test_plugins\skyshim_test_plugin.dll` と目印)。
  `<Documents>\My Games\Skyrim Special Edition\SKSE\skyshim_test_plugin.log` に、`INITIALIZE` → `QUERY ... preloaded=1` → `LOAD ... preloaded=1 scaleform=2 papyrus=1 serialization=4 task=2 messaging=2 object=1 trampoline=1`
  → `MESSAGE type=0`、`1`、`6`、`8` → `TASK Run`、`TASK Dispose` が出る。`TASK` は、メインメニューが動き始めてから出る(メインスレッドの毎フレームの処理が、そこから動くため)。
- SSE Engine Fixes 7.0.20(配布物の `SE\SKSE\Plugins\EngineFixes.dll` と、`Required` の 3 ファイルを、別のフォルダに置いた)。
  `skyshim.log` に `PLUGIN_PRELOAD file=EngineFixes.dll status=Initialize called`、`PLUGIN file=EngineFixes.dll name=EngineFixes version=00000007 handle=1 status=loaded`。
  `EngineFixes.log` に `EngineFixes v7.0.20 PreLoad`、`set allocator to TBB`、`installed global memory manager patch` など約 50 行、`EngineFixes SKSE Load`、
  データの読み込み後の 3 個の修正、`time to main menu 7165`。メインメニューで 12 秒おいてウィンドウを閉じ、終了コード 0。
  (`unable to load SNCT volume ini` は、試験で `EngineFixes_SNCT.ini` をゲームの `Data\SKSE\Plugins` に置かなかったため。)
- 1.7.104 でも、確認用のプラグインの `Initialize` が先に呼ばれることを確認した(`PLUGIN_PRELOAD file=skyshim_test_plugin.dll status=Initialize called`。1.7.104 では `SKSEPlugin_Query` を呼ばず、`SKSEPlugin_Version` を確かめて `SKSEPlugin_Load` を呼ぶ)。

### 10.8 セーブへの保存(co-save)と、自動の確認(SE/AE)

**co-save**(`src\plugins\serialization.cpp`)

- セーブごとに、同じフォルダ(`<Documents>\My Games\Skyrim Special Edition\` + INI の `sLocalSavePath`)に、同じ名前で拡張子が `.skse` のファイルを作る。形式は SKSE64 と同じ(先頭が `SKSE`、形式の版 1。SKSE64 が作った `.skse` を読め、Skyshim が作った `.skse` を SKSE64 が読める)。
- 保存の関数を登録したプラグインが 1 つも無いときは、`.skse` を作らない(SkyUI だけの環境では、ファイルは増えない)。
- SKSE 本体の領域(識別番号 0)には、有効なプラグイン(esp/esm/esl)の一覧(`PLGN`)だけを書く。ロード順が変わったときに、プラグインが保存したフォーム ID を今の番号に直す(`ResolveFormId`、`ResolveHandle`)ために使う。古い形式の一覧(`MODS`、`LMOD`、`LIMD`)も読める。SKSE64 が書く、イベントの登録などのほかのデータは、読み飛ばす。
- ニューゲームとロードの前に、各プラグインの初期化の関数を呼ぶ。セーブ(`.ess`)を消すと、同じ名前の `.skse` も消す。

`skyshim.log` の行:

| 行 | 意味 |
|---|---|
| `PLUGIN_SAVE name=<名前>` / `PLUGIN_LOAD name=<名前>` | セーブ・ロードの処理に入った。名前が読めなかったときは `(unknown)`(そのときは co-save を読み書きしない) |
| `PLUGIN_COSAVE_SAVE=PASS <名前>.skse (sections=<数>)` | `.skse` を書いた。数は、データを書いたプラグインの数 + 1(SKSE 本体の領域) |
| `PLUGIN_COSAVE_LOAD=PASS <名前>.skse (sections=<数>)` | `.skse` を読んだ。`=none` は、そのセーブに `.skse` が無い |
| `PLUGIN_COSAVE_DELETE <名前>.skse` | セーブと一緒に `.skse` を消した |

**自動の確認**(`src\engine.cpp` の `SelfTest`)

環境変数 `SKYSHIM_SELFTEST` を設定して起動すると、人が操作しなくても、ゲームの中のセーブとロードを通す。普段は動かない。

1. メインメニューが開いて 15 秒後に、コンソールの命令 `coc Riverwood` でゲームを始める。
2. 45 秒後に、`SkyshimSelfTest` という名前でセーブする。
3. 15 秒後に、そのセーブをロードする。
4. 40 秒後に、`skyshim.log` に `SELFTEST done` を出す。

```
set SKYSHIM_SELFTEST=1
set SKYSHIM_PLUGIN_DIR=<プラグインを置いたフォルダ>
build-se\skyshim_loader.exe "E:\work\work_skyrim\skyrimSE"
```

確認のあと、`Saves` の `SkyshimSelfTest.ess` と `SkyshimSelfTest.skse` を消す(ほかのセーブには触れない)。プラグインがゲームの `Data\SKSE\Plugins` に作った設定ファイル(`po3_Tweaks.ini`、`CrashLogger.ini` など)も、試験のあとで消す。

確認した結果(2026-10-04、1.5.97、ゲームのフォルダからの直接の起動):

- 確認用のプラグインだけ: メッセージ `SaveGame`(名前 `SkyshimSelfTest`)→ 保存の関数 → `.skse`(184 バイト、領域 2 つ)。ロードで `PreLoadGame`(名前 `SkyshimSelfTest.ess`)→ 初期化の関数 → 読み込みの関数(書いた文字列と数が読め、`ResolveFormId(00000007)` が成功)→ `PostLoadGame`。
- 目標のプラグイン 6 個(SSE Engine Fixes 7.0.20、powerofthree's Tweaks 1.15.1、Bug Fixes SSE 6、Actor Limit Fix 5、Scrambled Bugs 17、Crash Logger SSE 1.25.0)を同時に: `PLUGINS_LOADED=6 of 6`。ゲームの開始、セーブ、ロードまで進み、`EXCEPTION` なし、終了コード 0。`ScrambledBugs.log` に `Saving... Saved.` と `Loading... Loaded.`(co-save の関数が呼ばれた)。各プラグインのログに、エラーは 1 行だけ(`EngineFixes.log` の `unable to load SNCT volume ini`。試験で `EngineFixes_SNCT.ini` をゲームのフォルダに置かなかったため)。
- 1.7.104(Steam 版、`build-ae\skyshim_loader.exe "H:\game\steam\steamapps\common\Skyrim Special Edition"`、確認用のプラグインだけ): プリロード、割り込み 7 か所、メッセージ、セーブ(名前 `SkyshimSelfTest`、`.skse` は領域 2 つ)、ロード(名前 `SkyshimSelfTest.ess`、書いた文字列と数が読め、`ResolveFormId` が成功)まで、1.5.97 と同じ結果。終了コード 0。
  - Steam が動いていないと、ゲームは 2 秒ほどで終了し(終了コード 0x35)、Steam を起動する。Steam が起動してから、もう一度実行する。
  - 1 回目は、`coc` のあともセーブとロードが行われなかった(`PLUGIN_SAVE` が出ない)。原因は確かめていない(Steam の起動直後だった)。2 回目は成功した。`SELFTEST state mainMenu=0 player=1 cell=...` の行で、ゲームが始まっていたかを見分ける。
- ユーザーの MO2(「Skyrim Special Edition」、1.5.97、`skyrimSECK`)からの起動(2026-10-05): SkyUI 5.2 SE、Address Library、SSE Engine Fixes 7.0.20、Crash Logger 1.25.0、SSE Display Tweaks 0.5.25、Bug Fixes SSE 6(どれも配布物)。`PLUGINS_LOADED=4 of 5`(残りの 1 つは Crash Logger に付属の `msdia140.dll` で、プラグインではない)。割り込み 8 か所 `PASS`、各プラグインのログに初期化と修正の設置、SkyUI の注入、セーブのロード(`PreLoadGame` → `PostLoadGame`)まで進み、`EXCEPTION` なし。Crash Logger のクラッシュのログも無し。
- 確認していないこと: 長く遊んだときの動作、各修正が実際に効いているか、1.7.104 での目標のプラグイン。

確認用にソースからビルドした手順(作業用のフォルダに出力し、ソースのフォルダは変えない。バッチファイルに日本語のコメントを書くと、`cmd.exe` が行を取り違えて、次の行の命令が消えるので、英数字だけで書く):

- Bug Fixes SSE、Actor Limit Fix、Scrambled Bugs(1.5.97 用): `git archive 1183d0b` で取り出す。依存は、vcpkg のマニフェスト(`fmt` 8.1.1 と `nlohmann-json` 3.10.5 を `overrides` で指定、トリプレット `x64-windows-static-md`)で、別のフォルダに入れる。`vcvars64.bat -vcvars_ver=14.44` の環境で、
  `set _CL_=/WX- /DFMT_CONSTEVAL= /I<vcpkg の include>`、`set _LINK_=/WX:NO /LIBPATH:<vcpkg の lib> fmt.lib` を設定して、
  `msbuild <名前>.sln /p:Configuration=Release /p:Platform=x64 /p:PlatformToolset=v143 /p:PostBuildEventUseInBuild=false /p:VcpkgEnabled=false`。
  `/DFMT_CONSTEVAL=` が無いと、新しいコンパイラでは `error C7595`(書式文字列の検査)で止まる。設定(`<名前>.json`)は DLL と同じフォルダに置く。ログ(`<名前>.log`)も、そこにできる。
- Crash Logger SSE: `git submodule update --init --recursive` のあと、`set VCPKG_ROOT=E:\work\work_skyrim\src\SE\skse\vcpkg`、`cmake --preset Release-MSVC`、`cmake --build build\release-msvc`。ビルドのフォルダは、ソースのフォルダの中でないと設定でエラーになる(`build*/` は git の対象外)。

### 10.9 プラグインのソースを Skyshim に取り込めるか(2026-10-05 に調べた)

ユーザーの問い: SSE Engine Fixes、Crash Logger、SSE Display Tweaks、Bug Fixes SSE を Skyshim に統合できるか。ソースのライセンス、大きさ、依存を見た結果。
Skyshim 自身のリポジトリには、まだ LICENSE が無い(`third_party\CommonLibSSE-NG-MIT` だけが MIT)。

| プラグイン | ライセンス | 自前のソース | 依存 | ソースの取り込み |
|---|---|---|---|---|
| SSE Engine Fixes 7.0.20 | MIT(aers) | 76 ファイル、約 4,700 行 | powerof3 版の CommonLibSSE(`REX::TOML` など)、tbb(メモリ割り当ての差し替え)、safetyhook、xbyak、boost-regex、toml11、simpleini、spdlog | 法的には可能。技術的には、CommonLib の版の違い(Skyshim の CommonLibSSE-NG に `REX::TOML` は無い)と、tbb などの依存をすべて Skyshim に持ち込む必要がある。数日の作業で、得られるものは DLL を読み込む今の形と同じ |
| Crash Logger 1.25.0 | GPL-3.0 以降(`COPYING`) | 28 ファイル、約 9,900 行 | CommonLibSSE-NG、zydis / zycore、boost-stacktrace、infoware、DIA SDK(`msdia140.dll`)、directxtk、openvr | 取り込むと、Skyshim 全体を GPL で配ることになる。別の DLL として読み込む今の形なら、ライセンスは混ざらない |
| SSE Display Tweaks 0.5.25 | MIT(SlavicPotato) | 43 ファイル、約 8,200 行 | SKSE64 の SDK のヘッダー、`sse-build-resources`(`ext/ISKSE.h`、`IConfig`、`ILog`、`IAL`、`Patching`、`JITASM`、`ID3D11` など)、DirectXTK | 不可能。土台の `sse-build-resources` が GitHub で「Repository not found」で手に入らず、ソースの半分が無い。SKSE64 の SDK のヘッダーにも依存する |
| Bug Fixes SSE 6 | ライセンスの表示なし(KernalsEgg。元は meh321 の .NET Script Framework 版) | 本体 16 ファイル、636 行。ほかに KernalsEgg の `Shared`(ゲームの構造体の定義。約 67,000 行)に依存 | fmt、nlohmann-json | 許諾が無いので、コードを写せない。3 つの修正(魔法効果の条件、移動速度、話術の経験値)を、Skyshim で自前に作り直すなら可能だが、アドレスの特定からやり直す |

結論:

- 4 つとも、ソースを Skyshim の中に取り込む形の統合は、勧めない。Engine Fixes だけが法的・技術的に可能だが、作業に見合う利点が無い。
- 「1 つにまとめる」なら、別の DLL のまま一緒に配る(MIT の 2 つはそのまま配れる。GPL の Crash Logger はライセンス文と入手先を添える。Bug Fixes SSE は作者の許可が要る)か、Skyshim のビルドで一緒にビルドする(Engine Fixes と Crash Logger は可能。Display Tweaks は土台が無く不可能)。
- Skyshim は、これらが要る SKSE の機能(プリロードを含む)を持っているので、別の DLL のままで動く。
- その後のユーザーの方針(2026-10-05): Crash Logger は同梱せず、同等の記録を Skyshim 自身が書く(10.10)。Engine Fixes は、ソースを取り込んで内蔵した(10.11。上の表の「数日の作業」という見込みは外れで、合わない所は少なかった)。Display Tweaks は、別の DLL のまま一緒に配る(11)。

### 10.10 クラッシュの記録(SE/AE。`crash-<日時>.log`)

ユーザーの方針(2026-10-05): Crash Logger SSE(GPL)を同梱する代わりに、同等の記録を Skyshim 自身が書く。`src\crash\crash_log.cpp`(Win32 と dbghelp、DXGI だけ。CommonLib は使わない)と、`src\engine.cpp` のゲーム側の説明(`InstallCrashDescribers`: フォームの ID や名前、esp の一覧)。
Crash Logger のソースは、例外の捕まえ方(VEH の中で上のフィルターを戻す)を確かめるために `CrashHandler.cpp` の該当の数行だけを見た。コードは写していない(GPL)。書く項目は、一般的なクラッシュの記録の項目で決めた。

- 場所: `<ドキュメント>\My Games\Skyrim Special Edition\Skyshim\crash-YYYY-MM-DD-HH-MM-SS.log`(BOM 付き UTF-8)。`skyshim.log` には `CRASH_HANDLER=PASS`(登録)、`CRASH_FILTER code=...`(上のフィルターに届いた)、`CRASH_LOG=<パス>`(書いた)が出る。
- 中身: 日時、ゲームの版、スレッド / 例外の種類と場所(モジュール+オフセット。DLL と同じフォルダに `.pdb` があれば関数名と行)/ アクセス違反なら読み・書きとアドレス / 呼び出しの経路(`StackWalk64`)/ レジスタ(値の説明つき)/ スタック(RSP から 128 個、値の説明つき)/ 環境(OS、CPU、メモリ、GPU)/ Skyshim が読み込んだ SKSE プラグイン(`plugins::ForEachLoaded`)/ ゲームのプラグイン(esp/esm/esl、`[番号]` または `[FE:番号]`)/ 読み込まれている DLL(範囲、パス、版)。
- 値の説明(`Describe`): コードの中なら モジュール+オフセット(+関数名)。オブジェクトなら、仮想関数表の手前の RTTI(`RTTICompleteObjectLocator` → `TypeDescriptor`、`ClassHierarchyDescriptor`)からクラス名と基底クラスを読み(`UnDecorateSymbolName` で読める形に)、基底に `TESForm` があれば FormID・種類・名前・EditorID・元の esp(`TESObjectREFR` ならベースのフォームも)、`NiObjectNET` があれば名前を添える。文字列なら、その中身。例: `(Main*)`、`(TESObjectREFR*) FormID 00000014 ...`。ゲーム側の説明は `__try` で囲い、途中で落ちても記録は続く。
- 捕まえ方: 上のフィルター(`SetUnhandledExceptionFilter`)で書く。ゲームが WinMain のあとでフィルターを置き換える(`SkyrimSE.exe+0x5B8E70`)ので、VEH(`runtime.cpp` の `CrashLogger`)が例外のたびに戻し、置き換えたフィルターは自分のあとに呼ぶ(問題 40)。1 回目の例外(VEH)では書かない(ゲームの `__try` に捕まえられて続く例外と区別できない)。例外は /GS の破損(0xC0000409)とヒープの破損(0xC0000374)で、上のフィルターを通らないので VEH で書く。記録は 1 プロセスで最大 2 回。書いている最中の例外は `__except` で捕まえ、`CRASH_LOG=FAIL` を出す。
- 確認: `SKYSHIM_SELFTEST=crash` で起動すると、メインメニューの 15 秒後に、メインスレッドでわざと 0x10 へ書いてクラッシュする(`SELFTEST step=crash`)。1.5.97 と 1.7.104 で、`CRASH_FILTER code=C0000005` → `CRASH_LOG=...` が出て、記録に経路(`skyshim.dll+... → SkyrimSE.exe+0x5B373D → ... → BaseThreadInitThunk`)、レジスタとスタックの説明(`(Main*)`、`(NiCamera*) name "WorldRoot Camera"`、`(std::_Func_impl_no_alloc<...>*)` など)、環境、esp の一覧、DLL の一覧が入ることを確認した(2026-10-05)。1.7.104 でも、ゲームが上のフィルターを置き換える(`CRASH_HANDLER re-asserted`)。
- Crash Logger SSE を一緒に入れても動く(6 個のプラグインとの自動の確認で、`CRASH_HANDLER re-asserted ... replaced by <CrashLogger.dll の中>` が出て、セーブとロードまで通った)。両方が上のフィルターを戻し合うので、どちらが書くかは最後に戻した方(Skyshim のフィルターは前のフィルターにも渡すので、Skyshim が先なら両方書く)。
- `.pdb`: dbghelp の検索パスに、ゲームの `Data\SKSE\Plugins`(Crash Logger と同じ置き場所。MO2 の仮想フォルダ越しでも見える)、`SKYSHIM_PLUGIN_DIR`、各 DLL のフォルダを入れる(`AddSymbolDir`。`skyshim.log` に `CRASH_SYMBOL_DIR=<フォルダ> (SkyrimSE.pdb found|absent)`)。Crash Logger 用に配られている `SkyrimSE.pdb`(1.5.97 用は 55 MB。実行ファイルの Debug Directory と同じ GUID `{813F85C0-21DB-4E71-B66E-5FD21D409629}`、Age 1 で作られている)を置くと、経路とレジスタの説明に、ゲーム本体の関数名が付く。GUID が合わない `.pdb` は読まない(dbghelp の既定。`SYMOPT_LOAD_ANYTHING` は付けない)。記録の末尾の DLL の一覧に、読めた `.pdb` のパスが付く。
  確認(2026-10-05、1.5.97。ユーザーが Crash Logger の MOD フォルダに置いた `SkyrimSE.pdb` を `SKYSHIM_PLUGIN_DIR` のフォルダに写して): 経路が `SkyrimSE.exe+0x5B373D Main::Update_1405B2FF0+0x74D` → `Main::MainLoop+0x124` → `WinMain+0x35` → `_scrt_common_main_seh+0x11E` になり、DLL の一覧に `pdb=<パス>\SkyrimSE.pdb` が付いた。MO2 では、その `.pdb` を入れた MOD が有効なら、`Data\SKSE\Plugins` 越しに見える(`CRASH_SYMBOL_DIR=... (SkyrimSE.pdb found)`)。
- Crash Logger との差(できないこと): `.pdb` の自動のダウンロードは無い。例外の命令の逆アセンブルは無い。

### 10.11 SSE Engine Fixes の内蔵(SE 1.5.97 だけ。`src\enginefixes\`)

ユーザーの方針(2026-10-05): SSE Engine Fixes 7.0.20 と同等の機能を、Skyshim に組み込む。Engine Fixes は MIT ライセンスなので、ソース(`E:\work\work_skyrim\src\SE\EngineFixesSkyrim64`、コミット `ab19f32`)をそのまま取り込んだ(出所と変えた所は `docs\PROVENANCE.md`)。
10.9 では「数日の作業で、利点が無い」と書いたが、見込みが違っていた: Skyshim の CommonLibSSE-NG のスナップショットに、Engine Fixes が使う書き換えの関数(`REL::Relocation` の `write_call`、`write_branch`、`replace_func`、`write_vfunc`、`write_fill`)がすでにあり、名前が合わない所は 5 か所だけだった。

- 入っているもの: 元と同じ。メモリの割り当ての差し替え 5 個(メモリマネージャ、ScrapHeap、Scaleform、描画パスのキャッシュ、Havok。割り当ては tbbmalloc)、パッチ 14 個、修正 39 個、警告(参照ハンドルの数、テクスチャの読み込み失敗、経路の事前計算)、co-save の掃除。既定値も元と同じ。
- いつ入れるか: 元の「プリロード」と同じ、ゲームの静的な初期化の前(`_initterm_e` の割り込み。`runtime.cpp` の `PreloadEngineFixes` → `enginefixes::Preload`)。メモリの割り当ての差し替えは、ゲームが最初の割り当てをする前でなければならない。プラグインのプリロード(10.7)より先に行う。
- `DataLoaded`(セーブ画面のスクリーンショット、木の反射、視差の修正、音量の読み込み、ハンドル数の警告)と `PostLoadGame`(警告)は、プラグイン用のメッセージの割り込み(10.6)から、Skyshim の中の受け口(`plugins::AddInternalListener`)で受ける。プラグインが 1 つも無くても、割り込みを設置して届ける(`PLUGIN_MESSAGE DataLoaded listeners=0 internal=1`)。
- 設定: `Data\SKSE\Plugins\EngineFixes.toml` と、それを上書きする `EngineFixesCustom.toml`(元と同じ場所、同じキー。無ければ既定値)。読み取りは自前(`settings.cpp`。`[セクション]`、`キー = 値`、`#` のコメントだけに対応)。
- ログ: `<ドキュメント>\My Games\Skyrim Special Edition\Skyshim\EngineFixes.log`(元は `SKSE\EngineFixes.log`)。`skyshim.log` には `ENGINE_FIXES=PASS (built-in SSE Engine Fixes 7.0.20; settings files=<読めた数>; log=EngineFixes.log)`。
- 外部の `EngineFixes.dll` との関係: 内蔵が有効なら、`EngineFixes.dll` はプリロードも読み込みもしない(`PLUGIN_PRELOAD file=EngineFixes.dll status=skipped (built-in Engine Fixes is active)`、`PLUGIN file=EngineFixes.dll status=skipped (...)`)。同じ場所を 2 回書き換えないため。ゲームのフォルダにプリローダー(`d3dx9_42.dll`)と `EngineFixes.dll` の両方があるときは、プリローダーが読み込むので、内蔵は止まる(`ENGINE_FIXES=off (d3dx9_42.dll ...)`)。
- 止め方: ログのフォルダに `noenginefixes.txt`(中身は空)を置くか、環境変数 `SKYSHIM_NO_ENGINE_FIXES` を設定する(`ENGINE_FIXES=off`。`EngineFixes.dll` があれば、今までどおり読み込む)。`noplugins.txt` とは別で、プラグインを止めても内蔵の Engine Fixes は動く。個々の修正は `EngineFixes.toml` で切り替える。
- 対象の版: SE 用のビルドは 1.5.97(全部の修正)。AE 用のビルドは 1.7.104(2026-10-05 に追加。書き換え先を 1.7.104 で確かめて直し、構造体の配置を確かめていない修正は入れていない。10.13)。
- ビルド: `vcpkg.json` に xbyak、safetyhook、tbb を足した(初回の設定のときに vcpkg がビルドする。数分)。`skyshim_enginefixes`(静的ライブラリ。専用のプリコンパイル済みヘッダー `src\enginefixes\PCH.h`)を作り、`skyshim.dll` にリンクする(SE 用だけ。`SKYSHIM_ENGINE_FIXES=1`)。`skyshim.dll` は 0.9 MB から 1.9 MB になる。メモリの残りが少ない PC では、並列の数を減らす(問題 41)。

元との違い(ビルドを通すための修正と、SKSE の代わり。動作は同じ):

| 場所 | 元 | Skyshim |
|---|---|---|
| 入口(`main.cpp` → `enginefixes.cpp`) | SKSE プラグインの `Initialize`、`SKSEPlugin_Load`、メッセージの受け口 | `Preload`、`OnDataLoaded`、`OnPostLoadGame`(Skyshim から呼ぶ)。「プリロードされていない」のエラーの箱は無い |
| 設定(`settings.h`) | `REX::TOML`(powerof3 版 CommonLibSSE) | 自前の読み取り(`settings.cpp`)。キーと既定値は同じ |
| `fixes\double_perk_apply.h` | `SKSE::GetTaskInterface()->AddTask` | `skyshim::mainthread::Post`(Skyshim のメインスレッドの処理) |
| `clean_cosaves.cpp` | boost::regex(`.*\.skse$`) | 拡張子の比較 |
| `patches\save_added_sound_categories.cpp` | SimpleIni | 自前の ini(同じ書式。`[esp の名前]`、`<フォーム ID> = <音量>`) |
| `fixes\bslightingshaderproperty_shadowmap.h` | `unk0D8`、`properties[0]` | `volumetricShadowUtilityPasses`、`alphaProperty`(CommonLibSSE-NG での名前。同じ位置) |
| `fixes\texture_load_crash.h` | `NiSourceTexture::unk40`、`BSGraphics::Texture::unk20` | `resourceStream`、+0x20 への 32 ビットの書き込み(幅は、配布物の `EngineFixes.dll` の逆アセンブル `mov dword ptr [rax+20h],1` で確かめた) |
| `memory\renderpass_cache.h` | `unk20` | `shadowLightCount`(同じ位置。直前に全体を 0 で埋めているので、幅の違いは影響しない) |
| `warnings\warnings.cpp` | `handleEntryBits & (1 << 26)` | `handleEntryBits.underlying() & (1 << 26)` |
| Xbyak | CommonLib を `SKSE_SUPPORT_XBYAK` 付きでビルド | CommonLib 本体は Xbyak なしのまま(SE 用と AE 用で同じ設定)。`Trampoline::allocate(Xbyak::CodeGenerator&)` の本体を `enginefixes.cpp` に持つ(CommonLib の同じ関数と同じ内容) |
| tbb | 独自の vcpkg の port(一部の関数の公開を足したもの。ソースでは使っていない) | vcpkg の標準の tbb 2022.3.0 |
| ログ | `SKSE\EngineFixes.log` | `Skyshim\EngineFixes.log` |

確認(2026-10-05、1.5.97、ゲームのフォルダからの自動の確認 `SKYSHIM_SELFTEST`):

- 内蔵だけ: `ENGINE_FIXES=PASS`。`Skyshim\EngineFixes.log`(57 行)の「installed ...」の行が、配布物の `EngineFixes.dll` 7.0.20 のログと 1 行も違わない(違うのは、先頭の行、設定ファイルの数の行、`EngineFixes SKSE Load` が無いこと、起動の時間)。ゲームの開始、セーブ、ロードまで通り、終了コード 0。
- 内蔵 + 目標のプラグイン 5 個(Actor Limit Fix、Bug Fixes SSE、Crash Logger、powerofthree's Tweaks、Scrambled Bugs)+ フォルダにある外部の `EngineFixes.dll`: DLL は `skipped`、`PLUGINS_LOADED=5 of 5`、セーブ(co-save あり)とロードまで通った。
- 設定ファイル: `bVerboseLogging = true`、`bWaterflowAnimation = false`、`iSaveGameMaxSize = 64`、`bRegularQuicksaves = true` に変えた `EngineFixes.toml` をゲームの `Data\SKSE\Plugins` に置くと、`settings files=1`、ログに `enabled verbose logging` と `installed regular quicksave patch` が出て、水の流れとセーブの大きさのパッチの行が出ない。
- `SKYSHIM_NO_ENGINE_FIXES=1`: `ENGINE_FIXES=off`。外部の `EngineFixes.dll` が `Initialize called` → `status=loaded`(今までどおり)。
- クラッシュの記録(10.10)は、内蔵の Engine Fixes を入れた状態でも書かれる。「SKSE プラグイン」の欄に「(Skyshim に内蔵) SSE Engine Fixes 7.0.20」が出る。
- AE 用のビルド(1.7.104): `ENGINE_FIXES=off (not built for this runtime)`。自動の確認(確認用のプラグイン、セーブとロード)は今までどおり通る。
- 確かめていないこと: 個々の修正が実際に効いているか(「入った」という記録と、起動・セーブ・ロードだけ)。長時間のプレイ。MO2 からの起動(ユーザーの確認待ち)。

### 10.12 Bug Fixes SSE 6 の内蔵(SE 1.5.97 だけ。`src\bugfixes\`)

ユーザーの方針(2026-10-05): Bug Fixes SSE 6 も Skyshim に組み込む。ソース(KernalsEgg/SKSE64Plugins の 1.5.97 用、コミット `1183d0b`)にはライセンスの表示が無いので、ユーザーが作者に確認し、「組み込んでよい」との返事を得た(`docs\PROVENANCE.md`)。

入っている修正(元と同じ 4 つ。書き換え先の ID、オフセット、書き換える前に確かめるバイト列、置くコードは、元と同じ):

| 修正(設定のキー) | 場所 | 内容 |
|---|---|---|
| `magicEffectConditions` | `ActiveEffect::UpdateConditions`(ID 33287)の先頭を、自前の関数への jmp に置き換える | 効果ごとの空き領域(+0x8C)に、前回の条件の更新からの時間を持たせる(経過時間の小数の誤差で、条件の更新が飛ばされないようにする) |
| `movementSpeed` | `Actor::UpdateMovementSpeed`(ID 36991)+0xA8 | 移動の種類の比較を、先頭の 8 バイトだけでなく、全部の項目について行う(162 バイトのコードを中継メモリに置き、call で呼ぶ) |
| `speechExperience.enchantedItems` | 売買の処理(ID 50007)+0xD1 と +0x1BE の call | 呼び出し先を `InventoryEntryData::GetValue`(ID 15757。エンチャントを含む価値)に変える |
| `speechExperience.itemStacks` | 同じ 2 か所 | 価値に個数(`[rsp+D0]`)を掛けるコード(41 バイト)を中継メモリに置く。`enchantedItems` のあとに入れる |

- 元との違い:
  - ゲームの構造体は、作者の共通ライブラリ(Shared)の代わりに CommonLibSSE-NG のものを使う。配置が同じことを確かめた(`ActiveEffect` の +0x34〜+0x8C、`MagicTarget` の仮想関数 2 と 7、`TESCondition::IsTrue` は同じ ID 29074)。
  - 設定ファイル `Data\SKSE\Plugins\BugFixesSSE.json` が無いときは、4 つとも有効(元は、設定ファイルが無いと何も入れない。配布物の設定ファイルは 4 つとも true)。あれば、その値に従う(`/* */` のコメントに対応した自前の読み取り)。
  - ログは `skyshim.log` の `BUG_FIXES=PASS (built-in Bug Fixes SSE 6; magicEffectConditions=1 movementSpeed=1 enchantedItems=1 itemStacks=1; ...)` の 1 行(元は `SKSE\BugFixesSSE.log`)。書き換える前の命令が想定と違えば、その修正は入れず、`BUG_FIXES unexpected pattern at SkyrimSE.exe+0x...` を出す(元と同じ判定)。
- いつ入れるか: SKSE がプラグインを読み込むのと同じ時点(`RuntimeInit` の、Address Library の確認のあと、プラグインの読み込みの直前。`runtime.cpp` の `InstallBugFixes`)。
- 外部の `BugFixesSSE.dll`: 内蔵が有効なら読み込まない(`PLUGIN file=BugFixesSSE.dll status=skipped (built-in Bug Fixes SSE is active)`)。
- 止め方: ログのフォルダに `nobugfixes.txt`(中身は空)、または環境変数 `SKYSHIM_NO_BUG_FIXES`(`BUG_FIXES=off`。`BugFixesSSE.dll` があれば、今までどおり読み込む)。個々の修正は `BugFixesSSE.json` で切り替える。
- 対象の版: SE 用のビルドは 1.5.97(版 6 のソース)。AE 用のビルドは 1.7.104(2026-10-05 に追加。作者の AE 用のソースの ID とオフセット。10.13)。

確認(2026-10-05、1.5.97):

- 書き換えの中身: 診断(`SKYSHIM_DIAG=1` で出る `BUG_FIXES_DIAG`。4 つの書き換え先の命令列を、ゲームのメモリから読んで出す)で、内蔵が書いたものと、配布物の `BugFixesSSE.dll` 6(ユーザーの MO2 の MOD フォルダのもの。`SKYSHIM_NO_BUG_FIXES=1` で読み込ませた)が書いたものを比べた。違いは、移動速度の call の相対アドレス(コードを置いた場所が違うため)だけ。置かれた 162 バイトと 41 バイト × 2、その中の呼び出し先(`SkyrimSE.exe+0x1D66E0`)、`UpdateConditions` の先頭(`FF25 00000000`)は同じ。
- 自動の確認: 内蔵の Engine Fixes と Bug Fixes だけ / ほかの目標のプラグイン 4 個(Actor Limit Fix、Crash Logger、po3 Tweaks、Scrambled Bugs)と一緒 / 配布物(SSE Display Tweaks と一緒)で、ゲームの開始、セーブ、ロードまで通った。プラグインのフォルダにある `BugFixesSSE.dll` と `EngineFixes.dll` は `skipped`。
- 設定ファイル: `movementSpeed` と `itemStacks` を false にすると、`movementSpeed=0 ... itemStacks=0` になり、移動速度の場所は元の命令のまま、売買の call は `GetValue` を直接呼ぶ(`BUG_FIXES_DIAG speechExperience buy calls SkyrimSE.exe+0x1D66E0`)。
- クラッシュの記録の「SKSE プラグイン」の欄に「(Skyshim に内蔵) Bug Fixes SSE 6」が出る。
- 確かめていないこと: 修正の効果そのもの(魔法効果の条件の更新、移動速度の更新、売買での話術の経験値)。ゲームの中での操作が要る。
- 1 回だけ、内蔵の 2 つとプラグイン 4 個の組み合わせで、`coc` の最中にクラッシュした(背景のスレッドでのメッシュの複製。問題 43)。Bug Fixes の書き換え先とは関係の無い場所で、同じ組み合わせの再実行は 2 回通った。PC のコミットの残りが少なかった(約 4 GB)ことによるメモリ不足の疑いがあるが、確定していない。

### 10.13 AE 用のビルド(1.7.104)への Engine Fixes と Bug Fixes SSE の内蔵

ユーザーの指示(2026-10-05): AE 用のビルドにも、Engine Fixes と Bug Fixes SSE を入れる。Engine Fixes の AE 側の ID とオフセットは 1.6.1170 用なので、1.7.104 の実行ファイルで 1 か所ずつ確かめた。

確かめ方(道具は `tools\ef_verify\`。Python 3 と、Visual Studio に付属の `llvm-objdump.exe` を使う):

1. 展開ずみの実行ファイルを取る。Steam 版の `SkyrimSE.exe` は、ディスクの上ではコードが暗号化されている(`.bind` セクション)。環境変数 `SKYSHIM_DUMP_IMAGE=<ファイル>` を付けて起動すると、Skyshim が、コードを書き換える前のメモリ(先頭から `SizeOfImage` ぶん)をそのファイルに書く(`DUMP_IMAGE=PASS`。ファイルの中の位置 = RVA)。
2. Address Library を読む(`addrlib.py`)。1.6.1170 は形式 2(差分で詰めた ID とオフセットの組)。1.7.104 は形式 5(96 バイトのヘッダーのあと、ID を添字にした 32 ビットのオフセットの表。ヘッダーを 100 バイトと数えると、ID が 1 つずれる)。
3. `ef_sites.py`: Engine Fixes の書き換え先 131 か所について、(a) 関数の広がり(次の既知のアドレスまでの距離)が 1.6.1170 と 1.7.104 で同じか、(b) その場所の命令が、パッチが置き換えるはずの命令か(call なら `E8`、スタブなら元の命令のバイト列、1 バイトの書き換えなら元のバイト)を見る。
4. `ef_sites2.py`: 関数をまるごと置き換える・埋めるパッチについて、大きさが 1.7.104 の `.pdata`(例外処理用の関数の表。つながった断片を合わせた長さ)と同じか。call を差し替えるパッチについて、呼び出し先が 1.5.97 と 1.7.104 で対応する関数か(同じ場所から呼ぶ先が同じ、SE の ID と AE の ID の並びが合う、CommonLib に同じ組がある)。
5. 合わなかった所は、`find.py`(バイト列や呼び出し先を関数の中で探す)と `dis.py`(逆アセンブル)で、1.5.97 の同じ場所と見比べて、1.7.104 での位置を決めた。

結果: 131 か所のうち約 120 か所は、1.6.1170 用の値のまま 1.7.104 でも合う。次の 11 か所(表の 10 行)を 1.7.104 用に直した(ソースに「Skyshim: AE 側は 1.7.104 用」の注記):

| 修正 | 場所(AE の ID) | 1.6.1170 用 | 1.7.104 用 | 確かめたこと |
|---|---|---|---|---|
| ArcheryDownwardAiming | 44027 | +0x434 | +0x445 | 引数の組み立て(`lea r8,[obj+0x54]; lea rdx,[rsp+0x30]; mov rcx,obj; call`)が 1.5.97 と同じ |
| BSLightingAmbientSpecular | 107300 | +0x1271 | +0x1293 | 置き換える命令(`test dword ptr [r13+94h],200h`)。スタブが読む `[rsp+70h]`(ピクセルシェーダー)と `[rdi+8]` は、近くの元のコードも同じ式で読む |
| BSLightingShaderParallaxBug | 107300 | +0xB5D | +0xB7F | 置き換える 15 バイト。スタブが読む技法の番号 `[rbp-40h]` は、関数の先頭で `shr eax,18h; and eax,3Fh; mov [rbp-40h],eax` と入れている |
| CalendarSkipping(4 つ目) | 40445 | +0x282 | +0x268 | ほかの 4 か所と同じ関数(ID 36291)への call |
| GlobalTime(BookMenu) | 51049 | +0xB70 | +0xC3E | 関数の中で、ゲーム内時間のタイマー(+0x3275608)を読む唯一の命令 |
| MemoryAccessErrors(影の光源) | 108496 | +0x1BED | +0x1BFD | `mov r9,[rbp+260h]`。この変数への書き込みと `mov r15,rax` の並びが 1.5.97 と同じ |
| TreeReflections | 107551 → 527785 | +0x35 | +0x35 | 1.7.104 の Address Library には ID 107551 が無く、同じ関数(前の関数から +0x30 の位置)が ID 527785 になっている |
| VerticalLookSensitivity(2、3 つ目) | 33119、50770 | +0x53 | +0x99 | `mulss xmm3,[フレーム時間]`(関数の中に 1 つだけ。参照先は ID 410200) |
| ScaleformAllocator | 82323 | +0x170 | +0x16C | ヒープの設定の組み立てのあとの `mov rdx,r14; lea rcx,[rsp+70h]; call` |
| WaterflowAnimation(水のシェーダー) | 107363 | 戻り先 +0xE | 戻り先 +0xF | 置き換える 2 命令が 8 + 7 = 15 バイト(2 つ目に REX が付く)。元の +0xE は、2 つ目の命令の最後のバイトへ戻る(元のソースの誤りと思われる。1.6.1170 でも同じ命令なら、同じことが起きている) |

構造体の配置の問題(問題 45): 書き換え先の命令が合っていても、C++ の側で CommonLibSSE-NG の構造体のメンバーを読む修正は、その配置が 1.7.104 と合っていなければ動かない。全部を有効にして試すと、ロードのあとで DoublePerkApply が落ちた(プレイヤーの追加パークの配列。1.7.104 のゲーム自身のコードは `PlayerCharacter+0x4C0` を使うが、CommonLib の AE 用の配置はそこを指さない)。
そこで、1.7.104 では、構造体のメンバーに頼る修正を、配置を確かめるまで入れない(設定ファイルで有効でも止める。`skyshim.log` に `ENGINE_FIXES held back on 1.7.104 (structure layouts not verified): ...`):

- 入れないもの(26 個): ArcheryDownwardAiming、BGSKeywordFormLoadCrash、BSLightingShaderForceAlphaTest、BSLightingShaderPropertyShadowMap、CalendarSkipping、CellInit、ClimateLoad、ConjurationEnchantAbsorbs、DoublePerkApply、ESLCELLLoadBug、GetKeywordItemCount、MusicOverlap、NiControllerNoTarget、NullProcessCrash、PerkFragmentIsRunning、PrecomputedPaths、RemovedSpellBook、SavedHavokDataLoadInit、TextureLoadCrash、TorchLandscape、WeaponBlockScaling、DisableSnowFlag、FormCaching、SaveAddedSoundCategories、TreeLodReferenceCaching、参照ハンドルの数の警告。
- 入れるもの: メモリの割り当ての差し替え 5 個、命令の書き換えとスタブだけの修正(AnimationLoadSignedCrash、BethesdaNetCrash、BSLightingAmbientSpecular、BSLightingShaderParallaxBug、BSTempEffectNiRTTI、CreateArmorNodeNullPtrCrash、EquipShoutEventSpam、FaceGenMorphDataHeadNullPtrCrash、GHeapLeakDetectionCrash、GlobalTime、InitializeHitDataNullPtrCrash、LipSync、MemoryAccessErrors、MO5STypo、SaveScreenshots、ShadowSceneNodeNullPtrCrash、TreeReflections、VerticalLookSensitivity)、パッチ(EnableAchievementsWithMods、INISettingCollection、MaxStdIO、SafeExit、SaveGameMaxSize、WaterflowAnimation。既定で無効の 4 つも、有効にすれば入る)。
- 入れないものの中には、配置が変わっていなくて実際には動くものも多いはずだが、1 つずつ確かめていない。確かめたものから、`enginefixes.cpp` の `HoldBackUnverified` の一覧から外す。環境変数 `SKYSHIM_ENGINE_FIXES_UNVERIFIED` を設定すると、止めずに全部入れる(調査用)。

Bug Fixes SSE(1.7.104): 4 つの修正は同じ。ID とオフセットは、作者の AE 用のソース(版 10。`main` ブランチ)のもの: `EvaluateConditions` = ID 34062、移動速度 = ID 38019 +0xA6、売買 = ID 50951(+0xD1、+0x53、+0x1BE)、`GetValue` = ID 15995。置くコードと、書き換える前に確かめるバイト列は、版 6 と同じ。1.7.104 の実行ファイルで、確かめるバイト列がすべて合うこと、ゲーム自身の `EvaluateConditions` が使う `ActiveEffect` のメンバーの位置(+0x50、+0x68、+0x70、+0x7C、+0x80、仮想関数 2)が、置き換える関数と同じことを確かめた。

確認(2026-10-05、1.7.104):

- 起動: `ENGINE_FIXES=PASS`、`BUG_FIXES=PASS (...=1 ...=1 ...=1 ...=1)`。`Skyshim\EngineFixes.log` に「installed ...」が 29 行。
- 自動の確認(小さい試験用のセル `SKYSHIM_SELFTEST_CELL=qasmoke`、確認用のプラグイン): ゲームの開始、セーブ(co-save)、ロード、終了まで通り、終了コード 0。Engine Fixes の SafeExit が入ったので、前に見た終了時のアクセス違反(ゲーム自身の後始末)は出ない。
- 確認できていないこと: 広いセル(Riverwood)。この PC のコミットの残り(約 3.5 GB)では、1.7.104 はメインメニューだけで 2.3 GB、小さいセルで 2.8 GB を確保し、残りが 0.1〜0.5 GB になる。Riverwood では、テクスチャの読み込みが「メモリ不足」で失敗し、落ちる(問題 43)。メモリを空けてから、確認し直す必要がある。入れなかった修正、個々の修正の効果、目標のプラグインとの組み合わせも未確認。

### 10.14 LE 版への SKSE Plugin Preloader、Crash Fixes v12、Load Game CTD Fix の内蔵(2026-10-06)

ユーザーの指示(2026-10-06)で、LE の目標のプラグインのうち 3 つを Skyshim LE(`skyshim_le.dll`)に組み込んだ。外部の DLL を置かなくても、同じ働きをする。

起動の順(`le\runtime.cpp`):

1. `DllMain` で、`TESV.exe` の取り込み表の `GetCommandLineA` も差し替える(`IAT_HOOK ... GetCommandLineA=1`)。
2. C ランタイムの初期化が `GetCommandLineA` を呼んだ最初の 1 回で、`le\preload.cpp` の `preload::Run` を行う。静的な初期化子とゲームのメモリーの初期化より前で、SKSE Plugin Preloader(LE 版、mod 75795 の v3)が同じ項目(0x0106B214)に割り込んで、プリロードする時点と同じ。確かめた順は `WINMAIN_HOOK=PASS from=GetStartupInfoA` → `SKSE_MEMORY=` → `CRASH_FIXES_PRELOAD=` → `skyshim_le runtime ...`(WinMain の前)。
3. WinMain の前(`engine::Init`)で、Crash Fixes の残りの修正、Load Game CTD Fix の登録、プラグインの読み込み。

`preload::Run` の中身:

| 順 | 内容 | `skyshim.log` の行 |
|---|---|---|
| 1 | SKSE のメモリーの設定。SKSE 1.7.3 の `Hooks_Memory.cpp` と同じく、`Data\SKSE\SKSE.ini` の `[Memory]` の `DefaultHeapInitialAllocMB`(上限 1280)と `ScrapHeapSizeMB`(上限 512)を、0x00687E89 と 0x00A4E6BF に書く。書く前に、ゲームの値(512 と 0x10000000)が入っていることを確かめる。値が無ければ書かない | `SKSE_MEMORY=PASS default heap=768MB ...`、`SKSE_MEMORY=vanilla ...`、`SKSE_MEMORY=FAIL (unexpected values ...)` |
| 2 | 取り込んだ Crash Fixes の、初期化前に入れる修正(`UseOSAllocators`、`OverwriteArrayAllocator`、`CustomMemoryBlock`、`HighFrequencyOSTimer`。元のプラグインが `DllMain` で入れていたもの) | `CRASH_FIXES_PRELOAD=PASS (game initialized=0) applied: ...` |
| 3 | プリロード。`Data\SKSE\Plugins`(と `SKYSHIM_PLUGIN_DIR`)の「`<名前>_preload.txt`」に対応する `<名前>.dll` を、名前の順に `LoadLibrary` する(LE のプリローダーと同じく、初期化は DLL の `DllMain` が行う。SE 版と違い、`Initialize` は呼ばない) | `PLUGIN_PRELOAD file=... status=loaded`、ゲームのフォルダに `d3dx9_42.dll` があれば `PLUGIN_PRELOAD=skipped (d3dx9_42.dll in the game folder preloads the plugins; ...)` |

- `SKSE_MEMORY` は、Crash Fixes の `WarnSKSEMemoryPatch`(ニューゲームとコンティニューで、既定のヒープが 256 MB 以下なら警告を出す)が前提にしている SKSE の機能なので、一緒に入れた。
- `noplugins.txt` / `SKYSHIM_NO_PLUGINS` のときは、2 と 3 を行わない(1 は行う)。

Crash Fixes v12(`le\crashfixes\`):

- 出所: `E:\work\work_skyrim\src\LE\Crash Fixes v12 - Source-72725-12`(meh321 作、Nexus の mod 72725 のソース)。`le\crashfixes\src\` の 14 個のヘッダーは、元のファイルのまま(書き換えていない)。元の `main.cpp` の代わりが `le\crashfixes\crashfixes.cpp`(1 つの翻訳単位に、元のヘッダーを全部読み込む作り。元と同じ)。
- 元との違い:
  - SKSE プラグインの公開関数と `DllMain` は持たない。`DllMain` で入れていた修正は `crashfixes::Preload`、`SKSEPlugin_Load` で入れていた修正は `crashfixes::Install` が入れる。
  - 設定ファイル `Data\SKSE\Plugins\CrashFixPlugin.ini` に無い項目は、配布物(`Crash Fixes v12 - Beta 4-72725-12.zip`)の `CrashFixPlugin.ini` の値を使う(元は、項目が無いと -1 = 無効として扱い、設定ファイルが無いと何もしなかった)。設定ファイルがあれば、その値が優先。
  - SKSE の `PluginAPI.h` から得ていた型の名前(`UInt32` など)は、`crashfixes.cpp` で定義する。
- 多重の適用の防止: 元と同じく、ゲームの使われていない 1 バイト(0x0112C46E)に印を書く。外部の `CrashFixPlugin.dll` が別に読み込まれても、後から来た方が「2 回読み込まれた」と表示して止まる。
- 外部の `CrashFixPlugin.dll`: 内蔵が有効なら、プリロードも通常の読み込みもしない(`PLUGIN_PRELOAD file=CrashFixPlugin.dll status=skipped`、`PLUGIN file=CrashFixPlugin.dll status=skipped (built-in Crash Fixes is active)`)。ただし、ゲームのフォルダのプリローダー(`d3dx9_42.dll`)と、外部の `CrashFixPlugin.dll` と `CrashFixPlugin_preload.txt` が揃っている構成では、内蔵を止めて外部に任せる(`CRASH_FIXES=off (d3dx9_42.dll in the game folder preloads the external CrashFixPlugin.dll)`。SE 版の Engine Fixes と同じ扱い)。
- 止め方: ログのフォルダに `nocrashfixes.txt`、または環境変数 `SKYSHIM_NO_CRASH_FIXES`(`CRASH_FIXES=off`。外部の `CrashFixPlugin.dll` があれば、今までどおり読み込む)。個々の修正は `CrashFixPlugin.ini` で切り替える。
- 元のプラグインと同じく、メッセージボックスの文を `Data\SKSE\Plugins\CrashFixPluginLog.txt` にも書く(`LogMessageToFile=1`)。ビルドでは、インラインアセンブラーが `ebp` を変える警告(C4731)が出るが、元のコードの作り(ゲームのコードから飛んでくる断片)によるもので、そのままにしている。

Load Game CTD Fix の代わり(`le\loadgamefix.cpp`):

- 外部の `LoadGameFix.dll`(mod 85443)のソースは無い。ユーザーの指示どおり、次の作りにした。
  1. セーブのロードの開始(`PLUGIN_LOAD_GAME_HOOK` の割り込みの `PreLoadGame` の時点。0x006821C0 + 0xB5 の call の直前)で、`SetProcessAffinityMask` で、プロセスを 1 つのコア(いまのマスクのうち最も下のビット。普通は `0x00000001`)に固定する。
  2. ロード画面(`Loading Menu`)が閉じたら(メニューの開閉の受け口)、元のマスクに戻す。`PostLoadGame` の時点でロード画面が開いていなければ(失敗など)、そこで戻す(1 コアのまま残らないように)。`LOAD_GAME_FIX post load (ok=1, Loading Menu open=1)` の行で、ロード画面が開いた状態でロードが終わったかが分かる(`open=0` が続くなら、固定はセーブの読み取りの間だけになっている。順序はゲームの中で未確認)。
- ロードのメッセージ用の割り込みは、プラグインの DLL が 1 つも無くても設置する(内部の受け口があるため)。
- ドアの移動などのロード画面では、固定しない(セーブのロードだけ)。
- 戻すときは、ロードの前のプロセスのマスクを書く。ゲームがスレッドごとに付けたマスクがあれば、それは失われる(`SetProcessAffinityMask` の仕様)。
- 外部の `LoadGameFix.dll` は、内蔵が有効なら読み込まない(`PLUGIN file=LoadGameFix.dll status=skipped`)。
- 止め方: ログのフォルダに `noloadgamefix.txt`、または環境変数 `SKYSHIM_NO_LOAD_GAME_FIX`(`LOAD_GAME_FIX=off`)。
- `skyshim.log` の行: `LOAD_GAME_FIX=on (...)`、`LOAD_GAME_FIX pinned to 00000001 (was ...)`、`LOAD_GAME_FIX restored ... (Loading Menu closed)`。

確認(2026-10-06、`E:\work\work_skyrim\skyrimLE` から `build-le\skyshim_loader_le.exe` で直接起動。プラグインの DLL なし。ゲームのフォルダにはプリローダーの `d3dx9_42.dll` がある):

- `IAT_HOOK ... GetCommandLineA=1`、`SKSE_MEMORY=PASS default heap=768MB`(ゲームの `Data\SKSE\skse.ini` の値)、`CRASH_FIXES_PRELOAD=PASS (game initialized=0) applied: (none)`(既定では初期化前の修正は全部無効)、`CRASH_FIXES=PASS (40 options)`、`LOAD_GAME_FIX=on`、メッセージ用の割り込み 6 か所 `PASS`、メインメニューの `DataLoaded` まで進み、ゲームは応答していた。Crash Fixes のメッセージボックスは出なかった(`CrashFixPluginLog.txt` も作られていない)。
- 初期化前の修正: 一時的に `Data\SKSE\Plugins\CrashFixPlugin.ini` に `UseOSAllocators=1`、`OverwriteArrayAllocator=1`、`HighFrequencyOSTimer=1` を書いて起動し、`CRASH_FIXES_PRELOAD=PASS ... applied: UseOSAllocators OverwriteArrayAllocator HighFrequencyOSTimer` のあと、メインメニューの `DataLoaded` まで進んだ(確認のあと、ini と作られたフォルダは消した)。
  - 最初は、元のプラグインと同じ警告「`UseOSAllocators recommends to set ReduceSystemMemoryUsage=true in enblocal.ini`」のメッセージボックス(このゲームのフォルダの `enblocal.ini` は `false`)で、起動が止まって見えた。ボックスを閉じるまで進まないのは元と同じ動作で、`WarnBadENB=0` で消える。
- 確かめていないこと: Crash Fixes の各修正の効果、`d3dx9_42.dll` が無い構成での Skyshim 自身のプリロード(このゲームのフォルダには置いてあるため)。
- セーブのロードでの 1 コアへの固定と解除は、2026-10-07 にユーザーの MO2 で確認した(`LOAD_GAME_FIX pinned to 00000001 (was 0000FFFF)` → `post load (ok=1, Loading Menu open=1)` → `restored 0000FFFF (Loading Menu closed)`。ロードの処理が終わった時点では、ロード画面はまだ開いている)。

### 10.15 LE 版への Bug Fixes v1 と Animation Limit Crash Fix の内蔵(2026-10-06)

ユーザーの指示(2026-10-06)で、LE の目標のプラグインのうち、さらに 2 つを組み込んだ。どちらも、SKSE がプラグインを読み込むのと同じ時点(`engine::Init` の、Crash Fixes の残りの修正のあと、プラグインの読み込みの前)に入れる。

Bug Fixes v1(`le\bugfixes\`):

- 出所: `E:\work\work_skyrim\file_se\CDT対応\LE\Bug Fixes v1 - Source-76747-1`(meh321 作、mod 76747)。7 個のヘッダーは元のまま。元のソースに無かった `plugin_header.h`(割り込みのマクロ `START_ASM` / `END_ASM` と、`WriteJump`、`WriteMemory`)は自作した。マクロの書き方は、同じ作者の Crash Fixes の `Tools.h` の `START_ASM_` / `END_ASM_` と同じ。
- 元のヘッダーは、`ini`、`WriteMemory` などのグローバルな名前を定義し、取り込んだ Crash Fixes と名前がぶつかるので、`bugfixes.cpp` で名前空間 `skyshim_le_bugfixes_src` の中に読み込む。
- 修正(設定ファイル `Data\SKSE\Plugins\BugFixPlugin.ini` の `[Patch]`。ファイルに無い項目は、配布物の値):

| 項目 | 既定 | 内容 | 書き換え先 |
|---|---|---|---|
| `FixPerkDoubleApply` | 1 | セーブを初めてロードしたとき、近くのアクターにパークが 2 回付く問題 | 0x006A27D3、0x00550973、0x006A440B、0x0054F48E、0x007212A4 に jmp |
| `FixVerticalLookSensitivity` | 1 | 縦の視点の感度がフレームレートに左右される問題 | 0x008404A5、0x00838FD8、0x0083B148 に jmp |
| `FixLipSync` | 1 | 口の動きと音声のずれ | 0x00483CBF を `EB`(jmp)に |
| `FixSlowtimeCamera` | 1 | スロータイムのとき、カメラの操作が遅くなる | 5 か所の時間の参照を、実時間(0x01B4ADE4)に |
| `CapHavokFPS` | 0 | 物理の更新を 60 FPS に抑える(元でも既定は無効) | 0x00D0DB50 に jmp |

- 外部の `BugFixPlugin.dll` は、内蔵が有効なら読み込まない(`PLUGIN file=BugFixPlugin.dll status=skipped`)。
- 止め方: ログのフォルダに `nobugfixes.txt`、または環境変数 `SKYSHIM_NO_BUG_FIXES`(SE 版の Bug Fixes SSE と同じ名前)。
- `skyshim.log` の行: `BUG_FIXES=PASS (built-in Bug Fixes v1) applied: ...`。

Animation Limit Crash Fix(`le\animfix.cpp`):

- 渡されたソース(`E:\work\work_skyrim\file_se\CDT対応\LE\main.cpp`)は、Animation Loading Fix 1.1.0(mod 98204)のもの。1.1.0 で、アニメーションの数の上限によるクラッシュの修正(Animation Limit Crash Fix と同じ内容)が加わっている。両方を入れる。
- 元は、SKSE と別のプラグインの枠組み(`SKSEPlugin` クラス、`DEFINE_MEMBER_FN` など)に依存するので、取り込まずに、同じ書き換えを書き直した。元と違い、書き換える前に値を確かめ、違えばその修正は入れない。

| 修正 | 内容 | 書き換え先と確認 |
|---|---|---|
| 数の上限 | アニメーションの数(16 ビット)を、符号付き(movsx)でなく符号なし(movzx)で読む | 0x00BE6CB7 の `0F BF` を `0F B7` に。`0F BF` でなければ書かない |
| 読み込みの順序 | プレイヤーの読み込みが予約されたあと、ほかのアクターの最初のアニメーションの読み込みを、プレイヤーの分が終わるまで待たせる(1 ms ずつ、最大 10000 回) | QueuedPlayer の仮想関数表(0x0107A90C)の 0x13 番(元の値が `TESV.exe` の中を指すことを確かめる)と、0x00651232 の call(飛び先が 0x00650D20 であることを確かめる) |

- 待った場合は `ANIM_FIX waited <回数> ms for the player's animations` を出す。
- 外部の `AnimationLoadingFix.dll` は、内蔵が有効なら読み込まない(元の DLL の名前は、配布物が無いので推定)。
- 止め方: ログのフォルダに `noanimfix.txt`、または環境変数 `SKYSHIM_NO_ANIM_FIX`。
- `skyshim.log` の行: `ANIM_FIX_LOAD_HOOK=PASS site=00651232 original=00650D20`、`ANIM_FIX=PASS (built-in Animation Loading Fix 1.1.0; limit=1 loading=1)`。

確認(2026-10-06、`skyrimLE` から直接起動。外部のプラグインなし):

- `BUG_FIXES=PASS ... applied: FixPerkDoubleApply FixVerticalLookSensitivity FixLipSync FixSlowtimeCamera`、`ANIM_FIX=PASS`、メインメニューの `DataLoaded` まで進み、ゲームは応答していた。
- 動いているゲームのメモリを読み、書き換えを確かめた: Bug Fixes の 8 か所は `E9`(skyshim_le.dll への jmp)、0x00483CBF は `EB`、0x0083FE92 は 0x01B4ADE4 を指す、0x00D0DB50 は元のまま(`CapHavokFPS=0`)、0x00BE6CB7 は `0F B7`、0x00651232 は skyshim_le.dll への call、仮想関数表の 0x13 番は skyshim_le.dll の関数。
- 確かめていないこと: 各修正の効果(ゲームの中での操作が要る)、読み込みの順序の修正で実際に待つ場面。

### 10.16 LE 版の割り当ての切り替え(Hyperion Suite V5 と同じ働き、2026-10-07)

Hyperion Suite V5(Nexus の Skyrim LE の mod 121019)は、SKSE Plugin Preloader を使って、ゲームのヒープを別の割り当て(Windows の malloc、TBB malloc、mimalloc)に差し替える。この PC には配布物もソースも無いので、同じ働きを自作した。

- 仕組み: 内蔵の Crash Fixes の `UseOSAllocators=1`(ゲームのヒープを OS の割り当てに差し替える)は、`malloc`、`free`、`realloc`、`_aligned_malloc`、`_aligned_free`、`_aligned_realloc` だけで割り当てる。`le\crashfixes\crashfixes.cpp` は、元のソースを取り込む前にこれらの名前(と、`free` と組になる `_strdup`)をマクロで `le\crashfixes\heap_backend.cpp` の関数に置き換える。元のソースのファイルは書き換えない。標準のヘッダーは先に読み込んでおき、宣言は置き換えない。
- 選び方: `Data\SKSE\Plugins\CrashFixPlugin.ini` の `[Patch]` に `Allocator=0`(Windows の CRT。元の Crash Fixes と同じ。既定)、`1`(TBB の scalable_malloc)、`2`(mimalloc)。環境変数 `SKYSHIM_ALLOCATOR` が優先。1 か 2 のときは `UseOSAllocators` も有効にする。`skyshim.log` に `HEAP_ALLOCATOR=<名前> (Allocator=<値>, UseOSAllocators=<値>)`。
- 使う側は、最初の割り当ての前に 1 回だけ決め、そのあとは変えない(別の側で取った領域を解放すると壊れるため)。
- 内蔵の Crash Fixes を止めている(`nocrashfixes.txt`)ときは、切り替えも働かない。
- `UseOSAllocators` が有効で、`enblocal.ini` の `ReduceSystemMemoryUsage` が `false` だと、Crash Fixes が警告のメッセージボックスを出す(元と同じ。`WarnBadENB=0` で止まる)。2026-10-07 にユーザーが `skyrimLE\enblocal.ini` を `true` にした(ENB の本体 `d3d9.dll` は置いていないので、動作には効かない)。
- 依存: 32 ビットの静的ライブラリ(mimalloc 3.2.8、TBB 2022.3.0 の tbbmalloc)。リポジトリの外の vcpkg で `build-le\deps` に入れる(PowerShell から、vcvars の環境で。vcvars は Visual Studio の別の vcpkg を先に置くので、絶対パスで呼ぶ):

```
set VCPKG_ROOT=E:\work\work_skyrim\src\SE\skse\vcpkg
"%VCPKG_ROOT%\vcpkg.exe" install mimalloc tbb --triplet x86-windows-static-md --classic --vcpkg-root "%VCPKG_ROOT%" --x-install-root="<リポジトリ>\build-le\deps"
```

  `le\CMakeLists.txt` は、`build-le\deps\x86-windows-static-md` に `mimalloc.h` と `tbb\scalable_allocator.h` が無いと、設定の時点で止まる。TBB のヘッダーの自動のリンク(`tbb12.lib`)は `__TBB_NO_IMPLICIT_LINKAGE` で止め、`tbbmalloc.lib` だけをリンクする。
- 確認(2026-10-07、`skyrimLE` から直接起動。メインメニューの読み込み `DataLoaded` まで進んだら強制終了): `SKYSHIM_ALLOCATOR=2` で `HEAP_ALLOCATOR=mimalloc (Allocator=2, UseOSAllocators=1)`、`=1` で `tbb`、指定なしで `crt (Allocator=0, UseOSAllocators=0)`。どれも例外なし。
- 確かめていないこと: ゲームの中(セーブのロード、長く遊んだとき)の安定性と、メモリの使い方や引っかかりの違い。Hyperion Suite の 4 つ目の割り当て(Nexus の説明に 4 つとある)は、名前が分からないので入れていない。

### 10.17 LE 版のセーブへの保存(co-save、2026-10-07)

`le\plugins\serialization.cpp`(SE 版の `src\plugins\serialization.cpp` を、CommonLib を使わずに LE 用に書き直したもの)。

- プラグインに渡す `SKSESerializationInterface` は、SKSE 1.7.3 の `PluginAPI.h` と同じ配置(版 4)。`SetUniqueID`、初期化・保存・読み込み・フォームの削除の関数の登録、`WriteRecord` / `OpenRecord` / `WriteRecordData` / `GetNextRecordInfo` / `ReadRecordData` / `ResolveHandle` / `ResolveFormId` のすべてが動く(以前は登録を受けるだけで、何もしなかった)。
- ファイル: `<Documents>\My Games\Skyrim\` + INI の `sLocalSavePath`(既定は `Saves\`)に、セーブと同じ名前で拡張子 `.skse`。形式は SKSE 1.7.3 と同じ(`'SKSE'` のヘッダー、プラグインごとの節、チャンク)。識別番号 0(SKSE 本体の領域)に、読み込まれているプラグインの一覧 `'MODS'`(個数 1 バイト、名前の長さ 2 バイト + 名前)を書き、ロード順が変わったときの `ResolveFormId` / `ResolveHandle` に使う(SKSE 1.7.3 の `SaveModList` と同じ形)。LE には軽量プラグインが無いので、SE 版の `'PLGN'` は使わない。
- 時点は SKSE 1.7.3 と同じ(SE 版と違い、ゲームの処理の途中)。Papyrus の VM のデータの保存・読み込み・初期化の直後に割り込む(`Hooks_Papyrus.cpp` と同じ場所)。セーブの名前は、セーブとロードの割り込み(10.4 の `PLUGIN_SAVE_GAME_HOOK`、`PLUGIN_LOAD_GAME_HOOK`)で、その間だけ設定する。ニューゲームの前にも初期化する(SE 版と同じ)。セーブが消えたら、同じ名前の `.skse` も消す。

| 割り込み | 場所(call) | 元の飛び先 | 役目 |
|---|---|---|---|
| `PLUGIN_COSAVE_REVERT_HOOK` / `_HOOK2` | 0x008D6990 + 0x17 / 0x008D6D00 + 0x116 | 0x008D5DF0(VM のデータの初期化) | 直後に、各プラグインと Skyshim の初期化 |
| `PLUGIN_COSAVE_SAVE_HOOK` | 0x008D3750 + 0x101 | 0x008CD8F0(VM のデータの保存) | 直後に `.skse` を書く |
| `PLUGIN_COSAVE_LOAD_HOOK` | 0x008D69C0 + 0x1B9 | 0x008D3DB0(VM のデータの読み込み) | 直後に `.skse` を読む |
| `PLUGIN_FORM_DELETE_HOOK` | 0x008D6550 + 0x2A | 0x008D4C40(フォームの削除の後始末) | 直後に、Skyshim のイベントの登録を消し、`SetFormDeleteCallback` の関数を呼ぶ |

- これらとメッセージ用の割り込みは、プラグインの DLL が無くても設置する(Skyshim 自身のイベントの登録も co-save に入るため)。
- Skyshim 自身のデータ: Papyrus のイベントの登録(メニュー、キー、MOD イベント)を、識別番号 0 に `'SKMR'`、`'SKKR'`、`'SKME'`(版 1。SE 版と同じ形式)で書き、ロードで戻す(ロード順が変わっていれば直し、元の esp が無くなった登録は捨てる)。ロードとニューゲームの前に消す(保持も解放する)。フォームが消えたら、その登録を消す。
- 保存するものが無いとき(保存の関数を登録したプラグインも、イベントの登録も無い)は `.skse` を作らず、同じ名前の古い `.skse` があれば消す(問題 44 と同じ)。
- SKSE 1.7.3 との互換: SKSE が作った `.skse` は読める(プラグインの節と `'MODS'`)。ただし、SKSE 本体のイベントの登録(`'MENR'`、`'KEYR'`、`'MCBR'` など)は形式が違うので読まない(SkyUI などは、ロードのたびに登録し直すので、通常は困らない)。Skyshim が作った `.skse` を SKSE が読むと、`'SKMR'` などは SKSE が知らない記録として読み飛ばす。

診断行(`skyshim.log`):

| 行 | 意味 |
|---|---|
| `PLUGIN_COSAVE_HOOKS=PASS` | 上の 5 か所の割り込みを設置した |
| `PLUGIN_COSAVE_SAVE=PASS <名前>.skse (sections=<数>)` | `.skse` を書いた。`=none (removed the stale ...)` は、保存するものが無く、古い `.skse` を消した |
| `PLUGIN_COSAVE_LOAD=PASS <名前>.skse (sections=<数>, saved mods=<数>)` | `.skse` を読んだ。`=none` は、そのセーブに `.skse` が無い |
| `PLUGIN_COSAVE_DELETE <名前>.skse` | セーブと一緒に `.skse` を消した |
| `EVENT_REGS_SAVED menus=… keys=… modevents=…` / `EVENT_REGS_LOADED <種類> restored=<数>` | イベントの登録を保存した / 戻した |

確認用のプラグイン(`tests\le_plugin`)も、co-save を使うようにした(識別番号 `'SKTP'`。セーブのたびに数を 1 つ増やして `'TCNT'` に書き、プレイヤーのフォーム ID を `'TFRM'` に書く。ロードで読んだ値と `ResolveFormId` の結果を `skyshim_test_plugin.log` の `COSAVE ...` に出す)。

確認(2026-10-07):

- ビルド(LE、32 ビット)が通る。ゲームのフォルダからの直接の起動(確認用のプラグインあり)で、5 か所の割り込みがすべて `PASS`、確認用のプラグインが版 4 の `Serialization` を受け取り、関数を登録した(`COSAVE callbacks registered uid=534B5450`)。
- まだ: ゲームの中でのセーブ・ロード(LE には自動の確認が無い)。ユーザーの確認が要る(セーブ → `.skse` ができる、ロード → `PLUGIN_COSAVE_LOAD=PASS`、MCM のキーの登録などがロードのあとも効く、セーブの削除で `.skse` も消える)。
### 10.18 Animation Queue Fix と同じ働きの内蔵(SE と AE、2026-10-07)

Animation Queue Fix 1.0.2(Ersh。ソースは `E:\work\work_skyrim\src\SE\AnimationQueueFix`、GPL-3.0 に mod 向けの例外)は、Skyshim(独自のソース)に写せないので、働きと書き換え先だけを確かめて自作した(`src\animqueuefix`。Crash Logger と同じ扱い)。

- 働き: アニメーションのファイル(.hkx)の読み込みを頼む処理(`BSResource::EntryDB<BShkbHkxDB::DBTraits>` の 3 番目の仮想関数の +0x2B の call)のあとで、アニメーションのファイルの管理(シングルトン)の +0x14 のロックを取り、待ち行列を進める関数を呼ぶ。
- 書き換え先(両方の版で確かめた。`tools\ef_verify` と、展開ずみの実行ファイル):

| もの | 1.5.97 の ID / RVA | 1.7.104 の ID / RVA |
|---|---|---|
| 書き換える関数(先頭 `48 83 EC 48 48 81 C1 D0 00 00 00`、+0x2B が E8) | 62584 / 0xAE9A70 | 63517 / 0xBC7CA0 |
| 待ち行列を進める関数 | 63080 / 0xB0ACD0 | 63995 / 0xBE94D0 |
| シングルトンのポインター | 520994 / 0x2F51EC0 | 407512 / 0x325BB90 |

  - 1.7.104 の待ち行列を進める関数は、先頭の並びは違うが、中身(スレッドの状態を 0x3A にする、`[rcx+0x20]` と `[rcx+0x50]` を使う)が 1.5.97 と同じ。ゲーム自身も、この関数を呼ぶ前に `lea rbx,[rdi+14h]` のロックを取る(両方の版)。
- 書き換える前に、関数の先頭と +0x2B の E8 を確かめる。合わなければ `ANIM_QUEUE_FIX=FAIL` で何もしない。シングルトンが無い間は、待ち行列を進めない(元には無い確認)。
- 有効なときは、外部の `AnimationQueueFix.dll` を読み込まない。止めるのは `noanimqueuefix.txt` か `SKYSHIM_NO_ANIM_QUEUE_FIX`(外部の DLL が今までどおり読み込まれる)。
- ログ: `ANIM_QUEUE_FIX=PASS site=... original=... updateQueue=... manager=...`、最初に呼ばれたときに `ANIM_QUEUE_FIX first call`。
- 確認(2026-10-07、自動の確認 `SKYSHIM_SELFTEST`。ゲームのフォルダからの直接の起動): 1.5.97(`skyrimSE`)の Riverwood、1.7.104(Steam 版)の qasmoke と Riverwood で、ゲームの開始、セーブ、ロードまで通り、例外なし。1.5.97 で、メインメニューの読み込みの時点から書き換えた処理が呼ばれることを確認した。
- 確かめていないこと: 効果(アニメーションの遅れや止まりが減るか)。長く遊んだときの動作。

### 10.19 SexLab 対応: SKSE の Papyrus の関数の追加(SE と AE、2026-10-08)

SexLab Framework 1.63 SE beta 8 を MO2 から Skyshim で起動すると、MCM に「CRITICAL ERROR: File Integrity」が出てインストールできなかった(`docs\PROBLEMS.md` の問題 58)。SexLab が使う SKSE の関数を `src\papyrus\skse_api.cpp` に加えた。宣言と動作は SKSE64 の `.psc` と `Papyrus*.cpp` に合わせ、コードは写していない。

| スクリプト | 加えた関数 | 登録する版 |
|---|---|---|
| StringUtil | GetNthChar、IsLetter、IsDigit、IsPunctuation、IsPrintable、Find、AsOrd、AsChar、Split | SE、AE |
| Utility | GetINIBool、GetINIString、Create{Float,Int,Bool,String,Form,Alias}Array、Resize{同じ 6 種}Array | SE、AE |
| ModEvent | Create、Send、Release、PushBool、PushInt、PushFloat、PushString、PushForm | SE、AE |
| SKSE、Armor | GetPluginVersion、GetMaskForSlot | SE、AE |
| Form、Alias、ActiveMagicEffect | イベントの登録(Key、Menu、ModEvent と、その UnregisterForAll*)、SendModEvent、RegisterForCrosshairRef / UnregisterForCrosshairRef | SE、AE(照準の通知は SE だけ) |
| Quest | GetQuest、GetID、GetPriority、GetNumAliases、GetNthAlias、GetAliasByName、GetAliasById、GetAliases | SE |
| Alias、ActiveMagicEffect | GetName、GetID / GetDuration、GetTimeElapsed、GetMagnitude | SE |
| Actor | GetSpellCount、GetNthSpell、IsSwimming、SheatheWeapon、SetExpressionPhoneme、SetExpressionModifier、ResetExpressionOverrides | SE |
| ArmorAddon、Spell、Enchantment、Potion、Ingredient、Scroll | GetSlotMask / GetNumEffects、GetNthEffectMagicEffect、GetNthEffectMagnitude、GetNthEffectArea、GetNthEffectDuration | SE |
| Game、Camera、Input | GetModByName、GetModCount、GetModName、GetLightModCount、GetLightModByName、GetLightModName / GetCameraState / IsKeyPressed、GetNumKeysPressed、GetNthKeyPressed | SE |
| ObjectReference | GetContainerForms、GetNumItems、GetNthForm、GetDisplayName | SE |

- AE(1.7.104)では、ゲームの構造体を読む関数を登録しない。CommonLib(MIT 版)の配置は 1.5.97 のもので、1.7.104 では確かめていない(10.13 の `HoldBackUnverified` と同じ考え方)。ログは `SKSE_API registered (1.5.97: all)` / `(1.7.104: ... held back)`。
- NoWait: SKSE が NoWait にしている関数は、`RegisterFunction` の最後の引数を `true` にした(既存の `SKSE.*`、`Utility.GetINI*`、`Math.*`、`StringUtil.*`、`Form` のイベントの登録も、同じ指定にそろえた)。指定が無いと、呼び出しのたびにメインスレッドの番(約 1 フレーム)を待つので、SexLab の繰り返しの処理(128 個の Alias をたどるなど)が非常に遅くなる。
- イベント(`src\events\events.cpp`): 登録はオブジェクトのハンドルで管理しているので、Alias(`BGSBaseAlias::GetVMTypeID()`)と魔法効果(`ActiveEffect::VMTYPEID`)のハンドルを足すだけで、同じ登録表と co-save を使える。
  - `ModEvent.Send` は、積んだ値だけを引数にして、登録したスクリプトの関数を呼ぶ(イベント名は渡さない。SKSE と同じ)。プラグインには知らせない。
  - 照準の対象の変化(`OnCrosshairRefChange`)は、毎フレーム `CrosshairPickData` の対象を比べて送る(`mainthread::AddFrameCallback`)。SKSE はゲームの照準の処理に割り込むので、知らせる時点が最大 1 フレーム違う。登録は co-save の記録 `SKCR` に保存する。
  - `Input.IsKeyPressed`: キーボードは入力の装置の状態(`BSWin32KeyboardDevice::curState` の最上位ビット)を読む。マウスとゲームパッドは、入力のイベントで押された・離されたを覚えておく。`BSWin32KeyboardDevice::IsPressed` を呼ぶと、その `.cpp` が定義の無い仮想関数を引き込んでリンクできないので、配列を直接読む。
- 表情(`SetExpression*`)と `SheatheWeapon` は、SKSE と同じくメインスレッドで実行する(アクターはハンドルで持ち越す)。表情は、顔のアニメーションのデータのロックを取って値を書き、`BSFaceGenManager` の `isReset` を SKSE と同じく設定する。SKSE が最後に呼ぶ顔の模型の更新(`UpdateModelFace`)は CommonLib に無いので呼ばない(次のフレームの顔の更新で反映される想定。見た目はユーザーの確認待ち)。
- Papyrus の文字列は、大文字と小文字を区別せずに共有される。同じ綴りが先にあれば、その書き方で返る(`GetNthChar("abc", 1)` が `"B"` になることがある)。SKSE でも同じ。

**確認**(2026-10-08、1.5.97、ゲームのフォルダ `skyrimSE` からの直接の起動)

- 自動の確認に `SKYSHIM_SELFTEST_PAPYRUS` を加えた(`src\selftest_papyrus.cpp`)。ゲームの開始後に、上の関数を Papyrus の VM を通して呼び(`DispatchStaticCall` / `DispatchMethodCall`)、結果を `SELFTEST papyrus PASS/FAIL ...` で書く。ゲームの `Data\Scripts` にある SKSE の `.pex` の宣言と結び付くか、も同時に確かめられる。
  ```
  set SKYSHIM_SELFTEST=1
  set SKYSHIM_SELFTEST_PAPYRUS=1
  build-se\skyshim_loader.exe "E:\work\work_skyrim\skyrimSE"
  ```
- 結果: 58 項目すべて PASS(`SELFTEST papyrus checks finished: 0 failed`)。MQ101 の Alias は 136 個で、`GetNthAlias(0)` の名前 `Helgen` から `GetAliasByName` で同じ Alias が返る。Alias からの `RegisterForModEvent` と `UnregisterForAllModEvents`、Form の照準とキーの登録と解除が登録表に反映される。Papyrus のログに `Unbound native` は 0 件。
- SexLab の DLL: `SKYSHIM_PLUGIN_DIR` に SexLab の `SexLabUtil.dll` と、MO2 で優先される `PapyrusUtil SE` の `PapyrusUtil.dll` の写しを置いて同じ確認をした。`PLUGINS_LOADED=2 of 2`、`PLUGIN_PAPYRUS callbacks=2`、セーブとロードで co-save の領域 3 つ(`PLUGIN_COSAVE_SAVE/LOAD=PASS`)、例外なし。
- 確かめていないこと: ユーザーの MO2 での SexLab のインストールと、実際のアニメーション(表情、照準での相手の選択、フックのイベント)。AE での SexLab(構造体を読む関数を登録していない)。

**追加(同日): 自作の `.pex` への宣言**(問題 59)

- 別の PC(SKSE を入れていない)の MO2 では、上の版でもインストールできなかった。関数は登録されていたが、自作の `.pex`(配布物の `Data\Scripts`)に宣言が無く、スクリプトから呼べなかった。上の確認は、SKSE の本物の `.pex` が入ったゲームのフォルダで行っていたので、見つからなかった。
- `scripts\additions` と `scripts\*.psc` に、上の関数の宣言を加えた(`.pex` は 13 個から 25 個)。SKSE の `Game.GetCameraState` は、`Camera.GetCameraState` を呼ぶ Papyrus の関数なので、同じ形で書いた。
- コンパイルで確かめて、さらに 2 つ見つけて加えた: `Race.GetRace(editorId)`(SexLab の `sslBaseAnimation.psc`。生き物の種族の一覧)と、`ArmorAddon` の型(NiOverride のスクリプトが引数の型に使う)。`ArmorAddon` は SKSE が加えるスクリプトなので、EquipSlot と同じく、フォームの種類(ARMA = 102)に型の名前を結び付ける(ログ `ARMORADDON_TYPE register=1 typeID=102 byID=1 byName=1`)。
- 確認: `build_pex.ps1 -CheckSource` で、SexLab と FNIS のスクリプト 52 個が、自作の宣言だけでコンパイルできた。自動の確認で `Race.GetRace("NordRace")` が NordRace(0x13746)を返し、全項目が通った。新しい配布物 `dist\Skyshim-SE-1.5.97-20261008.zip`。
- `make_package.ps1`: プラグインのソースの場所の既定値を `E:\work\work_skyrim\src\SE` に直した(10-07 のフォルダの移動のあと、配布物が作れなくなっていた)。

### 10.20 powerofthree's Tweaks の内蔵(SE 1.5.97 だけ。`src\po3tweaks\`、2026-10-09)

ユーザーの指示(2026-10-09): `E:\work\work_skyrim\src\po3-Tweaks` を Skyshim に適応する。リポジトリは、コミット `c6e8ff6`(2026-08-24「Initial 1.7.99 refactor」)から GPL-3.0 になっている。ユーザーの選択で、MIT の最後のコミット `c53dc8a`(2026-07-12、版 1.16.0)を土台にし、Skyshim に内蔵した(GPL のコードは取り込んでいない。出所は `docs\PROVENANCE.md`)。

- 入っているもの: 元と同じ修正(Fixes)、調整(Tweaks)、実験的な機能(Experimental)。VR 用の 2 つのファイル(`CrosshairRefEventVR.cpp`、`RememberLockPickAngleVR.cpp`)は除いた。どれを入れるかは、元と同じ設定ファイル `Data\SKSE\Plugins\po3_Tweaks.ini`(無ければ既定値で作る。元と同じく、読んだあとで書き戻す)。Papyrus の関数 `po3_Tweaks.IsTweakInstalled` も登録する(宣言の `.pex` は、po3 Tweaks のリポジトリの `po3_Tweaks.pex` を配布物に入れる)。
- いつ入れるか: 元の `SKSEPlugin_Load` に当たる処理(中継メモリ 450 バイトの確保、Papyrus とメッセージの受け口の登録)を、プラグインの読み込みの直前に行う(`runtime.cpp` の `InstallPo3Tweaks` → `po3tweaks::Install`)。修正そのものは、元と同じく `PostLoad`、`PostPostLoad`、`DataLoaded` のメッセージで入れる(Skyshim の中の受け口 `plugins::AddInternalListener`)。`PostLoad` はプラグインの読み込みのあとに届くので、元と同じく、ほかのプラグイン(DisableFastTravel、AmmoEnchanting、hdtSMP64)の有無と、Scrambled Bugs の書き換えの有無を見て動きを変える。
- Papyrus: Skyshim の中の登録(`plugins::AddInternalPapyrus`。プラグインの登録と同じく、VM ができたときに呼ぶ)。
- 外部の `po3_Tweaks.dll`: 内蔵が有効なら読み込まない(`PLUGIN file=po3_Tweaks.dll status=skipped (built-in powerofthree's Tweaks is active)`)。
- 中継用の `po3_Tweaks.dll`: ほかの MOD(SexLab P+、ClibUtil の `editorID.hpp` を使う MOD など)は、`GetModuleHandle(L"po3_Tweaks")` と `GetProcAddress("GetFormEditorID")` で、po3 Tweaks の EditorID の記録を引く。内蔵にすると `po3_Tweaks` という名前の DLL が無くなるので、`skyshim.dll` の `GetFormEditorID` へ転送するだけの DLL(`src\po3tweaks\forwarder`、2 KB。SKSE プラグインではない)を作り、`skyshim.dll` と同じフォルダに置いて、Skyshim が読み込む(`PO3_TWEAKS forwarder loaded (...)`)。無いと、修正は入るが、ほかの MOD が EditorID を引けない(`PO3_TWEAKS forwarder not loaded ...`)。
  - 転送の表を作るには、転送先の関数を `skyshim.lib`(`skyshim.dll` の取り込み用ライブラリ)で解決できる必要がある。無いと、リンカーは `GetFormEditorID=skyshim.GetFormEditorID` を転送と見ず、「外部シンボル GetFormEditorID は未解決」で止まる(CMake で `skyshim` をリンクする)。
- ログ: `<ドキュメント>\My Games\Skyrim Special Edition\Skyshim\po3_Tweaks.log`(元は `SKSE\po3_Tweaks.log`。書式は元と同じ)。`skyshim.log` には `PO3_TWEAKS=PASS (built-in powerofthree's Tweaks 1.16.0; ...)`。メッセージの処理の中の例外は止めて、`PO3_TWEAKS exception during message <番号>: <内容>` を出す(元は止めない)。
- 止め方: ログのフォルダに `nopo3tweaks.txt`(中身は空)を置くか、環境変数 `SKYSHIM_NO_PO3_TWEAKS` を設定する(`PO3_TWEAKS=off`。`po3_Tweaks.dll` があれば、今までどおり読み込む)。個々の修正は `po3_Tweaks.ini` で切り替える。
- 対象の版: SE 用のビルド(1.5.97)だけ。元の AE 側の ID とオフセットは 1.6 用で、1.7.104 では確かめていないので、AE 用のビルドには入れていない(10.13 と同じ確かめ方が要る)。AE 用では、外部の `po3_Tweaks.dll` が今までどおり読み込まれる。
- ビルド: `vcpkg.json` に simpleini と boost-unordered を足した。`skyshim_po3tweaks`(静的ライブラリ。専用のプリコンパイル済みヘッダー `src\po3tweaks\PCH.h`)を作り、`skyshim.dll` にリンクする。`GetFormEditorID` は `/INCLUDE:GetFormEditorID` で `skyshim.dll` から公開する。

元との違い(ビルドを通すための修正と、SKSE の代わり。動作は同じ):

| 場所 | 元 | Skyshim |
|---|---|---|
| 入口(`main.cpp` → `po3tweaks.cpp`) | SKSE プラグインの `SKSEPlugin_Query`、`SKSEPlugin_Load`、`MessageHandler` | `po3tweaks::Install` と、Skyshim の中の受け口。メッセージごとの処理は同じ |
| ログ(`PCH.h` の `logger::`) | spdlog の既定のロガー | po3 Tweaks 専用のロガー(既定のロガーは、内蔵の Engine Fixes が `EngineFixes.log` に使っている) |
| 中継メモリ(`PCH.h` の `write_thunk_call`、3 ファイルの `SKSE::GetTrampoline()`) | CommonLib の共有の中継メモリ | 専用の中継メモリ(`po3tweaks::GetTrampoline`)。共有のものに `create` をもう一度呼ぶと、内蔵の Engine Fixes が確保した領域が解放されるため |
| `Experimental\ScriptSpeedup.cpp` | `SKSE::GetPapyrusInterface()->Register` | `po3tweaks::RegisterPapyrus` |
| `RE::DebugNotification`(3 ファイル) | powerof3 版の CommonLibSSE の関数 | `PCH.h` で、CommonLibSSE-NG の `RE::SendHUDMessage::ShowHUDMessage`(同じ ID 52050 の関数)を呼ぶ |
| `Fixes\UseFurnitureInCombat.cpp` | `call(qword[rax + 0x830])` | `call(ptr[rax + 0x830])`。vcpkg の Xbyak 7.28 が `qword` を受け付けない(問題 60)。できる命令は同じ `FF 90 30 08 00 00` |
| ClibUtil(`simpleINI.hpp`、`string.hpp`) | vcpkg の port(powerof3/CLibUtil) | 使う 4 つの関数だけを `clib.h` に写した(MIT)。SimpleIni は vcpkg のもの |
| `Version.h` | `cmake/Version.h.in` から作る | 1.16.0 に固定 |

確認(2026-10-09、1.5.97、ゲームのフォルダからの自動の確認 `SKYSHIM_SELFTEST`、`SKYSHIM_PLUGIN_DIR` に目標のプラグイン 6 個の DLL のフォルダ):

- `PO3_TWEAKS=PASS`、中継用の DLL を読み込み、外部の `po3_Tweaks.dll`、`EngineFixes.dll`、`BugFixesSSE.dll` は `skipped`、残りの 3 個(Actor Limit Fix、Crash Logger、Scrambled Bugs)は `loaded`。
- `po3_Tweaks.log` に、既定の設定で入る修正がすべて「Installed ...」で出た(PostLoad 15 行、PostPostLoad、Papyrus の関数の登録、DataLoaded)。Scrambled Bugs の確認は「AttachHitEffect patch not enabled or found」(Scrambled Bugs の設定による)。
- Riverwood でのゲームの開始、セーブ(co-save)、ロードまで通り、`EXCEPTION` なし。
- `skyshim.dll` の公開関数に `GetFormEditorID`、中継用の `po3_Tweaks.dll` に `GetFormEditorID (forwarded to skyshim.GetFormEditorID)` があることを `dumpbin /exports` で確かめた。
- 確かめていないこと: 個々の修正と調整の効果(ゲームの中の操作が要る)。ほかの MOD から `GetFormEditorID` を呼んだときの結果。ユーザーの MO2 からの起動。設定ファイルで既定で無効の調整を有効にしたとき。

### 10.21 Scrambled Bugs の内蔵(SE 1.5.97 だけ。`src\scrambledbugs\`、2026-10-09)

ユーザーの指示(2026-10-09): `E:\work\work_skyrim\src\SKSE64Plugins\ScrambledBugs` を Skyshim に統合する。リポジトリにはライセンスの表示が無いが、ユーザーから「作者(KernalsEgg)の許可あり」と聞いた(Bug Fixes SSE と同じ扱い。`docs\PROVENANCE.md`)。
`main` は AE 用なので、1.5.97 用の最後のコミット `1183d0b`(Scrambled Bugs 17。10.5 の注)を土台にした。

- 取り込み方: Bug Fixes SSE(10.12)と違い、書き直さずにソースをそのまま取り込んだ。Scrambled Bugs(`src\scrambledbugs\ScrambledBugs`、約 4,300 行)と、それが使う作者の共通ライブラリ `Shared`(`src\kernalsegg_shared\Shared`。このコミットの時点では約 4,500 行。Actor Limit Fix と共通なので、10.22 のときに `src\scrambledbugs\Shared` から移した)を、静的ライブラリ `skyshim_scrambledbugs` でビルドし、別の DLL `skyshim_kernalsegg.dll`(`skyshim.dll` と同じフォルダ)に入れる(10.22 の追加と問題 61。はじめは `skyshim.dll` に入れていたが、MO2 から起動すると止まった)。ゲームの構造体は `Shared` のものを使い、CommonLib は使わない。
- 名前空間: `Shared` は `SKSE`、`Skyrim`、`Relocation`、`Utility` の名前空間を自前で持っていて、CommonLib の `SKSE::SerializationInterface` などと同じ名前の関数ができる(リンクで混ざる)。このライブラリだけ、コンパイラのマクロで `SKSE=ScrambledBugsShared_SKSE` などと名前を変えている(ソースは変えない。最上位の名前空間 `SKSE`、`Skyrim`、`Relocation`、`Utility`、`Math` の 5 つ。CMakeLists.txt の `skyshim_add_kernalsegg_plugin`)。
- 内蔵のプラグイン: 元の `SKSEPlugin_Query` と `SKSEPlugin_Load` を、Skyshim の SKSE のインターフェイスにそのまま通す(`plugins::AddInternalPlugin`。DLL のプラグインより先に、DLL と同じ手順で呼ぶ)。プラグインのハンドル、co-save(識別番号、保存・読み込みの関数)、中継メモリは、DLL のときと同じ。ログには `PLUGIN file=ScrambledBugs (built-in) name=ScrambledBugs version=00000011 handle=1 status=loaded`、`PLUGINS_LOADED=<数> of <数> (built-in 1; ...)`。
- 外部の `ScrambledBugs.dll`: 内蔵が有効なら読み込まない(`PLUGIN file=ScrambledBugs.dll status=skipped (built-in Scrambled Bugs is active)`)。
- 設定: 元と同じ `Data\SKSE\Plugins\ScrambledBugs.json`。元と同じく、無ければすべての修正が無効になるので、配布物には作者の `ScrambledBugs.json`(1183d0b のもの。`src\scrambledbugs\ScrambledBugs.json`)を入れる。
- ログ: `<ドキュメント>\My Games\Skyrim Special Edition\Skyshim\ScrambledBugs.log`(元は DLL と同じ場所の `ScrambledBugs.log`)。時刻は元と同じく UTC。
- 止め方: ログのフォルダに `noscrambledbugs.txt`、または環境変数 `SKYSHIM_NO_SCRAMBLED_BUGS`(`SCRAMBLED_BUGS=off`。`ScrambledBugs.dll` があれば、今までどおり読み込む)。
- 対象の版: SE 用のビルド(1.5.97)だけ。AE 用は、作者の AE 用のソース(`main`)と 1.7.104 での確認が要る。
- ビルド: `vcpkg.json` に fmt と nlohmann-json を足した。

元との違い(変えた所には `// Skyshim:` の注記):

| 場所 | 元 | Skyshim |
|---|---|---|
| `ScrambledBugs\SourceFiles\ScrambledBugs.cpp` | 公開関数 `SKSEPlugin_Query`、`SKSEPlugin_Load` | 公開しない `ScrambledBugs_SKSEPlugin_Query`、`ScrambledBugs_SKSEPlugin_Load`(`skyshim.dll` が SKSE プラグインに見えないように)。中身は同じ |
| `ScrambledBugs\SourceFiles\ScrambledBugs.cpp` の `Settings()` | 外部から見える関数 | `static`(Actor Limit Fix も同じ名前の関数を持つため。10.22) |
| `Shared\SourceFiles\Shared\Relocation\Module.cpp` | プラグインの場所 = DLL の場所 | `<ゲームのフォルダ>\Data\SKSE\Plugins\<KERNALSEGG_PLUGIN_FILE>`(`ScrambledBugs.dll`。実在しなくてよい)。名前と設定ファイルの場所が元と同じになる |
| `Shared\SourceFiles\Shared\Utility\Log.cpp` | DLL と同じ場所の `.log` | Skyshim のログのフォルダ(`KERNALSEGG_LOG_PATH_FN` = `scrambledbugs.cpp` の `ScrambledBugsLogPath`) |
| `Shared\HeaderFiles\Shared\Utility\Log.h`、`MessageBox.h` | `fmt::format(message.stringView, ...)` | `fmt::format(fmt::runtime(message.stringView), ...)`。元は fmt 8.1.1、vcpkg の fmt 12 では書式を実行時に渡すとき `fmt::runtime` が要る(無いと `error C7595`) |

確認(2026-10-09、1.5.97、自動の確認 `SKYSHIM_SELFTEST`。作者の `ScrambledBugs.json` を一時的にゲームの `Data\SKSE\Plugins` に置き、`SKYSHIM_PLUGIN_DIR` に目標のプラグインの DLL のフォルダ):

- 内蔵の Scrambled Bugs がハンドル 1 で `loaded`、外部の `ScrambledBugs.dll` は `skipped`。`ScrambledBugs.log` に、設定の読み込み(`Initializing...` と `Initialized.`。JSON の値のとおり)。
- Riverwood でのゲームの開始、セーブ、ロードまで通り、`EXCEPTION` なし。`ScrambledBugs.log` に `Saving... Saved.` と `Loading... Loaded.`(co-save の関数が、Skyshim から呼ばれた)。
- 内蔵の po3 Tweaks の Scrambled Bugs の確認(AttachHitEffect)は「not enabled or found」(作者の JSON でこの修正が無効なため)。
- `skyshim.dll` の公開関数に `SKSEPlugin_*` が無いことを `dumpbin /exports` で確かめた。
- 確かめていないこと: 個々の修正の効果。設定で既定で無効のパッチを有効にしたとき(`attachHitEffectArt` を有効にしたときの po3 Tweaks との連携を含む)。ユーザーの MO2 からの起動。

### 10.22 Actor Limit Fix の内蔵(SE 1.5.97 だけ。`src\actorlimitfix\`、2026-10-09)

ユーザーの指示(2026-10-09): `E:\work\work_skyrim\src\SKSE64Plugins\ActorLimitFix` を Skyshim に統合する。作者は Scrambled Bugs と同じ KernalsEgg で、ライセンスの表示は無いが、ユーザーから「作者の許可あり」と聞いた。
土台は同じく 1.5.97 用のコミット `1183d0b`(Actor Limit Fix 5。約 580 行)。取り込み方は 10.21 と同じ(ソースをそのまま、内蔵のプラグインとして `plugins::AddInternalPlugin` で読み込む)。

- 働き: 顔の表情を更新する人数の上限(`morphLimit`、元は 10)、動きを更新する人数の上限(`moverLimit`、元は 128)、プレイヤーからの距離の順に並べる人の配列の大きさ(`replaceStaticArray`、64 → 512)を変える。値は元と同じ `Data\SKSE\Plugins\ActorLimitFix.json`(配布物に作者のもの = 128、256、true を入れる)。
- `Shared` はプラグインごとに別にビルドする: 元の DLL は、それぞれが `Shared` の写しを持ち、プラグインの場所、ログ、中継メモリ(`Utility::Trampoline`)、SKSE のインターフェイスの記録(`SKSE::Cache`)は、どれもプラグインごとのシングルトン。1 つにまとめると、2 つ目のプラグインの `Trampoline::Commit` が、1 つ目の書き換えまでやり直す(確定の処理が、それまでに登録された書き換えをすべて実行する)など、混ざる。そこで `Shared` のソースを、プラグインごとの静的ライブラリ(`skyshim_scrambledbugs`、`skyshim_actorlimitfix`)に、別の名前空間の接頭辞(`ScrambledBugsShared_`、`ActorLimitFixShared_`)で 2 回ビルドする(`skyshim_add_kernalsegg_plugin`)。
  - 2 つのライブラリが両方とも定義している外部の名前を `dumpbin /symbols` で比べ、Windows や DirectXMath のヘッダーの定数、CRT の関数、fmt と nlohmann-json の中身(どれも同じ定義)以外に、`Shared` の `Math` の名前空間が残っていたので、これも接頭辞の対象にした。
- 変えた所: `ActorLimitFix.cpp` の入口(`ActorLimitFix_SKSEPlugin_Query`、`ActorLimitFix_SKSEPlugin_Load`。公開しない)と `Settings()`(`static`)。Scrambled Bugs の `Settings()` も `static` にした(同じ名前の関数が 2 つになるため)。`Shared` の `Module.cpp` と `Log.cpp` は、DLL の名前とログの関数の名前を、ライブラリごとのマクロ(`KERNALSEGG_PLUGIN_FILE`、`KERNALSEGG_LOG_PATH_FN`)で受け取るようにした。
- 外部の `ActorLimitFix.dll`: 内蔵が有効なら読み込まない。止め方は `noactorlimitfix.txt`、または環境変数 `SKYSHIM_NO_ACTOR_LIMIT_FIX`。
- ログ: `Skyshim\ActorLimitFix.log`(設定の値)。`skyshim.log` には `ACTOR_LIMIT_FIX=registered (...)` と `PLUGIN file=ActorLimitFix (built-in) name=ActorLimitFix version=00000005 handle=1 status=loaded`。内蔵のプラグインは登録の順(Actor Limit Fix、Scrambled Bugs。DLL の名前の順と同じ)に読み込む。

確認(2026-10-09、1.5.97、自動の確認。作者の 2 つの JSON を一時的にゲームの `Data\SKSE\Plugins` に置き、`SKYSHIM_PLUGIN_DIR` に目標のプラグインの DLL のフォルダ):

- `PLUGINS_LOADED=3 of 3 (built-in 2; ...)`。内蔵の Actor Limit Fix がハンドル 1、Scrambled Bugs がハンドル 2 で `loaded`。外部の `ActorLimitFix.dll` と `ScrambledBugs.dll` は `skipped`。
- `ActorLimitFix.log` と `ScrambledBugs.log` が別々にでき、それぞれ自分の設定の値が出た(`Shared` のシングルトンが分かれている)。
- Riverwood でのゲームの開始、セーブ、ロードまで通り、`EXCEPTION` なし。Scrambled Bugs のセーブとロードの関数も、前と同じく呼ばれた。
- 確かめていないこと: 上限を超える人数がいる場面での効果(表情、動き)。

**追加(同日): `skyshim_kernalsegg.dll` への分離**(問題 61)

- 上の形(プラグインごとの静的ライブラリを `skyshim.dll` にリンク)では、MO2 から起動すると「ScrambledBugs.dll: Failed to open ...\version-1-5-97-0.bin」で止まった。取り込んだソースが、アドレスを DLL の静的な初期化で決める(`Addresses.h`)ので、`skyshim.dll` の読み込みの瞬間(MO2 の仮想フォルダが働く前)に Address Library を開いていた。
- 静的ライブラリ 2 つを、`skyshim.dll` と同じフォルダの別の DLL `skyshim_kernalsegg.dll` にリンクするように変えた(`src\kernalsegg_shared\skyshim_kernalsegg.cpp`、`.def` で 4 つの入口を公開)。Skyshim は、`InstallActorLimitFix` と `InstallScrambledBugs`(プラグインの読み込みの直前)でこの DLL を読み込み、入口を `plugins::AddInternalPlugin` に渡す。静的な初期化の時点が、元の DLL と同じになる。ログの場所の関数も、この DLL の側にある。
- `skyshim.log` には `ACTOR_LIMIT_FIX=registered (built-in Actor Limit Fix 5 in skyshim_kernalsegg.dll; ...)`。DLL が無いときは `ACTOR_LIMIT_FIX=FAIL (...)` / `SCRAMBLED_BUGS=FAIL (...)` で、外部の DLL があればそれを読み込む。配布物の `Skyshim\` に `skyshim_kernalsegg.dll` を入れる。
- 確認(2026-10-09、ユーザーの MO2 から起動): `ADDRESS_DB_FILE=PASS ...\skyrimSECK\...`、内蔵の 2 つがハンドル 1 と 2 で `loaded`、MOD のプラグイン 7 個と一緒に `DataLoaded` まで進み、例外なし。このときの MO2 には 2 つの JSON が無く、Actor Limit Fix は既定値(作者の JSON と同じ 128、256、true)、Scrambled Bugs はすべての修正が無効(元と同じ)だった。`ScrambledBugs.log` と `ActorLimitFix.log` に、JSON が読めない旨の `[Error]` が 1 行ずつ出る。

### 10.23 AddItemMenuSE と Enhanced Character Edit への対応: CustomMenu と SKSE の関数の追加(SE、2026-10-10)

ユーザーの報告(2026-10-10): AddItemMenuSE と Enhanced Character Edit(ECE)が動かない。原因と調べ方は問題 62。

- **CustomMenu**(`src\scaleform\custom_menu.cpp`): SKSE の `UI.OpenCustomMenu(swfPath, flags)` と同じく、`Interface\<swfPath>.swf` を「CustomMenu」という名前のメニューとして開く。同時に開けるのは 1 つ。`flags` が 0 なら、ゲームを止め、カーソルとメニューの操作を使い、ほかのメニューより手前に出す(`kPausesGame`、`kUsesCursor`、`kUsesMenuContext`、`kModal`、`kDisablePauseMenu`、`kUpdateUsesCursor`)。0 以外は、メニューのフラグとしてそのまま使う。閉じるのは `UI.CloseCustomMenu` か、swf の `skse.CloseMenu("CustomMenu")`。メインメニューが開いた時点で、作成関数の包み(10 章の `_global.skse` の注入)より先に登録する。ログ `CUSTOM_MENU=PASS registered "CustomMenu"`、開くたびに `CUSTOM_MENU open swf=<名前> loaded=<1/0>`。
- **UI**(`src\papyrus\ui_api.cpp`): `SetBool`、`GetBool`、`GetFloat`、`InvokeBoolA`、`InvokeForm`、`OpenCustomMenu`、`CloseCustomMenu`。`InvokeForm` は、フォームを ActionScript のオブジェクト(`formType`、`formId`、`name` と、SkyUI 向けの拡張データと同じ項目。`extend_data.cpp` の `FillFormData`)にして渡す。swf の `skse.ExtendForm(formId, obj)` も同じ項目を足す(以前は空の関数)。
- **フォーム**(`src\papyrus\form_api.cpp`): `Game.GetFormEx`(どの版でも)。1.5.97 だけ: `ActorBase.GetFacePreset` / `SetFacePreset`(顔のデータが無い NPC には、0 で埋めたデータを作る)、`GetHairColor` / `SetHairColor`、`ColorForm.GetColor` / `SetColor`(0xAARRGGBB)、`Game.UpdateHairColor`(プレイヤーの三人称と一人称の 3D)、`Form.SetName`、`ObjectReference.SetDisplayName`。
- **自作の `.pex`**: 宣言を足した(`.pex` は 27 個)。`UI.psc` には、SKSE の `UI.psc` にある古い名前の関数(`SetNumber`、`GetNumber`、`InvokeNumber`、`InvokeNumberA`。Float の版を呼ぶ Papyrus の関数)も入れた。ECE は `InvokeNumber` を使う。
- **確認の方法**: `SKYSHIM_SELFTEST_PAPYRUS` の確認に、上の関数(CustomMenu で UIExtensions の `listmenu.swf` を開いて閉じる、を含む)を足した。`listmenu.swf` が無いと `loaded=0` になる(メニューは開くが、中身が無い)。
  ```
  set SKYSHIM_SELFTEST=1
  set SKYSHIM_SELFTEST_PAPYRUS=1
  set SKYSHIM_SELFTEST_CELL=qasmoke
  set SKYSHIM_PLUGIN_DIR=<skee64.dll、AddItemMenuSE.dll、characterMakingExtender_64.dll を置いたフォルダ>
  build-se\skyshim_loader.exe "E:\work\work_skyrim\skyrimSE"
  ```
  `listmenu.swf` は UIExtensions の `UIExtensions.bsa` の中にある。確認のときだけ `skyrimSE\Data\Interface` に置き、終わったら消す。
- **結果**(2026-10-10): `PLUGINS_LOADED=5 of 5`(内蔵 2 個と、AddItemMenuSE、ECE、RaceMenu の `skee64.dll`)、`CUSTOM_MENU open swf=listmenu loaded=1`、80 項目がすべて PASS、セーブとロード(co-save の領域 2 つ)まで例外なし。`skee64.log` に `NetImmerse Override Enabled` と、セーブとロードの記録(`SKEE64Serialization_Save/Load`)。
- **追加(同日、問題 63)**: ユーザーの MO2 では、メニューを開けても画面に出ず、ECE の追加の項目も出なかった。`_global.skse` を入れる時点が、swf の最初のフレームより後だったため。ムービーの仮想関数の表の `SetViewScaleMode` を差し替えて、ゲームの LoadMovie の途中(最初のフレームの前)で入れるようにした(`SKSE_JS_LOAD_INJECT=PASS`)。CustomMenu の深さ・フラグ・拡大の方法も SKSE と同じ値にした。自動の確認で `SKSE_JS SendModEvent UIListMenu_LoadMenu`(一覧メニューの初期化)が出ることを確かめた。
- **ユーザーの MO2 での確認**(2026-10-11): AddItemMenu のメニューと ECE の追加の項目が出ることを確認。
- **確かめていないこと**: 実際の操作(AddItemMenu の一覧での選択とキー入力、文字入力のメニュー、ECE の編集画面での顔のプリセットと髪の色)。新しいゲームのプレイヤー(Prisoner)は髪の色のフォームを持たないので、`ColorForm` と `Game.UpdateHairColor` は自動の確認では呼ばれていない。AE(1.7.104)では、構造体を読む関数を登録していない。

### 10.24 Schlongs of Skyrim(SOS)への対応: SKSE の関数の追加(SE 1.5.97 だけ、2026-10-12)

ユーザーの報告「SOS SE の Futanari CBBE アドオンが、Skyshim では動かない(SKSE では動く)」への対応(問題 64)。SOS の DLL(`SchlongsOfSkyrim.dll`)は読み込まれていたが、SOS のスクリプトが使う SKSE の関数が足りなかった。

- **追加した関数**(`src\papyrus\skse_api.cpp`、1.5.97 だけ):
  - `NetImmerse.HasNode(ref, node, firstPerson)`: 参照の 3D(`TESObjectREFR::Get3D`)から、名前でノードを探す。SOS は、骨格に `NPC GenitalsBase [GenBase]` があるかの判定に使う。
  - `Actor.QueueNiNodeUpdate()`: CommonLib の `Actor::DoReset3D(false)`(ID 39181)。SKSE64 2.0.17 の `Actor::QueueNiNodeUpdate` のアドレス 0x693110 と同じ関数であることを、Address Library で確かめた(`tools\addrlib_lookup.ps1 -Rva 0x693110` → ID 39181 の先頭)。SKSE と同じく、キャラクター(`FormType::ActorCharacter`)だけが対象。手元の SKSE のソース(`src\SE\skse\skse64`)は AE 用なので、その中のアドレス(0x726F10)は 1.5.97 では使えない。
  - `Armor.AddSlotToMask` / `RemoveSlotFromMask`、`ArmorAddon.AddSlotToMask` / `RemoveSlotFromMask`: 部位のマスクのビットを足す、取り除く(戻り値は書き換えたあとのマスク)。
  - `Keyword.GetKeyword(editorId)`(待たずに実行): エディター ID でキーワードを探す。SKSE の `Form.HasKeywordString`(Papyrus で書かれた関数)が使う。
- **自作の `.pex`**: 新規 `scripts\NetImmerse.psc`(`HasNode` だけ)、`additions\Keyword.txt`(Keyword を対象に追加)、`Actor.txt`、`Armor.txt`(SKSE と同じ定数 `kSlotMask30`〜`kSlotMask61`)、`ArmorAddon.psc`、`Form.txt`(`HasKeywordString`)。`.pex` は 29 個。SOS の 21 個のスクリプトが、この宣言だけでコンパイルできる(`-CheckSource <SOS>\scripts\source -CheckImport <SkyUI>\source\scripts`)。宣言の不足(`kSlotMask52` と `HasKeywordString`)は、このコンパイルで見つけた。
- **確認**: `SKYSHIM_SELFTEST_PAPYRUS` に、上の関数の項目を加えた(プレイヤーの `NPC Head [Head]` があり、無い名前は無い、鉄の鎧とその最初の ArmorAddon にスロット 52 を足して戻す、鉄の鎧が `ArmorCuirass` を持つ)。
- **結果**(2026-10-12、1.5.97、`skyrimSE` からの直接の起動、qasmoke、`SKYSHIM_PLUGIN_DIR` に `SchlongsOfSkyrim.dll`): 加えた 12 項目がすべて PASS(`HasNode` は真と偽、`AddSlotToMask` で 4 → 4194308、`RemoveSlotFromMask` で 4 に戻る。ArmorAddon は 276 ⇔ 4194580、`HasKeywordString("ArmorCuirass")` は真)。失敗は `UI.GetBool` の 1 件だけで、`listmenu.swf` を置かなかったため(10.23 の確認では通っている)。SOS の DLL は読み込まれ、セーブとロード(co-save)まで例外なし。ウィンドウが非アクティブでメインループが止まった回(全項目が「no result in 10 s」)は数えていない。
- **試験の注意**: Armor や ArmorAddon の関数を `DispatchMethodCall` で呼ぶには、その型で結び付いたオブジェクトが要る。ハンドルを作るだけでも、`Game.GetFormEx` の戻り値(`TESForm*` なので Form 型のオブジェクトになる)を使っても、`not dispatched` になる。CommonLib の `PackValue` は、ポインターの静的な型でオブジェクトを作るので、`TESObjectARMO*` のまま値に詰める。
- **確かめていないこと**: ユーザーの MO2 での SOS の動作(MCM の NPC の項目、性器の装備と大きさ、服を着たときの隠れ方)。AE(1.7.104)では登録していない。

### 10.25 SKSE64 が書いた co-save のイベントの登録を読む(SE/AE、2026-10-12)

SOS の PgUp/PgDn(性器の上下)が、SKSE では動き、Skyshim では動かなかった(問題 65)。SKSE で作ったセーブの `.skse` にあるイベントの登録を、Skyshim が読み捨てていたため。

- **読む記録**(`src\events\events.cpp` の `CoreLoad`。SKSE64 の形式、版 1):
  - `MENR`(メニュー)、`KEYR`(キー)、`MCBR`(ModEvent とコールバック名): 中身の無い見出しの記録のあとに、鍵ごとの `REGS`(鍵、登録の数 4 バイト、ハンドル 8 バイト × 数。`MCBR` は各ハンドルの後ろにコールバック名)が続き、`REGE` で終わる。名前の鍵は 長さ 2 バイト + 文字(Skyshim の記録と同じ書き方)、キーの鍵は 4 バイト。
  - `CHRR`(照準): 記録の中に、登録の数 4 バイトと ハンドル × 数。
  - Skyshim が持たない種類(`CTLR` 操作、`AACT` 動作、`CAMR` カメラ、`NINU` 3D の更新)は、読み飛ばす。
  - ハンドルは、Skyshim の記録と同じく、ロード順の変化に合わせて直す(元の esp が無いものは捨てる)。
- 戻した数は `skyshim.log` に `PLUGIN_COSAVE_CORE skse_registrations=<数>` と出る(戻したものが無ければ出ない)。
- 書く形式は、これまでどおり Skyshim 専用(`SKMR` など)。確認用の環境変数 `SKYSHIM_COSAVE_SKSE_FORMAT` を付けたときだけ、SKSE64 と同じ形式で書く(読み込みの確認に使う。通常は付けない)。
- **確認**(2026-10-12、1.5.97、`skyrimSE` からの直接の起動、qasmoke):
  ```
  set SKYSHIM_SELFTEST=1
  set SKYSHIM_SELFTEST_EVENTS=1
  set SKYSHIM_COSAVE_SKSE_FORMAT=1
  set SKYSHIM_SELFTEST_CELL=qasmoke
  build-se\skyshim_loader.exe "E:\work\work_skyrim\skyrimSE"
  ```
  セーブの前にプレイヤーをメニュー(TweenMenu)・キー 48・ModEvent・照準に登録(照準を今回加えた)→ SKSE の形式でセーブ → キー 49 を足す → ロード: `PLUGIN_COSAVE_CORE skse_registrations=4`、4 つが戻り、キー 49 は消えた。できた `.skse` を読むと `MENR`/`KEYR`/`MCBR`/`CHRR` になっていた。`SKYSHIM_COSAVE_SKSE_FORMAT` なし(従来の形式)でも、同じ 4 つが戻った。
- ユーザーのセーブ(`mod_se\profiles\Default\saves\Save1_236DD888_...20261011192126...skse`、SKSE64 が作成)には、SOS のプレイヤーの Alias のキー 201・209、SkyUI・XPMSE・SexLab・OStim などの ModEvent、照準の登録が入っていた。
- **注意**: この修正の前に、SKSE で作ったセーブを Skyshim でロードしてセーブし直したものは、登録が失われたまま保存されている。SOS のキーは、MCM でキーを設定し直す(`ReRegisterKeys` が呼ばれる)と戻る。

### 10.26 プラグインへの SKSE のイベント(NiNodeUpdate と Camera)を送る(SE/AE、2026-10-12)

SOS の PgDn で性器が少ししか下に曲がらない、という報告の調査で見つけた(問題 66)。Skyshim は、プラグインが `GetEventDispatcher` で受け取るイベントの送り元のうち、ModEvent しか送っていなかった。

- **調べ方**: DataLoaded・NewGame・PostLoadGame のあとに、各送り元の受け口の数と、受け口(仮想関数の表)がある DLL の名前を `skyshim.log` に書くようにした(`PLUGIN_EVENT_SINKS` と `PLUGIN_EVENT_SINK <種類> <DLL>`)。ユーザーの DLL(CBPC、Faster HDT-SMP、RaceMenu の skee64、SOS、Accurate Penetration、JContainers、PapyrusUtil)を `SKYSHIM_PLUGIN_DIR` に置いて起動すると、`Camera hdtsmp64.dll` と `NiNodeUpdate skee64.dll` だった。CrosshairRef と Action の受け口は無かった。
- **NiNodeUpdate**(`src\plugins\plugin_host.cpp` の `Update3DModel_Hook`): SKSE は、`Actor::QueueNiNodeUpdate`(CommonLib の `DoReset3D`、ID 39181)の中の、装備の 3D の作り直し(`AIProcess::Update3DModel`、ID 38404)の呼び出しのあとで送る(手元の AE 用のソースでは 0x726F10 + 0x197)。同じ呼び出しに割り込む(1.5.97 では関数の先頭から +0x189、`PLUGIN_NINODE_UPDATE_HOOK=PASS`)。skee64 は、これを受けて、ボディのモーフやノードの変形をかけ直す。ゲーム自身が 3D を作り直すときも、Papyrus の `Actor.QueueNiNodeUpdate` からも送られる。
- **Camera**(`PollCamera`): SKSE は `TESCamera::SetState` に割り込んで、切り替えの前と後の状態を送る。Skyshim は、フレームごとにプレイヤーのカメラの状態を見て、変わっていたら送る(照準の変化と同じやり方。1 フレーム遅れる)。HDT-SMP が使う。
- 最初に送ったときだけ `PLUGIN_EVENT NiNodeUpdate first send` / `PLUGIN_EVENT Camera first send` をログに書く。
- **確認**(2026-10-12、1.5.97、`skyrimSE` からの直接の起動、qasmoke、上の DLL を読み込む、`SKYSHIM_SELFTEST_PAPYRUS=1`): 自動の確認に、カメラを一人称にして三人称に戻す手順を加えた。`PLUGIN_EVENT Camera first send (state 0 -> 9)`、`Actor.QueueNiNodeUpdate` の呼び出しで `PLUGIN_EVENT NiNodeUpdate first send (actor 00000014)`、セーブとロードまで例外なし(SexLabUtil は、設定の YAML が無いと DataLoaded で例外を投げるので、この確認では外した)。
- **まだ送らないもの**: CrosshairRef と Action(ユーザーの構成に受け口が無い)。
- SOS の曲げの動き(1 回押すごとに 1 段、押し続けても繰り返さない)は SOS の作りどおりで、SKSE と同じだった(問題 66 の「その後の調べ」)。NiNodeUpdate と Camera は、SKSE と揃えるために残す。

### 10.27 LE の MOD(SOS、ECE、SexLab、XPMSE など)が使う SKSE の関数(LE、2026-10-12)

ユーザーの報告「LE で SOS が SchlongsOfSkyrim.dll not found(Found 0)と警告する。SE と同じく ECE と SOS が動かない」への対応(問題 67)。

- **調べ方**: 有効な MOD の `.pex`(BSA の中も。LE の BSA は版 104、zlib で圧縮)の文字列表と、SKSE 1.7.3 の `Data\scripts\Source` の native 関数(バニラの `.psc` に無いもの)と、Skyshim LE の登録を突き合わせた。関数名と型名が同じ `.pex` にあるものを「使う」と見なした(同じ名前の別の関数の誤検出を減らすため)。
- **加えた関数**(`le\papyrus\skse_api.cpp`。働きは SKSE 1.7.3 と同じ):
  - SKSE: `GetPluginVersion`
  - Game: `GetModCount`、`GetModByName`、`GetModName`(読み込んだ esp/esm の配列 DataHandler +6A0 から)、`GetCameraState`(`Camera.GetCameraState` も)、`GetCurrentCrosshairRef`、`UpdateHairColor`
  - Quest: `GetQuest`、`GetID`、`GetNumAliases`、`GetNthAlias`、`GetAliasByName`。Alias: `GetName`、`GetId`
  - Race: `GetRace`、`IsRaceFlagSet`、`GetSpellCount`、`GetNthSpell`
  - Actor: `GetSpellCount`、`GetNthSpell`、`IsSwimming`、`QueueNiNodeUpdate`(0x00730EE0)、`ResetExpressionOverrides`、`SheatheWeapon`
  - ActorBase: `GetFacePreset`、`SetFacePreset`、`GetHairColor`、`SetHairColor`、`GetHeight`、`GetSpellCount`、`GetNthSpell`、`GetVoiceType`
  - ActiveMagicEffect: `GetTimeElapsed`、`GetDuration`、`GetMagnitude`
  - Armor: `AddSlotToMask`、`RemoveSlotFromMask`、`GetMaskForSlot`。ArmorAddon: `GetSlotMask`、`SetSlotMask`、`AddSlotToMask`、`RemoveSlotFromMask`。Ammo: `IsBolt`。ColorForm: `GetColor`、`SetColor`
  - FormList: `AddForms`、`ToArray`。GameData: `GetAllAmmo`
  - Input: `IsKeyPressed`、`GetNumKeysPressed`、`GetNthKeyPressed`(入力のイベントから、押されているキーを覚える)。Math: `Log`。StringUtil: `Find`、`GetNthChar`
  - ModEvent: `Create`、`PushInt`、`PushFloat`、`PushBool`、`PushString`、`PushForm`、`Send`、`Release`(作りかけの ModEvent は co-save に保存しない。SKSE は保存する)
  - NetImmerse: `HasNode`、`GetNodeScale`、`SetNodeScale`
  - ObjectReference: `GetNumItems`、`GetNthForm`、`GetContainerForms`、`GetDisplayName`
  - Weapon: `GetSkill`、`SetSkill`、`GetEquipType`。Scroll: `GetEquipType`。Book: `GetSkill`。HeadPart: `GetType`。Keyword: `GetString`、`GetKeyword`。MagicEffect: `GetSkillLevel`
  - Spell、Enchantment、Ingredient、Potion、Scroll: `GetNumEffects`、`GetNthEffectMagnitude`、`SetNthEffectMagnitude`、`GetNthEffectArea`、`GetNthEffectDuration`、`GetNthEffectMagicEffect`
  - Utility: `Create{Int,Float,Bool,String,Form,Alias}Array`、`Resize{…}Array`
  - Form、Alias、ActiveMagicEffect: キー・メニュー・ModEvent の登録(Alias と ActiveMagicEffect は新規。Form は以前から)、`SendModEvent`、`RegisterForCrosshairRef`、`RegisterForCameraState` と、それぞれの解除
- **イベント**(`le\events\events.cpp`): 照準の対象が変わると `OnCrosshairRefChange(ref)`(SKSE と同じ場所 0x00739FD0 + 0x64 の LookupREFRByHandle の呼び出しに割り込む。ログ `CROSSHAIR_HOOK=PASS`)、カメラの状態が変わると `OnPlayerCameraState(old, new)`(フレームごとに PlayerCamera の状態を見る。1 フレーム遅れる)。登録は co-save に保存する(`SKCH`、`SKCA`)。SKSE 1.7.3 が書いた `.skse` の登録(MENR、KEYR、MCBR、CHRR、CAMR)も読んで戻す(ログ `PLUGIN_COSAVE_CORE skse_registrations=<数>`)。
- **NoWait**: SKSE 1.7.3 のソースの `SetFunctionFlags` の一覧(382 個、`le\papyrus\nowait_list.inc`)と同じにした。
- **自己確認**: データの読み込みのあと、バニラのフォームで関数を試し、`skyshim.log` に `SKSE_API_CHECK PASS/FAIL` を書く(Game.GetModName/GetModByName、Race.GetRace(NordRace)、Quest.GetQuest(MQ101) と Alias、Keyword.GetKeyword、Armor のスロット、Weapon.GetSkill、Spell の効果、Ammo.IsBolt、ActorBase.GetHeight)。種族のエディター ID の位置は、このとき NordRace で探し直す(0x1D0。SKSE のヘッダーから数えた 0x1CC は違っていた)。
- **自作の `.pex`**: 宣言を加えた(32 個。新規 `GameData`、`FormList`、`Ammo`)。LE の MOD のソースのコンパイル確認:
  ```
  & .\scripts\build_pex.ps1 -Compiler "E:\work\work_skyrim\skyrimLE\Papyrus Compiler\PapyrusCompiler.exe" `
    -VanillaSource "E:\work\work_skyrim\skyrimLE\Data\Scripts\Source" -Out .\build-le\Scripts `
    -SkyUISource "E:\work\work_skyrim\papyrus_deps\SkyUI SDK\Source\Scripts" `
    -CheckSource <SOS、SexLab、XPMSE、ECE、Rape Spell、JContainers、NiOverride、PapyrusUtil、FNIS の scripts\source> `
    -CheckImport <同じフォルダと、仮の FNISCreatureVersion.psc を置いたフォルダ>
  ```
  `-CheckSource` と `-CheckImport` に配列を渡すときは、`powershell -File` ではなく、PowerShell の中で `& .\scripts\build_pex.ps1` として呼ぶ(`-File` では配列が渡らない)。残るエラーは、SKSE と関係の無い、入っていない MOD の参照だけ(ECE の `CharGen`(RaceMenu)、`GenericRaceController` の YARC、Rape Spell の SexLab Aroused)。できた `.pex` は `build-le\Scripts` と MO2 の `Skyshim LE Scripts\Scripts` に置いた。SE 用(`build-se\Scripts`)も同じ宣言で作り直した(32 個)。
- **結果**(2026-10-12、`skyrimLE` からの直接の起動): 割り込みがすべて PASS、`SKSE_API_CHECK done pass=13 fail=0`。
- **確かめていないこと**: ユーザーの MO2 での SOS(警告が出ないこと、MCM、性器の装備と PgUp/PgDn)、ECE(顔のプリセット、髪の色)、SexLab と XPMSE。アクターを使う関数(QueueNiNodeUpdate、HasNode、SetNodeScale、表情、入れ物の中身)と、照準・カメラのイベントは、ゲームの中でしか試せない。SE の Skyshim には、今回の宣言のうち LE だけで実装したもの(`SetNthEffectMagnitude`、`Weapon.GetSkill` など)の実装は無い。

## 11. 配布物の作り方(SE/AE。Skyshim と、別の DLL のまま一緒に配る SKSE プラグイン)

ユーザーの方針(2026-10-05): プラグインのソースは Skyshim に取り込まず(10.9)、別の DLL のまま一緒に配る。`scripts\make_package.ps1` が、配布物のフォルダを作る。

```
.\scripts\build_pex.ps1 -Compiler "<Creation Kit>\Papyrus Compiler\PapyrusCompiler.exe" -VanillaSource "<ゲーム>\Data\Source\Scripts" -Out ".\build-se\Scripts"
.\scripts\make_package.ps1 -Zip
```

- 出力: `dist\Skyshim-SE-1.5.97-<日付>\`(と `.zip`)。`dist\` は git の対象外。`-Edition AE` で `build-ae` と 1.7.104 用になる(そのときは `-EngineFixesDir` に AE 用の `EngineFixes.dll` があるフォルダを渡す)。
- 中身: `Skyshim\`(`skyshim_loader.exe`、`skyshim.dll`)、`Data\Scripts\`(自作の `.pex` 25 個。`build-<版>\Scripts` から。`make_package.ps1` は 25 個そろっていないと止まる)、`Data\SKSE\Plugins\`(SSE Display Tweaks の DLL と ini。SE 用には、内蔵の Engine Fixes の設定ファイル `EngineFixes.toml` と `EngineFixes_SNCT.ini`)、`licenses\`、`README.txt`。
- Bug Fixes SSE も、SE 用の `skyshim.dll` に内蔵した(2026-10-05、作者の許可を得て。10.12)。DLL は入れず、設定ファイル `BugFixesSSE.json`(作者のリポジトリの 1.5.97 用のコミット `1183d0b` のものを、`git show` で取り出す)だけを入れる。
- SSE Engine Fixes の DLL は入れない(2026-10-05 から。SE 用の `skyshim.dll` に内蔵。10.11)。設定ファイルは、Engine Fixes のリポジトリのもの(`-EngineFixesConfigDir`。既定は `E:\work\work_skyrim\src\SE\EngineFixesSkyrim64\Skyrim\Data\SKSE\Plugins`)を写す。AE 用には入れない。
- Crash Logger SSE は、普段は入れない(2026-10-05 から。クラッシュの記録は Skyshim 自身が書く。10.10)。`-WithCrashLogger` を付けると、`CrashLogger.dll` と `msdia140.dll`、GPL の文(`COPYING`)、ソースの入手先(タグ `v1.25.0`、コミット)と「求めがあればソースを提供する」旨の `CrashLogger-NOTICE.txt` が入る。
- プラグインの DLL は、ユーザーが MO2 に入れた配布物のフォルダ(`mod_se\mods\0000(CDT)...`)から写す(`-CrashLoggerDir`、`-DisplayTweaksDir` で変えられる)。ソースからビルドしたものは使わない(配布物と同じものを配る)。
- ライセンス文: Engine Fixes の `LICENSE`(MIT。`src\enginefixes\LICENSE`)、Display Tweaks の `LICENSE`(MIT。ソースのリポジトリ `E:\work\work_skyrim\src` から)、Skyshim が使う CommonLibSSE-NG の `LICENSE`(MIT)。`skyshim.dll` に静的に入っているライブラリの著作権表示は、`build-<版>\vcpkg_installed\x64-windows-static-md\share\<名前>\copyright` を `licenses\<名前>-copyright.txt` として写す(fmt、rsm-binary-io、spdlog。SE 用にはさらに safetyhook、tbb、xbyak、zycore、zydis)。
- Skyshim 自身は、配布者(ユーザー)の独自のソースで、オープンソースのライセンスは付けない(ユーザーの判断、2026-10-05)。`README.txt` にはそう書き、使っている CommonLibSSE-NG の MIT のライセンス文だけを添える。リポジトリに `LICENSE` を置いた場合は、それを `licenses\Skyshim-LICENSE.txt` として入れる。
- 入れないもの: Address Library(必須だが別途)、SkyUI、Bug Fixes SSE の DLL と、SSE Engine Fixes の DLL と Part 2(`d3dx9_42.dll`)。どちらも、SE 用は内蔵しているので要らない。
- `README.txt` には、中身と版、ライセンス、入っていないもの、MO2 での入れ方、ログの場所(クラッシュの記録 `crash-<日時>.log` を含む)、確認した範囲を書く(スクリプトが生成する)。
- `scripts\build_pex.ps1` の `-Out` は、相対パスでもよい(2026-10-05 に、作業フォルダを移す前に絶対パスへ直すようにした。それまでは、相対パスだと検証で別の場所を見て止まった)。

確認(2026-10-05、1.5.97、`dist\Skyshim-SE-1.5.97-20261005` のローダーと DLL とプラグインをそのまま使い、確認用のプラグインを足して自動の確認):
`PLUGINS_LOADED=4 of 5`(`msdia140.dll` はプラグインではない)、ゲームの開始、セーブ(co-save あり)、ロードまで通り、終了コード 0。
同じ 3 つのプラグインを、2 つずつの組(Engine Fixes と Display Tweaks、Engine Fixes と Crash Logger)、Display Tweaks だけ、でも確認した。

- 注意: 自動の確認は、まれに `coc` のあとへ進まないことがある(2026-10-04〜05 に約 12 回のうち 2 回。1.7.104 で Steam の起動直後の 1 回と、1.5.97 で配布物を初めて試した 1 回)。
  そのときは `SELFTEST state` の行が出ない(メインスレッドの処理が動いていない。メインメニューが別のダイアログで止まっていたなどが考えられるが、原因は確かめていない)。もう一度実行すると通る。
- 別の形(2026-10-05、1.7.104 で 1 回): `SELFTEST state mainMenu=0 player=1` は出たのに、セーブが行われなかった(`PLUGIN_SAVE` の行が無く、ロードも起きない)。すぐにもう一度実行すると、セーブとロードまで通った。原因は確かめていない。
- 「進まない」の原因が分かった(2026-10-05、問題 42): ゲームは、ウィンドウが非アクティブの間、メインループの更新を止める。メインスレッドに回した処理(`coc`、セーブ、ロード)が動かないまま、決まった秒数だけ待って「done」まで進んでいた。PC をほかの作業に使っていると起きる。
  いまは、各段階が実行されたことを確かめてから次へ進む(`SELFTEST step=<名前> foreground=<0|1>`)。60 秒たっても実行されなければ `SELFTEST step=<名前> NOT EXECUTED ...` を出して止め、最後の行が `SELFTEST done INCOMPLETE ...` になる。この行が出たら、確認は通っていない。ゲームのウィンドウを前面にして、もう一度実行する。
  (`foreground=0` でも最後まで進むことがある。起動してから一度もアクティブになっていないときは、止まらないらしい。未確認。)

確認(2026-10-05、内蔵の Engine Fixes に変えたあとの `dist\Skyshim-SE-1.5.97-20261005`。ローダー、DLL、`Data\SKSE\Plugins` をそのまま使った自動の確認):
`ENGINE_FIXES=PASS`、`PLUGINS_LOADED=1 of 1`(SSE Display Tweaks)、ゲームの開始、セーブ、ロードまで通り、終了コード 0。

### 10.28 隔離した試験、メモリの比較、描画の計測(SE 1.5.97、2026-12-26)

**隔離した試験**: 環境変数 `SKYSHIM_USER_DIR=<フォルダ>` を付けて起動すると、ゲームの「ドキュメント」が `<フォルダ>\Documents`、`AppData\Local` が `<フォルダ>\AppData` になる。Skyshim のログもそちらに書く。利用者のセーブ、ini、`plugins.txt` には触れない。先に `<フォルダ>\Documents\My Games\Skyrim Special Edition` に ini を置く。

- 替わるのは、ゲーム本体、Skyshim、内蔵の機能(ログ、co-save、co-save の掃除)と、`SHGetFolderPathA/W`、`SHGetKnownFolderPath` を取り込み表から呼ぶ外部のプラグイン。`GetProcAddress` などで調べるプラグインの分は替わらない。
- 背面のウィンドウでも進むように、ini の `[General]` に `bAlwaysActive=1` を書く。

- `SKYSHIM_SELFTEST` に `SKYSHIM_SELFTEST_DELETE=1` を足すと、ロードの後にそのセーブを消し、`.ess` と `.skse` の有無を記録する(`SKYSHIM_USER_DIR` を使うときだけ)。
- 試験用のゲームの `Data\Scripts` に、`build-se\Scripts` の `.pex` を入れておく。無いまま `SKYSHIM_SELFTEST_PAPYRUS` を使うと、`not dispatched` の後に落ちる。

**内蔵の Display Tweaks(既定 off)**: ログのフォルダに `displaytweaks.txt` を置くか、`SKYSHIM_DISPLAY_TWEAKS=1`。止めるのは `nodisplaytweaks.txt` / `SKYSHIM_NO_DISPLAY_TWEAKS`(こちらが優先)。設定は `SSEDisplayTweaks.ini` と `_custom.ini` を読む。

- `SKYSHIM_DISPLAY_TWEAKS_TEST`(試験用): `write`、`corrupt`、`device`(1 回目の作成)、`device2`(2 回とも。ゲームは落ちる)、`passive`、`lost`(装置を失う)は失敗や休止を起こす。`rate` は 1 秒ごとに、表示の回数、制限、待ちと Present の時間、物理の時間をログに書く。
- `tools\window_test.ps1 -GameDir <試験用のフォルダ> [-FullScreen] [-Cursor] [-AltTab]`: 動いている試験用のゲームの大きさを変え、最小化して戻し、全画面と往復させる。`-Cursor` は、カーソルの固定と解除を調べる。`-AltTab` は、前面と背面を 3 回切り替える(ほかの作業のウィンドウが一時的に背面になる)。
- `SKYSHIM_PLAYTEST=1`(`SKYSHIM_USER_DIR` を使うときだけ): ゲームの中の入力だけで、歩行、自由カメラ、地図、会話、錠前、戦闘、OSD の切り替え、セーブ、ロードを順に行い、速さをログの `PLAYTEST` の行に書いて終了する。`map,lockpick` のように段階だけも選べる(`walk`、`camera`、`map`、`dialogue`、`lockpick`、`combat`、`osd`、`save`)。`SKYSHIM_PLAYTEST_WAIT` は、`PLAYTEST outside` の後に待つ秒数(その間に `window_test.ps1` を使う)。外部の版でも動くので、比べるのに使える。メインループが止まると、30 秒で待つのをやめて `PLAYTEST done INCOMPLETE` と書く。まだ始まっていない処理は取り消すので、再開しても動かない(実行中だったものは、最後まで進む)。再開した後に新しく動くのは、入力を離して受け取りを外す処理だけ(`tests\playtest_sync_test.cpp`。実際のゲームでも、歩行のキーを押している間にメインスレッドを 40 秒あまり止めて確かめた)。

**メモリの比較**: `SKYSHIM_DUMP_MEMORY=<フォルダ>` で、メインメニューの時点のメモリを書き出す。**同じ `skyshim.dll`** で取った 2 回分を比べる(ビルドし直すと、内蔵機能の飛び先が全部ずれる)。

    python tools\patch_diff.py <version-1-5-97-0.bin> <元のフォルダ> <比べるフォルダ>

**描画の計測**: `SKYSHIM_RENDERPERF_BENCH` に場面を並べて起動すると、自動で場面に入り、測り、CSV を書いて終了する。変数の意味は `src\renderperf\renderperf.h`。変数が無ければ、割り込みは 1 つも入らない。

    set SKYSHIM_RENDERPERF_BENCH=Riverwood,14,180
    build-se\skyshim_loader.exe <ゲームのフォルダ>
    python tools\renderperf_stats.py renderperf.csv

- CSV の `main_cpu_ms` は、そのフレームでメインスレッドが使った CPU の時間(待つ間の空回りも含む)。`display_ms` は、フレームの始まりから画面に出るまで(分からないフレームは -1)。`SKYSHIM_RENDERPERF_SETTLE` は、測り始めるまでの秒数(既定 25)。
- 普通のウィンドウでは、`iVSyncPresentInterval=0` でも約 60 FPS に張り付いた(この PC の場合)。外部の SSE Display Tweaks で `EnableVSync=false`、`EnableTearing=true`、`SwapEffect=flip_discard`、`FramerateLimit=0` にすると外れる。
- ほかの重い処理が動いていると、フレームの時間が大きくばらつく。区間を短くして、交互に多く測る。

### 10.29 SKSE Menu Framework の SDK の移植(SE 1.5.97、2026-12-28)

SKSE プラグインの設定画面(Mod Control Panel)を、Skyshim が出す。使い方と、元の SDK から移すときの注意は `sdk\menuframework\README.md`。出所は `docs\PROVENANCE.md`。

**作り**

| もの | 場所 | 役目 |
| :-- | :-- | :-- |
| `skyshim_menuframework.dll` | `src\menuframework\host.cpp`、`third_party\imgui-amateras` | 画面を描く。ImGui の関数と、SDK の関数(`AddSectionItem` など)を公開する。ゲームにも CommonLib にも依存しない |
| ゲームの側 | `src\menuframework\menuframework.cpp`(`skyshim.dll` の中) | 使うプラグインを探す、割り込み、入力の振り分け、時間の停止、ぼかし |
| SDK | `sdk\menuframework` → ビルドすると `build-se\menuframework_sdk` | プラグインを作る人に渡すフォルダ |

- プラグインと画面の側は、同じ ImGui を使わなければならない。元の SDK の `imgui.dll` は 1.90.7 で、1.92.9 とは構造体の配置も関数も違うので、DLL の名前を変えて、古いプラグインが間違ってつながらないようにした。
- Skyshim は、プラグインを読み込む前に、`Data\SKSE\Plugins`(と `SKYSHIM_PLUGIN_DIR`)の DLL の取り込み表を調べる。`skyshim_menuframework.dll` を使うものが 1 つも無ければ、DLL も読み込まず、割り込みも入れない。
- プリロード(`<名前>_preload.txt`)するプラグインは、この時点より前に読み込まれるので、この SDK を使えない(プリロードには失敗し、後の普通の読み込みで入る)。
- 止める: ログのフォルダに `nomenuframework.txt`、または `SKYSHIM_NO_MENU_FRAMEWORK`。DLL は読み込むので、プラグインは動き、画面だけが出ない。AE(1.7.104)でも同じ扱い(割り込み先を確かめていない)。
- ログは `MENU_FRAMEWORK=PASS`、`off`、`FAIL` と、開閉の行。ウィンドウの配置は、ログのフォルダの `menuframework_layout.ini`。

**割り込み(1.5.97 の実行ファイルで命令を確かめた)**

| 場所 | 元の呼び出し先 | 使い方 |
| :-- | :-- | :-- |
| 75461 +0x9 | 101780(引数 `ecx=1`) | 元の処理の後に描く。Present は同じ関数の +0x34 で、Display Tweaks が使う場所とは重ならない |
| 67315 +0x7B | 67355(入力を配る) | メニューのものを列から抜いてから、元の処理を呼ぶ。呼んだ後、こちらが替えたつながりだけを元に戻す |

- 押したときに受け取った側が、離すまで受け取る(`input_filter.h`)。メニューを開く前から押していたキーは、離したことをゲームにも伝える。Esc で閉じた直後に、ゲームのメニューが開くことも無い。
- ゲームは 67315 で、機器を読む → 配る → 列を空にする、の順に動く。フレームの合間に `BSInputEventQueue` へ足した入力は、この割り込みを通る(`SKYSHIM_PLAYTEST=menu` が使う)。
- 描画の状態は `src\d3d11_saved_state.h` で保存して戻す(Display Tweaks の OSD と共用)。替えないものと、ImGui の裏方が自分で戻すもの(シザー矩形など)は保存しない。全部が元に戻ることは、`tests\d3d11_state_snapshot.h` で描画の前後の全状態を比べて確かめる。

**守っていること**

- 入力の列: 数に上限は無い(ゲームの 1 回分は 20 まで)。抜くものが無ければ、渡された列をそのまま渡す。元の処理(67355)は受け手に順に渡すだけだが、受け手(ほかの MOD)がつながりを替えることはある。配った後もこちらが書いた値のままの所だけを戻すので、受け手が替えた分は壊さない。
  - 途中で例外が出ても、`__finally` で戻してから、例外をそのまま伝える。C++ の例外でも、Windows の例外(アクセス違反など)でも動く。1.5.97 で 67315 から呼び出し元を直接たどれる範囲(メインループから起動の処理まで。ジョブと読み込み画面のスレッドは、その入口まで)には、例外を受け止める所が、起動の処理(102193)の一番外側しか無い。だから主に効くのは、ほかの MOD が外側で受け止めたとき。
- 離したことが届かなかったキー(ウィンドウの切り替えなど)は、次に押されたときに忘れる。忘れないと、ゲームには押したことだけが届き、押したままになる。
- スレッド: 67315 はメインループ、ジョブ、読み込み画面から、75461 はメインと読み込み画面から呼ばれる(実測で、入力は 8 個、表示は 2 個のスレッド)。重なっては呼ばれない(実測で、同時に中にいたのは最大 1)。67315 は、ゲーム自身も 1 つの列(520856)を鍵なしで使う。75461 は、ゲームの描画の鍵(75458、75459)の中。
- 登録と入力は、プラグインや Windows の関数を呼ぶ間、鍵を持たない。描く関数の中からも、ほかのスレッドからも登録できる。
- 登録した関数のある DLL は、終わりまで解放させない(`GET_MODULE_HANDLE_EX_FLAG_PIN`)。Skyshim は読み込みに失敗したプラグインを解放するので、これが無いと、登録した後に失敗したプラグインの関数が無効になる。
- プラグインの確認: SDK のヘッダーが、ImGui の構造体の大きさ、位置、番号、設定から作った値(`SkyshimMenuPluginAbi`)をプラグインの DLL に置く。登録のたびに画面の側の値と比べ、違うか、値が無ければ断る。理由は DLL ごとに 1 回記録する。`AddWindow` は、断ったときも、開かないウィンドウを返す。
- 時間の停止は `Main::freezeTime`(+0x16)。真偽の値なので、自分が止めたときだけ、閉じるときに戻す。ゲームの中でこれを書くのは、自由カメラの切り替え(49876。`tfc 1`)だけで、開いている間に切り替わったら、その後の値はカメラのものとみなす。
  - `UI::numPausesGame`(+0x160)は数だが、使わない。UI は 0 と 1 の境目で通知(MenuModeChangeEvent)を送る(79945、79952)ので、直接増やすと食い違い、ほかの画面を開閉したときに、スクリプトが止まったままになり得る。
  - ほかの MOD が、開いている間に `freezeTime` へ直接 `true` を書いたときは、見分けられない(閉じると動き出す)。
- 描けないとき: 描く先が無い、テクスチャを作れないなどが 1 秒続くか、装置を失うか、準備に失敗したら、メニューを閉じ、装置に作ったものを捨てる。閉じるので、入力と時間はゲームに戻る。次に開いたときに作り直す。
  - 失敗するたびに 1、2、3… 秒の間を置く。同じ装置で 5 回閉じたら、装置が作り直されるまで開かない。直って 1 分描けたら数え直す。記録は、閉じるたびに 1 行。
  - 失敗した装置は、別の装置が来るか、直るまで、参照を持って覚える。アドレスだけを覚えると、解放された後に作り直された装置が同じアドレスになったとき(試験では 5 回中 5 回)、直らない装置と間違えて、開かないままになる。ゲームが自分で装置を作るのは、メインループより前の 1 回(35548 → 75589)だけなので、起きるのは、ほかのものが装置を替えたとき。
  - ImGui の裏方は、テクスチャを作れなくても成功したことにして、後始末で落ちる。描いた後に毎回確かめ、作れなかったものを作る前に戻す(`DropBrokenTextures`)。
- 割り込みの書き込みに失敗したら、元に戻して `MENU_FRAMEWORK=off (rolled back)`。フレームごとの処理は、割り込みがそろってから加える(外せないため)。元に戻せなければ、`MENU_FRAMEWORK=FAIL` を記録して止める。

**試験**

    build-se\b.bat menuframework_test
    build-se\menuframework_test.exe third_party\SKSE-Menu-Framework-SDK-MIT\fonts <作業用のフォルダ> build-se\menuframework_example\menuframework_example.dll [画像の出力先] [見た目 0〜2]

装置の関数の失敗、同じアドレスに作り直された装置、入力の数の境目と途中の例外、登録と描画の同時実行、DLL の解放、設定の違う ImGui でビルドしたプラグイン(`menuframework_incompatible`。一緒にビルドされる)もここで確かめる。

ゲームでの確認は、10.28 の隔離した試験で、`SKYSHIM_PLUGIN_DIR=build-se\menuframework_example`、`SKYSHIM_PLAYTEST=menu`。結果は `PLAYTEST menu <時点>=PASS` の行。`1`(全部)には入らない。確かめるのは、次のこと。

- 開く前、開いている間、閉じた後の、時間の停止とキーの行き先
- 自由カメラとジャーナルを、開いている間に出し入れしたときの、時間の停止
- 開いたままのロードと、開いたままの終了

割り込みの失敗は、環境変数 `SKYSHIM_MENU_FRAMEWORK_TEST=write`(元に戻る)と `corrupt`(元に戻せない。ゲームは止まる)で起こす。`write` のときは、開くはずの段階が `FAIL (open=0 frozen=0 …)` になる。メニューが開かず、キーと時間を取らないことを、この行で見る。

**性能**(2026-12-28)

同じ場所、同じ時刻(時間の進みを止めた)、1920×1080 のウィンドウ、垂直同期とフレーム数の制限なしで、前後を 3 回ずつ動かした。数値は 中央値 / 95% / 99%(2 つのものは 中央値 / 95%)。CPU は i7-6900K。計測のコードは一時的に入れたもので、残していない。

| 項目 | 変更前(`9066f34`) | 変更後 |
| :-- | :-- | :-- |
| フレーム時間、非表示(ms) | 11.1 / 16.5 / 23.5 | 10.9 / 15.6 / 20.5 |
| フレーム時間、表示(ms) | 8.8 / 14.1 / 17.5 | 8.6 / 13.5 / 22.5 |
| フレーム時間、再表示(ms) | 8.6 / 13.1 / 17.9 | 8.3 / 12.2 / 15.8 |
| 非表示のときの負荷の合計、CPU(µs) | 2.4 / 3.6 / 4.6 | 2.9 / 4.4 / 5.4 |
| 表示のときの描画、CPU(µs) | 94 / 146 / 192 | 93 / 143 / 219 |
| 表示のときの描画、GPU(µs) | 16.4 / 20.4 | 16.4 / 21.7 |
| 状態の保存と復元(µs) | 5.9 / 8.3 | 2.7 / 3.7 |
| 入力 9 件の配送、表示(µs) | 2.0 / 3.3 | 1.4 / 2.3 |
| 入力 9 件の配送、非表示(µs) | 1.4 / 2.5 | 1.7 / 2.9 |
| 初めて開いたときに増えたメモリ(MB、3 回) | 21、18、10 | 43、13、18 |
| 開き直したときに増えたメモリ(MB、3 回) | 0、0、−2 | −6、0、0 |

- フレーム時間の差は、同じ版を繰り返したときの差より小さい。性能が良くなったとも、悪くなったとも言えない。
- 変更後の表示の 99% が大きいのは、3 回のうち 1 回で 25 ms を超えるフレームが 20 個あったため。その中でメニューが使った時間は最大 1.5 ms なので、原因はメニューの外にある。
- 非表示のときは、1 フレームに約 0.6 µs 増えた(描けるかの確認と、時間の停止の確認の分)。フレーム時間の 0.01% に満たない。
- 状態の保存と復元は、二重の保存をやめたので、半分になった。
- メモリはゲームの分も含むプロセス全体の値で、ゲームの読み込みによる増減が混じる。開き直しても増え続けない。

- ImGui の `ScaleAllSizes` は、1080p より小さい画面では、線の太さとマウスカーソルの大きさを 0 に切り捨てる(線とカーソルが消える)。`host.cpp` の `ApplyStyle` で 1 以上にしている。
