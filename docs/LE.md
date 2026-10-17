# Skyshim LE(Skyrim LE 1.9.32 用)

2026-10-06 時点の、Skyshim の Skyrim LE 版の説明。何を組み込んだか、使い方、確認できていることとできていないことをまとめる。
手順の細部と確認の記録は `docs\BUILD.md`(9 章、10.4、10.14、10.15)、出所は `docs\PROVENANCE.md` にある。

## 1. 概要

Skyshim LE は、SKSE 1.7.3 を使わずに、SkyUI などの MOD が SKSE に求める機能を Skyrim LE で提供する実行環境。

| 項目 | 内容 |
|---|---|
| 対象のゲーム | Skyrim LE 1.9.32.0.8(`TESV.exe`、32 ビット)。Steam の DRM 付き(`.bind`)と DRM 無しの両方。ほかの版では何もしない |
| ファイル | `skyshim_loader_le.exe`(ローダー)と `skyshim_le.dll`(本体)。同じフォルダに置く |
| 依存 | なし(Address Library も CommonLib も使わない。アドレスは 1.9.32.0.8 の固定値) |
| ソース | `le\` 以下 |
| ログ | `<ドキュメント>\My Games\Skyrim\Skyshim\skyshim.log`(起動のたびに書き直す) |

## 2. 組み込んだもの

### 2.1 SKSE と同じ働きをする機能

| 機能 | 内容 | ソース |
|---|---|---|
| 起動 | ローダーが `TESV.exe` を一時停止で起動し、`skyshim_le.dll` を読み込ませる。WinMain の直前に初期化する | `loader_main.cpp`、`runtime.cpp` |
| Papyrus の関数 | SKSE、Form(MOD イベント、メニュー、キーの登録)、UI、Utility(INI の読み取り)、Input、StringUtil、Math、Game、Actor(装備)、Armor、Weapon、Spell など、SkyUI が使う関数。SOS、ECE、SexLab、XPMSE などが使う関数(Quest、Race、ActorBase、Alias と ActiveMagicEffect のイベント、ModEvent、配列、照準とカメラのイベントなど。`docs\BUILD.md` の 10.27) | `papyrus\` |
| イベント | MOD イベント、メニューの開閉、キーの押下を、登録したスクリプトに送る | `events\` |
| `_global.skse` | SWF ごとに `skse` オブジェクト(版、`plugins`、`SendModEvent`、`OpenMenu`、`ExtendData`、`StartRemapMode` など)を作る | `scaleform\inject.cpp` |
| 一覧の拡張データ | インベントリー、魔法、お気に入り、制作などの一覧の項目に、SKSE と同じ追加の情報を付ける | `scaleform\extend_data.cpp` |
| 翻訳 | `Interface\Translations\<プラグイン>_<言語>.txt` を読み込む | `translation.cpp` |
| SKSE プラグインの読み込み | `Data\SKSE\Plugins` の DLL に `SKSEPlugin_Query` と `SKSEPlugin_Load` を呼ぶ。SKSE 1.7.3 と同じ 5 種類の機能と、同じ場所からのメッセージを渡す | `plugins\` |
| SKSE のメモリーの設定 | `Data\SKSE\SKSE.ini` の `[Memory]` の `DefaultHeapInitialAllocMB`(上限 1280)と `ScrapHeapSizeMB`(上限 512)を、ゲームのメモリーの初期化の前に反映する(SKSE 1.7.3 と同じ) | `preload.cpp` |

### 2.2 内蔵した SKSE プラグイン(2026-10-06)

外部の DLL を置かなくても、同じ働きをする。同じものの外部の DLL があっても、内蔵が有効なら読み込まない(二重に入れないため)。

| 元のプラグイン | 内蔵の内容 | 外部の DLL の扱い | ソース |
|---|---|---|---|
| SKSE Plugin Preloader(meh321、mod 75795) | ゲームの初期化の前(C ランタイムの初期化中の `GetCommandLineA` の最初の呼び出し)に、`Data\SKSE\Plugins` の「`<名前>_preload.txt`」がある `<名前>.dll` を読み込む。元のプリローダーと同じ時点 | ゲームのフォルダに `d3dx9_42.dll`(プリローダー)があれば、Skyshim はプリロードせず、そちらに任せる | `preload.cpp`(自作) |
| Crash Fixes v12(meh321、mod 72725) | 元のソースを取り込み、全部の修正を入れる。初期化前に入れる修正(`UseOSAllocators` など)はプリロードの時点、残りは SKSE がプラグインを読み込む時点 | `CrashFixPlugin.dll` は読み込まない | `crashfixes\`(元のヘッダーはそのまま、`crashfixes.cpp` が元の `main.cpp` の代わり) |
| Load Game CTD Fix(mod 85443) | セーブのロードの開始で、`SetProcessAffinityMask` でプロセスを 1 つの CPU コア(普通は `0x00000001`)に固定し、ロード画面(`Loading Menu`)が閉じたら元に戻す。複数のスレッドによる読み込みの順序の競合(Foot IK など)を、ロードの間だけ避ける | `LoadGameFix.dll` は読み込まない | `loadgamefix.cpp`(自作) |
| Bug Fixes v1(meh321、mod 76747) | 元のソースを取り込み、設定で有効な修正を入れる(パークの二重の適用、縦の視点の感度、口の動きのずれ、スロータイムのカメラ。物理の FPS の上限は既定で無効) | `BugFixPlugin.dll` は読み込まない | `bugfixes\`(元のヘッダーはそのまま、`bugfixes.cpp` が元の `main.cpp` の代わり) |
| Animation Limit Crash Fix(Animation Loading Fix 1.1.0、mod 98204 のソース) | アニメーションの数を符号なしで読む修正(数の上限によるクラッシュ)と、プレイヤーのアニメーションを先に読み込ませる修正 | `AnimationLoadingFix.dll` は読み込まない | `animfix.cpp`(元の書き換えを書き直したもの) |

Crash Fixes の補足:

- 設定は元と同じ `Data\SKSE\Plugins\CrashFixPlugin.ini`(`[Patch]`)。ファイルに無い項目は、配布物(v12 Beta 4)の `CrashFixPlugin.ini` の値を使う。元のプラグインは、ファイルが無いと何もしなかった。
- 既定で有効なのは 40 項目(`StrCmp`、`MissingNode`、`NullActorBaseForm` など)。`UseOSAllocators`、`CustomMemoryBlock`、`HighFrequencyOSTimer`、`RecordCrashInfo` などは既定では無効。
- 元と同じく、メッセージボックスの文を `Data\SKSE\Plugins\CrashFixPluginLog.txt` にも書く。
- ゲームのフォルダのプリローダー(`d3dx9_42.dll`)と、外部の `CrashFixPlugin.dll` と `CrashFixPlugin_preload.txt` が揃っている構成では、内蔵を止めて外部の DLL に任せる。

Bug Fixes の補足:

- 設定は元と同じ `Data\SKSE\Plugins\BugFixPlugin.ini`(`[Patch]`)。ファイルに無い項目は、配布物の `BugFixPlugin.ini` の値を使う(`FixPerkDoubleApply`、`FixVerticalLookSensitivity`、`FixLipSync`、`FixSlowtimeCamera` は 1、`CapHavokFPS` は 0)。
- 元のソースに無かった `plugin_header.h`(割り込みのマクロなど)は自作した。

Animation Limit Crash Fix の補足:

- 渡された `main.cpp` は Animation Loading Fix 1.1.0 のもので、1.1.0 で Animation Limit Crash Fix と同じ修正(0x00BE6CB7 の movsx を movzx に)が加わっている。読み込みの順序の修正も含めて入れた。
- 元は SKSE と別のプラグインの枠組みに依存するので、ソースは取り込まず、同じ書き換えを書き直した。書き換える前に、その場所の値が想定どおりかを確かめる。

Load Game CTD Fix の補足:

- 固定するのはセーブのロードだけ。ドアの移動などのロード画面では固定しない。
- ロードが終わった時点でロード画面が開いていなければ(ロードの失敗など)、その場で元に戻す(1 コアのまま残らないようにするため)。
- 戻すときは、ロードの前のプロセスのマスクを書く。ゲームがスレッドごとに付けたマスクがあれば、それは失われる。

## 3. 使い方

### 3.1 MO2 から起動する

MO2 のインスタンス「Skyrim LE」に、実行ファイルを登録する。

- Binary: `skyshim_loader_le.exe`
- Start in: ゲームのフォルダ(例: `E:\work\work_skyrim\skyrimLE`)
- 引数: なし

SkyUI を使うときは、Skyshim の `.pex`(`build-le\Scripts\*.pex`。`docs\BUILD.md` の 9.2)を入れた MOD を、SkyUI より下(優先)にして有効にする。

### 3.2 直接起動する

```
cd /d <ゲームのフォルダ>
<Skyshim のフォルダ>\skyshim_loader_le.exe
```

### 3.3 不要になるファイル

内蔵したので、次のファイルは無くてよい。

- `CrashFixPlugin.dll`、`CrashFixPlugin_preload.txt`(`CrashFixPlugin.ini` は、設定を変えるなら残す)
- `LoadGameFix.dll`
- `BugFixPlugin.dll`(`BugFixPlugin.ini` は、設定を変えるなら残す)
- Animation Loading Fix / Animation Limit Crash Fix の DLL
- ゲームのフォルダの `d3dx9_42.dll`(プリローダー)。ただし、置いたままでも動く(そのときは、プリロードはそちらが行う)

## 4. 止め方(切り分け用)

ログのフォルダ(`<ドキュメント>\My Games\Skyrim\Skyshim\`)に空のファイルを置くか、環境変数を設定する。

| ファイル / 環境変数 | 働き |
|---|---|
| `nocrashfixes.txt` / `SKYSHIM_NO_CRASH_FIXES` | 内蔵の Crash Fixes を止める(外部の `CrashFixPlugin.dll` があれば読み込む) |
| `noloadgamefix.txt` / `SKYSHIM_NO_LOAD_GAME_FIX` | 内蔵の Load Game CTD Fix を止める(外部の `LoadGameFix.dll` があれば読み込む) |
| `nobugfixes.txt` / `SKYSHIM_NO_BUG_FIXES` | 内蔵の Bug Fixes を止める(外部の `BugFixPlugin.dll` があれば読み込む) |
| `noanimfix.txt` / `SKYSHIM_NO_ANIM_FIX` | 内蔵の Animation Limit Crash Fix(Animation Loading Fix)を止める |
| `noplugins.txt` / `SKYSHIM_NO_PLUGINS` | 外部の SKSE プラグイン、Crash Fixes、プリロードを止める(メモリーの設定、Bug Fixes、Animation Limit Crash Fix、Load Game CTD Fix は動く) |
| `diag.txt` / `SKYSHIM_DIAG` | 診断の行を出す |
| `SKYSHIM_PLUGIN_DIR` | 追加でプラグインを探すフォルダ(MO2 を使わない確認用) |

## 5. ログで確かめる行

`skyshim.log` に、次の行が出ていれば、組み込んだ機能が入っている。

| 行 | 意味 |
|---|---|
| `IAT_HOOK ... GetCommandLineA=1` | プリロードの時点の割り込みが入った |
| `SKSE_MEMORY=PASS default heap=768MB ...` | `SKSE.ini` のメモリーの設定を反映した(設定が無ければ `SKSE_MEMORY=vanilla`) |
| `CRASH_FIXES_PRELOAD=PASS (game initialized=0) applied: ...` | Crash Fixes の初期化前の修正(有効なものの名前) |
| `CRASH_FIXES=PASS (40 options) applied: ...` | Crash Fixes の残りの修正 |
| `BUG_FIXES=PASS (built-in Bug Fixes v1) applied: ...` | Bug Fixes の修正(有効なものの名前) |
| `ANIM_FIX=PASS (... limit=1 loading=1)` | Animation Limit Crash Fix の 2 つの修正が入った(`FAIL` なら、書き換え先の値が想定と違った) |
| `ANIM_FIX waited ... ms for the player's animations` | 読み込みの順序の修正で、プレイヤーの分を待った |
| `PLUGIN_PRELOAD file=... status=loaded` | プリロードした DLL(`d3dx9_42.dll` があるときは `PLUGIN_PRELOAD=skipped`) |
| `LOAD_GAME_FIX=on` | Load Game CTD Fix が有効 |
| `LOAD_GAME_FIX pinned to 00000001 (was ...)` | セーブのロードの開始で 1 コアに固定した |
| `LOAD_GAME_FIX post load (ok=1, Loading Menu open=1)` | ロードが終わった。ロード画面が開いたままなら、閉じるまで固定を続ける |
| `LOAD_GAME_FIX restored ... (Loading Menu closed)` | 元のマスクに戻した |
| `PLUGIN file=CrashFixPlugin.dll status=skipped (...)` | 外部の DLL を、内蔵があるため読み込まなかった |

