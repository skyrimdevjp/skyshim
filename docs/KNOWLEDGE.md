# Skyshim 知見まとめ(2026-10-05 時点)

これまでの作業(会話の履歴と、`STATUS.md`、`docs\BUILD.md`、`docs\PROBLEMS.md`、`docs\PROVENANCE.md`)から、いま分かっていることを 1 つにまとめたもの。
細かい手順や経過は各文書にあり、ここでは「いまどうなっているか」「何が残っているか」「何を確かめていないか」を優先して書く。
同じ内容を `E:\work\work_skyrim\独自SKSE\知見まとめ.md` にも置く。

---

## 1. 何を作っているか

- **Skyshim**: SKSE を使わずに、SkyUI と SKSE プラグインを動かすための実行環境。ユーザーの独自のソース(オープンソースのライセンスは付けない)。
- 対象のゲーム: Skyrim SE **1.5.97**、AE **1.7.104**(Steam 版)、LE **1.9.32**(32 ビット)。それ以外の版では止まる(`STOP: UNSUPPORTED_RUNTIME`)。
- 目標(2026-10-03 にユーザーが決めた範囲): 「SKSE の完全互換」ではなく、次のプラグインが動くところまで。
  - SE: Address Library、SSE Engine Fixes、Bug Fixes SSE、powerofthree's Tweaks、Scrambled Bugs、SSE Display Tweaks、Animation Queue Fix、Actor Limit Fix、Crash Logger
  - LE: SKSE Plugin Preloader、Crash Fixes v12、Bug Fixes、Load Game CTD Fix、Animation Limit Crash Fix LE、Hyperion Suite V5
- 2026-10-05 にユーザーの指示で方針が進んだ: Crash Logger、Engine Fixes、Bug Fixes SSE は、同等の機能を **Skyshim に内蔵**する(別の DLL を要らなくする)。

## 2. 現在の状態(版ごと)

| 機能 | SE 1.5.97 | AE 1.7.104 | LE 1.9.32 |
|---|---|---|---|
| SkyUI が動く(MCM、インベントリ、お気に入り、魔法、クラフト、マップなど) | ユーザーが画面で確認 | ユーザーが画面で確認 | ユーザーが「起動と動作を確認」(どの画面かの内訳は聞いていない) |
| SKSE プラグインの読み込み | 実装。目標のプラグインで確認 | 実装。確認用のプラグインだけで確認 | 実装。確認用のプラグインだけで確認 |
| プリロード(`<名前>_preload.txt` と `Initialize`) | 実装・確認 | 実装・確認(確認用のプラグイン) | 実装(2026-10-06。`LoadLibrary` だけ。ゲームのフォルダに `d3dx9_42.dll` があればそちらに任せる。`docs\LE.md`) |
| SKSE と同じ時点のメッセージ(9 種類) | 実装・確認 | 実装・確認(確認用のプラグイン) | 実装。セーブ・ロード・ニューゲーム・削除は、ゲームの中では未確認 |
| co-save(`.skse`) | 実装・確認 | 実装・確認(確認用のプラグイン) | 実装(2026-10-07。割り込みの設置まで確認。セーブ・ロードは未確認。`docs\BUILD.md` の 10.17) |
| クラッシュの記録(`crash-<日時>.log`) | 内蔵・確認 | 内蔵・確認 | 無し(`skyshim.log` の 1 行の記録だけ) |
| SSE Engine Fixes 7.0.20 の内蔵 | 全部(メモリ 5、パッチ 14、修正 39) | **一部だけ**(メモリ 4、パッチ 6、修正 18。27 個は止めている) | 無し |
| Bug Fixes SSE の内蔵 | 4 つとも | 4 つとも | 無し |
| 配布物(`scripts\make_package.ps1`) | 作成・確認ずみ | スクリプトは対応。作っていない・試していない | 無し |
| ビルド | 通る | 通る | 通る |

## 3. 目標のプラグインごとの状態

### SE(1.5.97)