## 6. 確認の状態(2026-10-06)

確認できたこと(ゲームのフォルダから直接起動。外部のプラグインなし):

- 組み込んだ機能の行(5 章)がすべて出て、メインメニューのデータの読み込みまで進み、ゲームは応答していた。
- `UseOSAllocators=1`、`OverwriteArrayAllocator=1`、`HighFrequencyOSTimer=1` を有効にしても、メインメニューまで進んだ。
- Bug Fixes と Animation Limit Crash Fix: `BUG_FIXES=PASS`(4 項目)、`ANIM_FIX=PASS` のあとメインメニューまで進み、動いているゲームのメモリを読んで、全部の書き換え先が想定どおりに変わっていることを確かめた(`docs\BUILD.md` の 10.15)。
- SkyUI(LE 版)と Skyshim の `.pex` での起動と動作は、ユーザーが 2026-10-03 に確認した(内蔵の追加の前)。

確認できていないこと:

- (確認ずみ)セーブのロードでの 1 コアへの固定と解除は、2026-10-07 にユーザーの MO2 で確認した(`LOAD_GAME_FIX pinned to 00000001 (was 0000FFFF)` → `post load (ok=1, Loading Menu open=1)` → `restored 0000FFFF (Loading Menu closed)`。ロードの処理が終わった時点では、ロード画面はまだ開いている)。
- Crash Fixes、Bug Fixes、Animation Limit Crash Fix の各修正の効果。
- `d3dx9_42.dll` が無い構成での、Skyshim 自身のプリロード(確認に使ったゲームのフォルダには置いてあるため)。
- セーブへの保存(co-save、`.skse`)は、2026-10-07 に実装した(`docs\BUILD.md` の 10.17)。割り込みの設置までは確認ずみ。ゲームの中でのセーブ・ロードでの動作は未確認。