| プラグイン | 状態 |
|---|---|
| Address Library | データだけ(プラグインではない)。Skyshim も各プラグインも使う。必須 |
| SSE Engine Fixes 7.0.20 | **内蔵**(`src\enginefixes`)。外部の `EngineFixes.dll` は読み飛ばす。外部の DLL のままでも動く(内蔵を止めたとき) |
| Bug Fixes SSE 6 | **内蔵**(`src\bugfixes`。作者の許可を得た、とユーザーから聞いた)。外部の `BugFixesSSE.dll` は読み飛ばす |
| Crash Logger 1.25.0 | 同等の記録を**内蔵**(`src\crash`。GPL のコードは写していない)。外部の DLL を入れても動く |
| powerofthree's Tweaks 1.15.1 | 外部の DLL で動く(ソースからビルドしたもので、開始・セーブ・ロードまで確認)。2026-10-09 に、MIT の最後の版(1.16.0、コミット `c53dc8a`)を SE 用(1.5.97)に**内蔵**した(`src\po3tweaks`。`docs\BUILD.md` の 10.20)。外部の `po3_Tweaks.dll` は読み飛ばし、`GetFormEditorID` は中継用の `po3_Tweaks.dll` で引ける。1.17 以降は GPL なので取り込まない |
| Papyrus VM 調整(自作) | 2026-12-21 に `src\papyrusvm\` を**内蔵**(PapyrusTweaks の GPL ソースは使わない。同種 MOD の説明を参考に RV A を当てたパッチ)。設定 `SkyshimPapyrus.ini`。外部 `PapyrusTweaks.dll` は読み飛ばす。GPL 取り込み版はブランチ `integrate/papyrustweaks-gpl` のみ |
| Scrambled Bugs 17 | 外部の DLL で動く(同上。co-save の関数が呼ばれることも確認)。2026-10-09 に、SE 用(1.5.97)に**内蔵**した(`src\scrambledbugs`。作者の許可あり、とユーザーから聞いた。`docs\BUILD.md` の 10.21)。内蔵のプラグインとして Skyshim の SKSE のインターフェイスを通すので、co-save も同じ。外部の `ScrambledBugs.dll` は読み飛ばす |
| Actor Limit Fix 5 | 外部の DLL で動く(同上)。2026-10-09 に、SE 用(1.5.97)に**内蔵**した(`src\actorlimitfix`。作者の許可あり、とユーザーから聞いた。`docs\BUILD.md` の 10.22)。Scrambled Bugs と同じ形で、`Shared` はプラグインごとに別にビルドする。外部の `ActorLimitFix.dll` は読み飛ばす |
| SSE Display Tweaks 0.5.25 | 外部の DLL で動く(配布物の DLL。ユーザーの MO2 と自動の確認)。ソースはビルドできない(土台の `sse-build-resources` が手に入らない) |
| Animation Queue Fix 1.0.2 | 外部の DLL で動く(ユーザーの MO2 の MOD にあった。2026-10-05 夜、Riverwood + ほかのプラグインと一緒に確認)。2026-10-07 に、同じ働きを Skyshim に内蔵した(自作。`docs\BUILD.md` の 10.18)。有効なときは外部の DLL を読み込まない |

### LE(1.9.32)

- 2026-10-06: SKSE Plugin Preloader、Crash Fixes v12、Load Game CTD Fix の 3 つを、Skyshim LE に内蔵した(`docs\BUILD.md` の 10.14)。起動してメインメニューまで進むことを確認。セーブのロードでの Load Game CTD Fix の 1 コアへの固定と解除は、2026-10-07 に確認。各修正の効果は未確認。
- 2026-10-06: Bug Fixes v1 と Animation Limit Crash Fix(Animation Loading Fix 1.1.0 のソースから)も内蔵した(`docs\BUILD.md` の 10.15)。書き換えが入ったことは、ゲームのメモリを読んで確認。効果は未確認。
- 2026-10-07: Hyperion Suite V5(ゲームのヒープの割り当ての差し替え)と同じ働きを、内蔵の Crash Fixes の `UseOSAllocators` の上に作った(TBB と mimalloc を選べる。`docs\BUILD.md` の 10.16)。メインメニューまでの起動は確認、ゲームの中の安定性は未確認。

## 4. 残っている問題(未解決のもの、すべて)

番号は `docs\PROBLEMS.md` のもの。

### 4.1 原因が分かっていない・直っていない

| 問題 | 内容 | 状態 |
|---|---|---|
| 問題 21 | セーブのロードの直後に、ゲーム本体の中でクラッシュ(`TESObjectREFR::GetObstacle`、ロード後の古い参照) | 原因は未特定。再発したら、クラッシュの記録の経路を見る |
| 問題 38 | LE で、ゲームを終了すると `EXCEPTION code=C0000005 addr=0055E05F`(`TESIdleForm` のデストラクター)。終了コードが `0xC0000005` になる | 原因は未確定。SkyUI なしでも出る。Skyshim なしでも出るかは切り分けていない(割り込みを設置しない起動の方法が要る)。遊んでいる間の動作には影響しない |
| 問題 45 | 1.7.104 で、Engine Fixes の DoublePerkApply がロードのあとで落ちる。CommonLibSSE-NG の AE 用の構造体の配置が、1.7.104 と合わない | 対処として、構造体のメンバーを読む修正 26 個と RenderPassCache(問題 47)の **計 27 個を 1.7.104 では入れていない**。1 つずつ配置を確かめる作業が残っている(4.3) |
| (番号なし) | 1.7.104 で、自動の確認のセーブの要求が行われないことがある(4 回のうち 2 回。`SELFTEST state` は出るのに `PLUGIN_SAVE` が出ない) | 原因は未確認。Skyshim の変更が原因とは言えていない |
| (番号なし) | 1.7.104 で、ロード後の終了時に、ゲーム自身の終了処理(`exit` → 静的なオブジェクトの後始末 → 顔のモデルの解放)でアクセス違反が出た(`SkyrimSE.exe+0x435DBE`、ほか 1 回) | 経路に Skyshim のコードは無い。内蔵の Engine Fixes の SafeExit が入っていれば、この終了処理を通らないので出ない。Engine Fixes を止めると、また出るはず |
| 問題 43 | 自動の確認の最中に、ゲームのコードの中でアクセス違反(メッシュの複製、テクスチャの読み込みの失敗) | **この PC のメモリ不足**(コミットの残りが 0)と測って確かめた。最初の 1 回だけは記録が無く断定できない。内蔵の Engine Fixes のメモリの割り当てが、使用量を増やしている可能性は調べていない(4.4) |
| 問題 42 | 自動の確認が、何もせずに「done」まで進むことがある | 原因は、ゲームのウィンドウが非アクティブだとメインループが止まること。いまは検出して `SELFTEST done INCOMPLETE` で終わる。ただし「`foreground=0` でも最後まで進む回がある」理由は未確認。検出するだけで、背面でも確実に通す方法は無い |

### 4.2 作っていない・省いている(設計上の残り)

- `skse` オブジェクトの注入が、SKSE より遅い(メニューの作成のあと)。作成中の `skse.*` の呼び出しは、別の手段で補っている。根本の対策(SKSE と同じ `BSScaleformManager::LoadMovie` での注入)は、していない。
- 付呪(`EnchantConstructMenu`)の拡張データは未対応。`ExtendForm`、`GetPluginVersion` は未実装(現行の SkyUI は使わない)。
- `EquipItemById` は、SKSE の二刀流の場合分けを省いた簡略版(SE も LE も)。
- ゲームパッドのボタンによるキー割り当ては未対応。
- LE: `skse.ExtendForm`、`RequestActorValues`、クリップボード、`GetPlayerSex` は、呼ばれたことを記録するだけ。
- プラグインに渡す機能の未実装(`docs\BUILD.md` の 10.3):
  - Object(SKSE 内部のオブジェクト)は未実装(0 で埋めた領域を返す。使うプラグインは落ちる)。
  - イベントの送り元は、MOD イベントだけ送る。カメラ、照準の対象、アクターの動作、NiNode の更新は、登録を受けるだけで送らない。
  - Scaleform の `RegisterForInventory` は、登録を受けるだけで呼ばない。
  - co-save の `SetFormDeleteCallback` は、登録を受けるだけで呼ばない。
  - `SKSEPlugin_Preload` は呼ばない。
  - co-save を書く・読む時点が、SKSE64 と少し違う(SKSE64 はセーブ・ロードの途中、Skyshim は処理が戻った直後)。
- LE の co-save は 2026-10-07 に実装(SKSE 1.7.3 と同じ時点と形式)。ゲームの中でのセーブ・ロードは未確認。
- Papyrus の関数は、SkyUI が使う分だけ(SKSE の全部ではない。目標の範囲の外)。

### 4.3 AE(1.7.104)の Engine Fixes で止めている 27 個

`skyshim.log` の `ENGINE_FIXES held back on 1.7.104 (...)` に出る。`src\enginefixes\enginefixes.cpp` の `HoldBackUnverified` の一覧。

- 修正(21): ArcheryDownwardAiming、BGSKeywordFormLoadCrash、BSLightingShaderForceAlphaTest、BSLightingShaderPropertyShadowMap、CalendarSkipping、CellInit、ClimateLoad、ConjurationEnchantAbsorbs、DoublePerkApply、ESLCELLLoadBug、GetKeywordItemCount、MusicOverlap、NiControllerNoTarget、NullProcessCrash、PerkFragmentIsRunning、PrecomputedPaths、RemovedSpellBook、SavedHavokDataLoadInit、TextureLoadCrash、TorchLandscape、WeaponBlockScaling
- パッチ(4): DisableSnowFlag、FormCaching、SaveAddedSoundCategories、TreeLodReferenceCaching
- 警告(1): 参照ハンドルの数の警告
- メモリ(1): RenderPassCache(2026-10-05 夜に追加。Riverwood で描画の中で落ちた。問題 47)
- 止めている理由: 書き換え先の命令は 1.7.104 で確かめてあるが、C++ の側で CommonLib の構造体(Actor、PlayerCharacter、TESDataHandler、TESFile、描画まわりなど)のメンバーを読む。その配置を 1.7.104 で確かめていない。落ちると分かっているのは DoublePerkApply だけで、ほかは「確かめていないので入れない」。実際には動くものも多いはず。
- 外すやり方: 修正ごとに、その修正が読むメンバーの位置を、1.7.104 のゲーム自身のコード(同じメンバーを読む関数の逆アセンブル)と突き合わせる。合っていれば一覧から外す。合わなければ、位置を直すか、その版用の読み方を足す。

### 4.4 環境の問題(この PC)

- **メモリ**: ページファイルが無く、ほかのアプリ(エディタ、開発環境、ブラウザなど)が約 125 GB を確保していて、コミットの残りが 3〜4.5 GB しかない。
  - 1.7.104 は、メインメニューだけで約 2.3 GB、小さいセルで約 2.8 GB を確保する。1.5.97 に内蔵 2 つとプラグイン 4 個で Riverwood に入ると、約 3.6 GB を確保し、残りが 0 になって落ちた。
  - 影響: 広いセル(Riverwood)での自動の確認が、いまはできない。ユーザーが遊んで確認するときも、同じ理由で落ちうる。
  - ビルドも同じ理由で止まる(問題 41)。`cmake --build <フォルダ> -j 2` なら通る。
- **ウィンドウのフォーカス**: ユーザーがこの PC で別の作業をしていると、ゲームのウィンドウが非アクティブになり、自動の確認が進まない(問題 42)。

## 5. 確認できていないこと(すべて)

### 5.1 SE(1.5.97)

- 内蔵の Engine Fixes: 個々の修正が実際に効いているか(「入った」というログと、起動・開始・セーブ・ロードだけ)。入れた修正の一覧が、配布物の `EngineFixes.dll` のログと同じことは確認した。
- 内蔵の Bug Fixes SSE: 修正の効果そのもの(魔法効果の条件の更新、移動速度の更新、売買での話術の経験値)。書き換えた命令列が、配布物の `BugFixesSSE.dll` 6 が書くものと同じことは確認した。
- 内蔵の 2 つを入れた状態での、**ユーザーの MO2 からの起動**と、長時間のプレイ。
- 最後の変更(AE 対応のための共通部分の変更)のあとの、広いセル + 目標のプラグインでの自動の確認(メモリ不足でやり直せていない。小さいセル・プラグイン無しでは通った。それより前の版では、広いセル + プラグイン 4 個でも通っている)。
- クラッシュの記録: 本物のクラッシュでの有用性(わざと起こしたクラッシュと、メモリ不足のクラッシュで動くことは確認)。/GS の破損とヒープの破損の経路は、試していない。
- Crash Logger を一緒に入れたとき、どちらが記録を書くか(両方が上のフィルターを戻し合う。組み合わせで落ちないことだけ確認)。
- Animation Queue Fix(2026-10-07 に内蔵。効果は未確認)。
- 問題 21 のクラッシュが、いまも起きるか。

### 5.2 AE(1.7.104)

- **広いセル(Riverwood)での確認**(メモリ不足。小さい試験用のセル `qasmoke` では、開始・セーブ・ロード・終了まで通った)。
- 内蔵の Engine Fixes のうち入れている分(メモリ 5、修正 18、パッチ 6)の、個々の効果と長時間の動作。
- 止めている 27 個(4.3)。
- 内蔵の Bug Fixes SSE の効果そのもの。
- **目標のプラグイン(外部の DLL)**。1.7.104 用の DLL が無く、1 つも試していない。プラグインを読み込む仕組みは、確認用のプラグインで確認しただけ。
- AE 用の配布物(作っていない)。
- 1.7.104 でのユーザーの MO2 からの起動(内蔵 2 つを入れてから)。
- 1.7.104 のゲームの構造体の配置が、CommonLib の AE 用の定義とどこで違うかの全体像(分かっているのは、これまでに当たった所だけ。`docs\PROBLEMS.md` の 3 章と問題 45)。
- Engine Fixes の水のシェーダーのパッチで、戻り先を +0xE から +0xF に直したこと(6.5)の、見た目での確認。

### 5.3 LE(1.9.32)

- 目標のプラグインのうち、外部の DLL のままの 3 個(DLL が無い)。
- 内蔵した 3 つ(10.14): Crash Fixes の各修正の効果、`d3dx9_42.dll` が無い構成での Skyshim 自身のプリロード。
- セーブ、ロード、ニューゲーム、セーブの削除のメッセージが、ゲームの中で届くか(割り込みの設置は 6 か所とも `PASS`)。
- 問題 38 が、Skyshim なしでも起きるか。
- 今日(2026-10-05)の変更のあとの起動(LE のソースは変えていない。ビルドが通ることだけ確認)。
- ユーザーが確認した画面の内訳。

### 5.4 共通・そのほか

- Bug Fixes SSE の作者の許可: ユーザーから「確認が取れた、組み込んでいい」と聞いただけで、やり取りの文面はリポジトリに無い。AE 用(作者の版 10 のソースの ID を使った)も、同じ許可の範囲として扱っている。
- `SkyrimSE.exe`(1.5.97)の SHA256 は、途中までしか記録していない(`docs\PROVENANCE.md`)。
- コミットは、すべて手元だけ(GitHub への送信はユーザーが行う)。

## 6. 分かったこと(技術的な知見の要点)

### 6.1 起動と割り込み

- ローダー(`skyshim_loader.exe`)がゲームを起動して `skyshim.dll` を入れる。DLL は、実行ファイルの取り込み表を差し替える: `_initterm_e`(静的な初期化の直前 = プリロードの時点)、`_get_narrow_winmain_command_line`(WinMain の直前 = 本体の初期化)、`GetSystemMetrics`(リモートデスクトップの判定を隠す)。
- 割り込みは、「呼び出し元の関数の ID」と「呼び出し先の関数の ID」の組で持ち、実行時に呼び出し元の中から `E8`(call)を探して差し替える。版ごとのオフセットを持たずに済む。LE は固定アドレス。
- MO2 から起動するときは、ローダーを MO2 の実行ファイルに登録する。ローダーがすぐ終わると仮想ファイルシステムが閉じるので、ゲームの終了を待つ(問題 1、2)。
- リモートデスクトップの中では、1.7.104 がすぐ終了する(`GetSystemMetrics(SM_REMOTESESSION)`。問題 30)。
- Steam 版(AE)は、Steam が動いていないと起動できない(ゲームが Steam を起動して終了する)。

### 6.2 Address Library

- 1.5.97 は形式 1、1.6.x は形式 2(差分で詰めた ID とオフセットの組)。**1.7.104 は形式 5**: 96 バイトのヘッダーのあと、ID を添字にした 32 ビットのオフセットの表。CommonLib はそのままでは読めない(問題 31)。ヘッダーを 100 バイトと数えると、ID が 1 つずれる。
- 1.7.104 でも ID の体系は AE のまま。ただし、関数の中のオフセットは 1.6.1170 と違うことがある。ID が変わっている関数もある(木の反射の関数: 107551 → 527785)。
- 「関数の広がりが同じ」は、「中身が同じ」の証拠として弱い(広がりが同じでも、中の call の位置がずれていた例がある)。命令のバイト列、呼び出し先、`.pdata` の長さで確かめる。

### 6.3 SKSE プラグインの読み込み

- 構造体の配置は CommonLibSSE-NG(MIT)の `Stubs.h`、手順は SKSE のソースを読んで同じにした(コードは写していない)。SKSE の版は、1.5.97 で 2.0.20、1.7.104 で 2.2.6 と知らせる。
- プリロード: SSE Engine Fixes の「Part 2」(`d3dx9_42.dll`)の役目を、Skyshim が持つ。配布物の Engine Fixes 7.0.20 に `d3dx9_42.dll` は入っていない(「要る」という私の最初の説明は誤りだった。書庫の中身で確かめること)。
- co-save は SKSE64 と同じ形式(`'SKSE'` のヘッダー、プラグインごとの節、`'PLGN'` に有効な esp の一覧)。セーブの名前は、セーブ・ロードの引数の構造体の +0xBB0。ロードの処理の引数は、1.5.97 と 1.6.1170 が 5 個、1.7.104 が 6 個。
- 中継メモリの確保は、`VirtualQuery` が上の方向にしか範囲を返さないことに注意(問題 39)。

### 6.4 クラッシュの記録(`src\crash`)

- 上のフィルター(`SetUnhandledExceptionFilter`)で書く。**ゲームが WinMain のあとでフィルターを置き換える**ので、ベクター例外ハンドラーから例外のたびに戻す(問題 40)。
- 1 回目の例外の時点では書かない(ゲームや自分のコードが捕まえて続く例外と区別できない)。
- 値の説明は、仮想関数表の手前の RTTI からクラス名を読み、`TESForm` や `NiObjectNET` なら ID や名前を添える。ゲーム側の説明は `__try` で囲う。
- `Data\SKSE\Plugins` の `SkyrimSE.pdb`(実行ファイルと同じ GUID のもの)を読んで、ゲーム本体の関数名を出せる。
- メモリの状態(コミットの残り)を先頭に書く。メモリ不足のときは、後ろの処理が失敗しやすい。

### 6.5 Engine Fixes の内蔵(`src\enginefixes`)

- MIT ライセンスなので、ソースをそのまま取り込めた。CommonLibSSE-NG のスナップショットに、Engine Fixes が使う書き換えの関数がすでにあり、SE では名前が合わない所は 5 か所だけだった(「数日かかる」という最初の見込みは外れ)。
- 入れる時点は、元のプリロードと同じ(`_initterm_e`)。メモリの割り当ての差し替えは、ゲームが最初の割り当てをする前でなければならない。
- 同じ場所を 2 回書き換えないよう、内蔵が有効なら外部の `EngineFixes.dll` を読み飛ばす。
- AE(1.7.104): 書き換え先 131 か所を、起動中のゲームから取った実行ファイルで確かめ、11 か所を直した(`docs\BUILD.md` の 10.13)。
- **命令の位置が合っていても、C++ から読む構造体の配置が合わなければ落ちる**(問題 45)。「同じ AE」でも、版が違えば配置は違う。
- 元のソースの誤りと思われる所が 1 つある: AE の水のシェーダーのパッチが、命令の途中へ戻る(+0xE。正しくは +0xF)。Skyshim の 1.7.104 用では直した。

### 6.6 Bug Fixes SSE の内蔵(`src\bugfixes`)

- 4 つの修正だけの小さいプラグイン。作者の共通ライブラリ(約 67,000 行)は持ち込まず、CommonLib の構造体で書き直した。書き換え先、確かめるバイト列、置くコードは元のまま。
- 書き換える前に、その場所の命令が想定どおりかを確かめ、違えばその修正だけ入れない(元と同じ作り)。
- 設定ファイルが無いときは 4 つとも有効にした(元は、無いと何も入れない)。

### 6.7 自動の確認(`SKYSHIM_SELFTEST`)

- メインメニューから `coc` でゲームを始め、セーブし、ロードする。各段階がメインスレッドで実行されたことを確かめてから進む。
- 「done」だけを見ない。`SELFTEST state ...`、`PLUGIN_SAVE`、`PLUGIN_LOAD` が出ているか、`INCOMPLETE` が付いていないかを見る。
- メモリが少ないときは、小さいセルで行う(`SKYSHIM_SELFTEST_CELL=qasmoke`)。

## 7. スイッチ、環境変数、ログ

| 名前 | 働き |
|---|---|
| `noplugins.txt`(ログのフォルダ) / `SKYSHIM_NO_PLUGINS` | 外部のプラグインを読み込まない(内蔵の Engine Fixes と Bug Fixes は動く) |
| `noenginefixes.txt` / `SKYSHIM_NO_ENGINE_FIXES` | 内蔵の Engine Fixes を止める(外部の `EngineFixes.dll` があれば読み込む) |
| `nobugfixes.txt` / `SKYSHIM_NO_BUG_FIXES` | 内蔵の Bug Fixes SSE(LE では Bug Fixes v1)を止める(外部の `BugFixesSSE.dll`、LE では `BugFixPlugin.dll` があれば読み込む) |
| `noanimfix.txt` / `SKYSHIM_NO_ANIM_FIX` | LE: 内蔵の Animation Limit Crash Fix(Animation Loading Fix 1.1.0)を止める |
| `nocrashfixes.txt` / `SKYSHIM_NO_CRASH_FIXES` | LE: 内蔵の Crash Fixes v12 を止める(外部の `CrashFixPlugin.dll` があれば読み込む) |
| `noloadgamefix.txt` / `SKYSHIM_NO_LOAD_GAME_FIX` | LE: 内蔵の Load Game CTD Fix(ロード中の 1 コアへの固定)を止める(外部の `LoadGameFix.dll` があれば読み込む) |
| `diag.txt` / `SKYSHIM_DIAG` | 診断行を出す(`BUG_FIXES_DIAG` など) |
| `SKYSHIM_PLUGIN_DIR` | 追加で探すプラグインのフォルダ(MO2 を使わない確認用。`.pdb` も探す) |
| `SKYSHIM_SELFTEST`(`1` / `crash`) | 自動の確認 / わざとクラッシュさせる確認 |
| `SKYSHIM_SELFTEST_CELL` | 自動の確認の行き先のセル(既定は Riverwood) |
| `SKYSHIM_DUMP_IMAGE=<ファイル>` | 展開ずみの実行ファイルのメモリを書き出す(書き換え先を調べる用) |
| `SKYSHIM_ENGINE_FIXES_UNVERIFIED` | 1.7.104 で止めている 27 個も入れる(調査用。落ちうる) |

- ログのフォルダ: `<ドキュメント>\My Games\Skyrim Special Edition\Skyshim\`(SE と AE で共通。LE は `My Games\Skyrim\Skyshim\`)。
  - `skyshim.log`: `ENGINE_FIXES=`、`BUG_FIXES=`、`PLUGIN file=... status=...`、`PLUGINS_LOADED=`、`CRASH_LOG=`、`EXCEPTION ...`
  - `EngineFixes.log`: 内蔵の Engine Fixes が入れた修正(1 行ずつ)
  - `crash-<日時>.log`: クラッシュの記録
- 設定ファイル(ゲームの `Data\SKSE\Plugins`): `EngineFixes.toml`、`EngineFixesCustom.toml`、`EngineFixes_SNCT.ini`、`BugFixesSSE.json`。無ければ既定値。

## 8. ビルドと作業の注意

- SE/AE: `D:\vs2026\VC\Auxiliary\Build\vcvars64.bat` → `cmake --build build-se|build-ae`。LE: `vcvarsamd64_x86.bat` → `cmake --build build-le`。依存は vcpkg(`vcpkg.json`: rsm-binary-io、spdlog、xbyak、safetyhook、tbb)。
- メモリが少ないときは `-j 2`(問題 41)。CommonLib のビルドの設定を変えると、全部の作り直しになる。
- 日本語のコメントを含むソースには `/utf-8`。PowerShell のスクリプトは BOM 付き UTF-8。`cmd.exe` のバッチファイルは英数字だけ。
- Bash のヒアドキュメントに入れた Python は、`\\` が `\` に減る(`\f` や `\0` が制御文字になり、ファイルを壊した)。バックスラッシュを含む置き換えは、Edit か、スクリプトのファイルで行う。
- 自動の確認のあとは、`Saves\SkyshimSelfTest.*` と、プラグインがゲームの `Data\SKSE\Plugins` に作った ini(`po3_Tweaks.ini`、`CrashLogger.ini`)を消す。
- 道具: `tools\addrlib_lookup.ps1`(オフセット → ID)、`tools\ef_verify\`(Address Library の読み取り、書き換え先の照合、逆アセンブル。Python 3 と `llvm-objdump.exe`)。

## 9. ライセンスと出所

| もの | ライセンス | 扱い |
|---|---|---|
| Skyshim 自身 | ユーザーの独自のソース | オープンソースのライセンスは付けない |
| CommonLibSSE-NG(MIT のスナップショット) | MIT | `third_party` に含める。GPL になったあとの版からは写さない |
| SSE Engine Fixes 7.0.20 | MIT | ソースを取り込み、ライセンス文を付ける |
| Bug Fixes SSE | 表示なし | 作者の許可を得て取り込み(ユーザーが確認)。README に作者名と許可を書く |
| Crash Fixes v12(LE、meh321) | 表示なし | ユーザーの指示(2026-10-06)でソースを `le\crashfixes\src` に取り込み(ファイルは元のまま)。配布するなら、作者の許可の確認が要る(Bug Fixes SSE と同じ扱い) |
| Bug Fixes v1(LE、meh321) | 表示なし | ユーザーの指示(2026-10-06)でソースを `le\bugfixes\src` に取り込み(`plugin_header.h` だけ自作)。配布するなら、作者の許可の確認が要る |
| Animation Loading Fix 1.1.0(LE) | 表示なし | コードは写さず、同じ書き換えを `le\animfix.cpp` に書き直した |
| SKSE Plugin Preloader(LE)、Load Game CTD Fix | 表示なし / ソース無し | コードは写さず、同じ働きを自作(`le\preload.cpp`、`le\loadgamefix.cpp`) |
| Crash Logger SSE | GPL-3.0 以降 | コードは写さない。同等の機能を自作。配布物には普段は入れない |
| SSE Display Tweaks | MIT | DLL のまま同梱 |
| SKSE / SKSE64 | 独自 | 動作と配置の参照だけ。コードは写さない |
| xbyak、safetyhook、zydis、zycore、oneTBB、spdlog、fmt、rsm-binary-io | BSD-3 / BSL-1.0 / MIT / Apache-2.0 など | 静的にリンク。配布物に著作権表示を入れる |

## 10. 次にやること(案。優先の順)

1. **メモリを空けてから**(アプリを閉じる、またはページファイルを置く)、広いセルでの自動の確認をやり直す: 1.5.97(内蔵 2 つ + 目標のプラグイン)、1.7.104(内蔵 2 つ)。
2. ユーザーの MO2 での確認: 1.5.97 で内蔵 2 つを入れた状態(`skyshim.log` の `ENGINE_FIXES=PASS`、`BUG_FIXES=PASS`、`PLUGIN file=EngineFixes.dll status=skipped`)。そのあと長めに遊ぶ。
3. 1.7.104 で止めている 27 個の、構造体の配置の確認(4.3)。効果の大きいものから: FormCaching、BSLightingShaderPropertyShadowMap、PrecomputedPaths、ESLCELLLoadBug、CellInit、CalendarSkipping、DoublePerkApply。
4. 1.7.104 の「セーブの要求が行われない」の原因を調べる。
5. Animation Queue Fix(2026-10-07 に内蔵ずみ。効果の確認だけが残り)。
6. LE: 目標のプラグイン(DLL が手に入れば)、co-save、問題 38 の切り分け。
7. 問題 21 の再発の監視(クラッシュの記録が書かれるようになったので、次に起きれば経路が残る)。

## 11. 文書の所在と、古くなっている記述

- `STATUS.md`(英語の作業記録、時系列)、`docs\BUILD.md`(手順と確認の結果。10 章がプラグイン、10.10 クラッシュの記録、10.11 Engine Fixes、10.12 Bug Fixes、10.13 AE、11 章が配布物)、`docs\PROBLEMS.md`(問題 1〜45。`E:\work\work_skyrim\独自SKSE\問題.md` と同じ内容)、`docs\PROVENANCE.md`(出所)、`docs\LE.md`(LE 版の説明。組み込んだもの、使い方、確認の状態)。
- 古くなっている所(直していない):
  - `docs\BUILD.md` の 7 章: 「1.7.104 は実機で未確認」「AE 版ではメインスレッドのフックを付けない」「仮の実装の一覧」は、初期の記述のまま。いまは 1.7.104 も確認ずみで、フックも付く。
  - `docs\BUILD.md` の 10.9 の表: Engine Fixes の取り込みを「数日の作業」としているが、実際は合わない所が少なかった(同じ節の末尾に追記あり)。
  - `docs\PROBLEMS.md` の 6 章(現在の状態と残っている課題)は 2026-10-03 時点。その後の分は、8 章の末尾と、この文書にある。
  - `docs\PROBLEMS.md` で、問題 45 が問題 44 より前に置かれている(番号の順になっていない)。

---

## 12. 追記(2026-10-05 夜。「Crash Logger を入れていたのに、そのログが見られないのか」のあと)

- **Crash Logger の記録が残らなかった理由(問題 46)**: Skyshim を日本語を含むフォルダ(`独自SKSE`)に置いていたため。Crash Logger 1.25.0 は、読み込まれている DLL のパスに ASCII 以外の文字があると、記録の途中で `bad conversion` になり、136 バイトしか書かない。同じ DLL を ASCII のフォルダに置くと、Crash Logger は 502 行の完全な記録を書いた。
  - 対処: **Skyshim のフォルダは ASCII だけのパスに置く**。日本語のパスに置かれていると、`skyshim.log` に `WARNING: ... non-ASCII ...` が出る。Skyshim 自身の `crash-*.log` は影響を受けない。
  - `skyshim.pdb` を作るようにした。DLL の隣に置くと、両方の記録に Skyshim の関数名と行番号が付く。
- **メモリを空けてもらったので、保留していた広いセルの確認を行った**:
  - 1.5.97: Riverwood + 内蔵 2 つ + 外部のプラグイン 6 個(Actor Limit Fix、**Animation Queue Fix**、Crash Logger、po3 Tweaks、Scrambled Bugs、SSE Display Tweaks)で、開始・セーブ(co-save)・ロード・終了まで通った。**SE の目標の 9 個が、すべて同時に動くことを確認した**(Address Library はデータ)。問題 43 はメモリ不足と結論。
  - 1.7.104: 内蔵の Engine Fixes の **RenderPassCache で、Riverwood に入ると毎回落ちた(問題 47)**。小さいセルでは出ていなかった。1.7.104 ではこれも止めた(止めるのは 27 個)。そのあと、Riverwood で開始・セーブ・ロード・終了が 2 回とも通った。
- 5 章から外れたもの: 1.7.104 の広いセル(内蔵 2 つ + 確認用のプラグイン)、1.5.97 の広いセル + 目標のプラグイン全部、Animation Queue Fix。
- まだ残るもの: 1.7.104 での外部の目標プラグイン(1.7.104 用の DLL が無い)、止めている 27 個の配置の確認、個々の修正の効果、MO2 での確認、配布物を ASCII のパスに置いた状態での確認。

## 13. 追記(2026-10-06。外部のレビューで指摘された 3 件)

- **問題 48**: SE 用の Engine Fixes の InitializeHitDataNullPtrCrash が、別の関数(ID 44001)を書き換えていた。正しい ID は 42832。元の Engine Fixes の誤り。直して、書き換える前に命令を確かめるようにした。SE 側のほかの約 60 か所も照合し、ほかに誤りは無かった。**今日までの SE 版は、戦闘の特定の処理で落ちうる状態だった**(自動の確認では通らない処理)。
- **問題 49**: `SKSEPlugin_Load` が失敗したプラグインの受け口が残り、解放ずみのコードを呼んでいた。登録を取り消し、DLL は解放しないようにした(SE/AE/LE)。
- **問題 50**: AE 用のビルドが、1.6.629 より前の構造体の配置を使うプラグインを読み込んでいた。SKSE64 と同じ判定にした。
- 新しく分かった未解決: 1.7.104 で、メインメニューですぐ閉じると、終了時に `SkyrimSE.exe+0x1012512` でアクセス違反(Engine Fixes やプラグインと無関係)。
- 確認していないこと: LE の問題 49 の修正のゲームでの動作。

## 14. 追記(2026-10-06。2 回目のレビューの 3 件と 1 件)

- **問題 51**(LE): Papyrus のオブジェクトの参照の数え方で、2 → 1 のときの解放が抜けていた。SKSE 1.7.3 と同じ手順に直した。ゲームでの効果は未確認。
- **問題 52**(SE/AE): Papyrus のイベントの登録(MOD イベント、メニュー、キー)を、セーブに保存し、ロード・ニューゲームの前に消し、ロードで戻すようにした。1.5.97 と 1.7.104 で確認(ゲームの再起動をまたいでも戻る)。**LE は co-save が無いため未対応**。SKSE64 が書いた `.skse` の登録は読まない。
- **問題 53**: ローダーが、DLL の読み込みの待ち時間切れを成功とみなしていた。60 秒待ち、終わらなければ失敗にした(SE/AE/LE)。
- 未測定: 錬金・付呪などの画面の拡張データの処理の負荷(所持品が多いとき)。

## 15. 追記(2026-10-06。3 回目のレビューの 4 件)

- **問題 54**: クラッシュの記録の上のフィルターが、ほかの DLL のフィルターと呼び合う可能性。同じスレッドで 2 回目に入ったら抜けるようにした。
- **問題 55**(SE/AE): イベントの登録の間、受け取るオブジェクトを VM に保持させるようにした(SKSE と同じ)。セルのアンロードをまたぐ確認は未実施。
- **問題 56**(SE/AE/LE): `Substring` の長さ 0 を「末尾まで」に、`RightShift` を符号なしにした。宣言の既定値も SKSE と同じ 0 にし、SE の `.pex` を作り直した。**LE の `.pex` は作り直していない**。ゲームの中の呼び出しは未確認。
- 訂正(2026-10-06): 問題 55 の「受け取るオブジェクトの保持」は、LE には以前から実装されていた(`le\events\events.cpp` の登録時の `AddRef` と解除時の `Release`)。LE で未対応なのは、co-save による登録の保存と復元(問題 52)だけ。
- 4 回目のレビュー(`b06075b`)では、修正の差分から新しい指摘は無かった。切り出したテストで、`Substring("abcdef", 2, 0)` = `"cdef"`、`RightShift(-1, 1)` = 2147483647、`RightShift(-1, 32)` = 0、フィルターの循環の構成で記録と相手のフィルターが 1 回ずつで終わること、が確かめられた(レビュー側の確認)。ゲームの中での確認と、1.7.104 のメインメニューですぐ閉じたときの終了時のクラッシュは、引き続き未解決・未確認。