注意:

- `UseOSAllocators=1` のとき、`enblocal.ini` の `ReduceSystemMemoryUsage` が `false` だと、Crash Fixes が警告のメッセージボックスを出し、閉じるまで起動が止まる。元のプラグインと同じ動作で、`CrashFixPlugin.ini` の `WarnBadENB=0` で出なくなる。
- ゲームの終了時に、`skyshim.log` に `EXCEPTION code=C0000005 addr=0055E05F` が出ることがある(`docs\PROBLEMS.md` の問題 38。原因は未確定。遊んでいる間には影響しない)。

## 7. 目標のプラグインの状態

| プラグイン | 状態 |
|---|---|
| SKSE Plugin Preloader | 内蔵(2.2) |
| Crash Fixes v12 | 内蔵(2.2) |
| Load Game CTD Fix | 内蔵(2.2) |
| Bug Fixes v1 | 内蔵(2.2) |
| Animation Limit Crash Fix LE | 内蔵(2.2。Animation Loading Fix 1.1.0 のソースから) |
| Hyperion Suite V5 | 同じ働きを内蔵(2026-10-07。`CrashFixPlugin.ini` の `Allocator=1`(TBB)/`2`(mimalloc)。`docs\BUILD.md` の 10.16)。配布物は手元に無い |

## 8. 出所とライセンス

| もの | 扱い |
|---|---|
| Skyshim LE 自身 | 配布者の独自のソース |
| Crash Fixes v12(meh321) | ソースを `le\crashfixes\src` に元のまま取り込んだ。ソースにライセンスの表示は無い。**配布する前に、作者の許可を確認すること** |
| Bug Fixes v1(meh321) | ソースを `le\bugfixes\src` に元のまま取り込んだ(`plugin_header.h` だけ自作)。ソースにライセンスの表示は無い。**配布する前に、作者の許可を確認すること** |
| Animation Loading Fix 1.1.0 | ソースは書き換え先と流れの参照に使い、`le\animfix.cpp` に書き直した。ソースにライセンスの表示は無い |
| SKSE Plugin Preloader(meh321) | ソースは動作の確認だけに使い、コードは写していない |
| Load Game CTD Fix | ソースは無い。指定された作り(ロードの間だけ 1 コアに固定)で自作した |
| SKSE 1.7.3 | 固定アドレス、構造体の配置、手順の参照だけ。コードは写していない |
