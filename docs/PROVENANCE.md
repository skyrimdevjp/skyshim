# 出所の記録(PROVENANCE)

Phase 0(基準の固定)の記録。何を基準にしたか、コードの出所は何か、を残す。

## 基準(固定した版)

| 項目 | 固定した値 | 確認状況 |
|---|---|---|
| SkyUI-Community | `b7a24a936647e815269e34f4899e4b09768eff29` | 手元の `SkyUI-Community` の HEAD と一致 |
| Skyrim(計画書の対象) | SkyrimSE.exe 1.7.104(Steam 版) | 手元に実行ファイルあり(下の「1.7.104 の所在」を参照)。ハッシュは記録済み。動作確認は未実施 |
| Skyrim(現在の開発と確認の対象) | SkyrimSE.exe 1.5.97 | 動作確認ずみ(`STATUS.md` を参照) |
| CommonLib(MIT 版) | `e34246283a75fdd7009108476f0c646038f71f3c` | 手元の `CommonLibSSE-NG` に、このコミットが存在する |
| GPL の境界 | `cf24ab81ccff66788303295e0167132f3c9a472f` | この境界より後のコードは、取り込まない |

## 警告(停止条件: GPL の境界より後のコードの取り込み)

手元の `E:\work\work_skyrim\CommonLibSSE-NG` の HEAD(`d61bca4d...`)は、GPL の境界**より後**にある。
この作業ツリーからは、絶対にコピーしない。MIT 版のコミットを指す、切り離した worktree を使う。

    git -C CommonLibSSE-NG worktree add ../skyshim/third_party/CommonLibSSE-NG-MIT e34246283a75fdd7009108476f0c646038f71f3c

- `third_party/CommonLibSSE-NG-MIT` は、上のコミット(MIT 版)のスナップショットを、このリポジトリに含めたもの(別リポジトリへの参照は削除した)。
- SKSE64 のソースは、動作を調べるための参照だけに使う。コードはコピーしていない。
- `scripts\*.psc` と `scripts\additions\*.txt` は、自作の宣言(関数の署名だけ)。
  バニラのスクリプト(`Form.psc` など)は、このリポジトリに含めない。ビルドのときに、Creation Kit 付属のものに、自作の宣言を足して使う(`docs\BUILD.md` の「8. スクリプト(.pex)のビルド」を参照)。
- SKSE が入れる完全版の `.psc`(説明コメントを含む)は、使わない。

## 手元の環境の調査(2026-09-30)

- `E:\work\work_skyrim\skyrimSE\SkyrimSE.exe` は **1.5.97.0**(SHA256 `5666E1BD...5D12`)。`SkyrimAE\SkyrimSE.exe` も、1.5.97.0。
- 調査の時点では、1.7.104 の `SkyrimSE.exe` は、手元に無かった。Address Library は、`version-1-5-*.bin`(最大 1-5-97-0)だけで、
  `mod_se\mods\0000(system)Address Library All in One\` にあった。1.6 と 1.7 用の `versionlib`(形式 5)は無かった。
- 参照用のソース:
  - `E:\work\work_skyrim\CommonLibSSE-NG`(GPL の境界より後の HEAD。MIT 版は、worktree でだけ使う)
  - `E:\work\work_skyrim\src\SE\skse\skse64`(動作の参照だけ。コピーしない)
- この時点では、1.7.104 の動作確認(`RUNTIME_VERSION=1.7.104`)は、できなかった。判断は `STATUS.md` に記録した。

## 1.7.104 の所在(2026-09-30)

- `H:\game\steam\steamapps\common\Skyrim Special Edition\SkyrimSE.exe` = 1.7.104.0
  - SHA256 `846EFCCF0C1374D71F892907F46549560F2FCB0A75CB87A3EED438BAA0F1402F`
- その環境には、1.7.104 用の Address Library(`versionlib-1-7-104-0.bin`)は無かった(`Data\SKSE\Plugins` が空)。
  別の場所(`mod_se` の Address Library の MOD)に、`versionlib-1-7-104-0.bin` がある。
- 1.5.97 の開発用の環境: `E:\work\work_skyrim\skyrimSE`(`version-1-5-97-0.bin` あり)。

## 記録の注意

- `SkyrimSE.exe`(1.5.97)の SHA256 は、途中までしか記録していない(`5666E1BD...5D12`)。完全な値を記録するのは、未実施。
- SKSE プラグインの読み込み(`src\plugins\`、2026-10-03)の参照元。どれも、コードは写していない。
  - 構造体の配置: `third_party\CommonLibSSE-NG-MIT\include\SKSE\Impl\Stubs.h`(MIT)。
  - 手順と、メッセージを送る場所: SKSE64 2.2.6 のソース(`E:\work\work_skyrim\src\SE\skse\skse64`。ユーザーが置いたもの。1.6.1170 用)の `PluginManager.cpp`、`Hooks_Event.cpp`、`Hooks_Data.cpp`、`Hooks_SaveLoad.cpp`、`GameData.h`、`GameForms.h`。アドレスは、Address Library で ID に直して使う(`docs\BUILD.md` の 10.6)。
  - 目標のプラグインのソース(`E:\work\work_skyrim\src` の `EngineFixesSkyrim64`、`skse\po3-Tweaks`、`SKSE64Plugins`、`SSEDisplayTweaks`、`CrashLoggerSSE`。ユーザーが置いたもの): SKSE に何を求めるかの確認と、確認用のビルドだけに使う(`docs\BUILD.md` の 10.5)。

## SSE Engine Fixes の取り込み(`src\enginefixes\`、2026-10-05)

ユーザーの指示(2026-10-05): 「SSE Engine Fixes 7.0.20 と同等の機能を Skyshim に組み込む。ソースは `E:\work\work_skyrim\src\SE\EngineFixesSkyrim64` を参考にする」。
これまでの「プラグインのコードは写さない」は、SKSE、GPL のもの、ライセンスの表示が無いものの話。Engine Fixes は MIT ライセンスで、著作権表示と許諾文を付ければ取り込める。

| 項目 | 内容 |
|---|---|
| 出所 | `https://github.com/aers/EngineFixesSkyrim64` のコミット `ab19f32840ca3cf3fe8271c54b6378085e392275`(2025-09-28、`7.0.19-2-gab19f32`、`vcpkg.json` の版は 7.0.20)。手元の `E:\work\work_skyrim\src\SE\EngineFixesSkyrim64`(ユーザーが置いたもの) |
| ライセンス | MIT(`Copyright 2025 aers`)。ライセンス文を `src\enginefixes\LICENSE` に置いた。配布物にも入れる(`licenses\EngineFixes-LICENSE.txt`) |
| そのまま写したファイル | `src\fixes\*`、`src\memory\*`、`src\patches\*`、`src\warnings\*`、`src\clean_cosaves.*`(74 ファイル)。変えた所には `// Skyshim:` の注記を付けた |
| 書き直したファイル | `PCH.h`(共通ヘッダー)、`settings.h` と `settings.cpp`(元は powerof3 版 CommonLibSSE の `REX::TOML`。キーの名前と既定値は元と同じで、読み取りは自前)、`Version.h`、`enginefixes.h` と `enginefixes.cpp`(元の `main.cpp`。SKSE プラグインの公開関数の代わりに、Skyshim から呼ぶ入口にした) |
| 写したあとで変えた所 | `clean_cosaves.cpp`(boost::regex の代わりに拡張子の比較)、`fixes\double_perk_apply.h`(SKSE のタスクの代わりに Skyshim のメインスレッドの処理)、`patches\save_added_sound_categories.cpp`(SimpleIni の代わりに自前の ini の読み書き)。ほかは、ビルドを通すための最小の修正(`docs\BUILD.md` の 10.11 に一覧) |
| 対象 | Skyrim SE 1.5.97 だけ。元の AE 側のオフセット(`VAR_NUM` の 2 番目、`#ifdef SKYRIM_AE`)は 1.6.1170 用で、Skyshim の AE 用のビルドの対象(1.7.104)では確かめていないので、AE 用のビルドには入れない |
| 追加の依存(vcpkg、`vcpkg.json`) | xbyak(BSD-3-Clause)、safetyhook(BSL-1.0)と、それが使う zydis / zycore(MIT)、oneTBB(Apache-2.0。メモリの割り当てと、フォームのキャッシュのハッシュ表)。元が使う boost-regex、simpleini、toml11 は使わない |

## Bug Fixes SSE 6 の取り込み(`src\bugfixes\`、2026-10-05)

| 項目 | 内容 |
|---|---|
| 出所 | `https://github.com/KernalsEgg/SKSE64Plugins` の `BugFixesSSE`、1.5.97 用のコミット `1183d0baafd4ca50737f20716b1364b76d915b26`(2022-03-10。プラグインの版は 6)。手元の `E:\work\work_skyrim\src\SE\SKSE64Plugins`(ユーザーが置いたもの。`main` は AE 用なので、このコミットを `git archive` で取り出して読んだ) |
| ライセンス | リポジトリにライセンスの表示が無い(そのままでは写せない)。**ユーザーが作者(KernalsEgg)に確認し、「組み込んでよい」との返事を得た**(2026-10-05 に、ユーザーから聞いた。やり取りの文面は、このリポジトリには無い。ユーザーの手元に残しておくこと) |
| 取り込み方 | 4 つの修正(`SourceFiles\Fixes\*.cpp`)と、それが使う作者の共通ライブラリ(`Shared`)の一部(中継メモリ、書き換え、`ActiveEffect::ShouldDisplace`、`FindAppropriateDisplaceEffect`、`MagicTarget::VisitActiveEffects`)を、`src\bugfixes\bugfixes.cpp` の 1 ファイルに書き直した。書き換え先の ID とオフセット、書き換える前に確かめるバイト列、置くコードのバイト列、処理の流れは元のまま。ゲームの構造体は、`Shared`(約 67,000 行)を持ち込まず、CommonLibSSE-NG のものを使う |
| 元との違い | 設定ファイル(`BugFixesSSE.json`)が無いときの既定値(元は全部無効、Skyshim は全部有効)、設定の読み取り(nlohmann::json の代わりに自前)、ログ(`skyshim.log` の 1 行)。`docs\BUILD.md` の 10.12 |
| 確認 | 書き換えた命令列が、配布物の `BugFixesSSE.dll` 6 が書くものと同じことを、ゲームのメモリを読んで比べた(`docs\BUILD.md` の 10.12) |
| 配布物での表示 | `README.txt` に「Bug Fixes SSE(作者: KernalsEgg。skyshim.dll に内蔵)作者の許可を得て取り込んだもの」と書く。設定ファイル `BugFixesSSE.json`(作者のリポジトリのもの)を入れる |

## powerofthree's Tweaks の取り込み(`src\po3tweaks\`、2026-10-09)

| 項目 | 内容 |
|---|---|
| 出所 | `https://github.com/powerof3/po3-Tweaks` のコミット `c53dc8a`(2026-07-12「Fix editorID cache」。`vcpkg.json` の版は 1.16.0)。手元の `E:\work\work_skyrim\src\po3-Tweaks`(ユーザーが置いたもの。`git archive c53dc8a` で取り出した) |
| ライセンス | MIT(`Copyright (c) 2021-2026 powerofthree`)。ライセンス文を `src\po3tweaks\LICENSE` に置いた。配布物にも入れる(`licenses\po3Tweaks-LICENSE.txt`) |
| **GPL の境界** | 次のコミット `c6e8ff6`(2026-08-24「Initial 1.7.99 refactor」)から、`LICENSE` が GPL-3.0 に、`vcpkg.json` が `GPL-3.0-or-later` になった。それ以降(1.17.x)のコードは取り込まない・写さない(ユーザーの選択、2026-10-09)。上流の新しい修正は、症状だけを手がかりに自作する |
| そのまま写したファイル | `src\*.cpp`、`src\*.h`、`src\Fixes\*`、`src\Tweaks\*`、`src\Experimental\*`(`main.cpp` と VR 用の 2 ファイルを除く)。`Skyrim\Data\scripts\po3_Tweaks.pex` とそのソース。変えた所には `// Skyshim:` の注記を付けた |
| 書き直したファイル | `PCH.h`(ログ、中継メモリ、`RE::DebugNotification`)、`Version.h`、`po3tweaks.h` と `po3tweaks.cpp`(元の `main.cpp`)、`clib.h`(ClibUtil の 4 つの関数。MIT、powerof3/CLibUtil のコミット `2efbbac`) |
| 追加したもの | 中継用の `po3_Tweaks.dll`(`src\po3tweaks\forwarder`。自作) |
| 対象 | Skyrim SE 1.5.97 だけ。AE 側の ID は 1.6 用で、1.7.104 では確かめていない |
| 追加の依存(vcpkg、`vcpkg.json`) | simpleini(MIT)、boost-unordered(BSL-1.0) |

## Papyrus VM 調整の自作実装(`src\papyrusvm\`、2026-12-21)

| 項目 | 内容 |
|---|---|
| 出所 | **Skyshim 独自**。Papyrus VM の挙動改善は、公開されている MOD の説明・INI 項目名を参考に、実行ファイルの RV A と CommonLibSSE-NG-MIT の型定義だけを手がかりに実装した。**Nightfallstorm / PapyrusTweaks(GPL-3.0)のソースは master に含めない** |
| ライセンス | Skyshim 本体と同じ(第三者 MIT 取り込み部分を除き、リポジトリにライセンスファイルが無ければユーザー方針に従う)。simpleini(MIT)、xbyak(BSD)、CommonLib(MIT)に依存 |
| GPL 版の保管 | PapyrusTweaks 4.2.1 をそのまま組み込んだコミットは Git ブランチ `integrate/papyrustweaks-gpl` のみ |
| 設定 | `Data\SKSE\Plugins\SkyshimPapyrus.ini` |
| 無効化 | `Skyshim\nopapyrusvm.txt` または `SKYSHIM_NO_PAPYRUS_VM`（互換で `nopyrustweaks.txt` / `SKYSHIM_NO_PAPYRUS_TWEAKS` も可）。有効時は外部 `PapyrusTweaks.dll` を読み飛ばす |
| 現状のパッチ | フレームあたり VM op 上限、スタックダンプ待ち時間、ToggleScripts のセーブ整合、深い再帰の緩和(各ファイル先頭のコメント参照) |

## 割り込みの土台、メモリの書き出し、描画の計測(`src\hooks\`、`src\diag\`、`src\renderperf\`、2026-12-26)

| 項目 | 内容 |
|---|---|
| 出所 | **Skyshim 独自**。他者のコードは含まない |
| 割り込みの土台 | `DISPLAY_TWEAKS_SPS_PLAN.md` の 3 章から書いた。使うのは Windows の API だけ |
| 描画の計測 | `RENDER_PERF_SPEC.md` の 2.2、2.3、3 章と 5.1 の、[G](自分の逆アセンブル)と [H](MIT 版 CommonLib)の事実だけを使う。[S](SPS の調査)は使っていない。場所は 101494 +0xB2、288074 の 0x18、305885 の 0x0A、35556 +0x2DC |

## SSE Display Tweaks の内蔵(`src\displaytweaks\`、2026-12-27)

| 項目 | 内容 |
|---|---|
| 出所 | `https://github.com/SlavicPotato/SSEDisplayTweaks` のコミット `41668a7`(0.5.12)。D1 と D2 で参照したファイルの原本を、変えずに `third_party\SSEDisplayTweaks-MIT` に置いた(ビルドには使わない) |
| ライセンス | MIT、`Copyright (c) 2022 SlavicPotato`。`src\displaytweaks\LICENSE` |
| 移植したもの | 設定の項目、範囲、既定値(`settings.*` ← config.h、render.cpp、window.cpp)、メニューごとの制限(`menu_limits.h` ← events.cpp、render.cpp)、書き換える場所と、画面、表示、ウィンドウの処理(`displaytweaks.cpp` ← render.cpp、window.cpp、events.cpp、data.h)。Havok、操作、そのほか、Papyrus(`tweaks.cpp`、`havok.h`、`stubs.*` ← havok.cpp、controls.cpp、misc.cpp、papyrus.cpp、game.cpp)。変えた点は、各ファイルの先頭に書いた |
| 自作したもの | ini の読み取り、フレーム制限の待ち方(`frame_limiter.*`)、割り込みの入れ方(`src\hooks`)、休止、装置の作成のやり直し(`swap_chain.h`)、ウィンドウごとの割り込み(`window_hook.*`) |
| 追加の依存 | Xbyak(BSD-3-Clause。Engine Fixes の内蔵で使っているものと同じ)。中継コードを作るのに使う |
| 使っていないもの | `sse-build-resources`(ライセンスを確かめられない)。0.5.25 の DLL は、動作を比べる相手としてだけ使い、命令は写していない(中継コードは 0.5.12 のソースから書き、できたものを比べた) |

## Scrambled Bugs 17 の取り込み(`src\scrambledbugs\`、2026-10-09)

| 項目 | 内容 |
|---|---|
| 出所 | `https://github.com/KernalsEgg/SKSE64Plugins` の `ScrambledBugs` と `Shared`、1.5.97 用のコミット `1183d0baafd4ca50737f20716b1364b76d915b26`(2022-03-10。プラグインの版は 17)。手元の `E:\work\work_skyrim\src\SKSE64Plugins`(ユーザーが置いたもの。`main` は AE 用なので、このコミットを `git archive` で取り出した) |
| ライセンス | リポジトリにライセンスの表示が無い。**ユーザーから「作者(KernalsEgg)の許可あり」と聞いた**(2026-10-09。やり取りの文面は、このリポジトリには無い。ユーザーの手元に残しておくこと) |
| そのまま写したファイル | `ScrambledBugs\HeaderFiles`、`ScrambledBugs\SourceFiles`(`src\scrambledbugs\ScrambledBugs`)、`Shared\HeaderFiles`、`Shared\SourceFiles`(`src\kernalsegg_shared\Shared`。Actor Limit Fix と共通)、`ScrambledBugs.json`。空の `PCH.cpp` 2 つは除いた。変えた所には `// Skyshim:` の注記を付けた(`docs\BUILD.md` の 10.21、10.22) |
| 追加したもの | `src\scrambledbugs\scrambledbugs.h`、`scrambledbugs.cpp`(内蔵のプラグインとしての登録)、`src\kernalsegg_shared\skyshim_kernalsegg.cpp`、`.def`(取り込んだソースを入れる `skyshim_kernalsegg.dll`。問題 61)。どれも自作 |
| 対象 | Skyrim SE 1.5.97 だけ |
| 追加の依存(vcpkg、`vcpkg.json`) | fmt(MIT)、nlohmann-json(MIT) |
| 配布物での表示 | `README.txt` に「Scrambled Bugs(作者: KernalsEgg。skyshim.dll に内蔵)作者の許可を得て取り込んだもの」と書く。設定ファイル `ScrambledBugs.json`(作者のリポジトリのもの)を入れる |

## Actor Limit Fix 5 の取り込み(`src\actorlimitfix\`、2026-10-09)

| 項目 | 内容 |
|---|---|
| 出所 | `https://github.com/KernalsEgg/SKSE64Plugins` の `ActorLimitFix`、1.5.97 用のコミット `1183d0baafd4ca50737f20716b1364b76d915b26`(プラグインの版は 5)。手元の `E:\work\work_skyrim\src\SKSE64Plugins`(`git archive` で取り出した)。`Shared` は Scrambled Bugs と同じコミットのもの(中身が同じことを `diff -r` で確かめた) |
| ライセンス | リポジトリにライセンスの表示が無い。**ユーザーから「作者(KernalsEgg)の許可あり」と聞いた**(2026-10-09。やり取りの文面は、このリポジトリには無い) |
| そのまま写したファイル | `ActorLimitFix\HeaderFiles`、`ActorLimitFix\SourceFiles`(空の `PCH.cpp` を除く)、`ActorLimitFix.json`。変えた所(`ActorLimitFix.cpp`)には `// Skyshim:` の注記を付けた |
| 追加したもの | `src\actorlimitfix\actorlimitfix.h`、`actorlimitfix.cpp`(内蔵のプラグインとしての登録。自作) |
| 対象 | Skyrim SE 1.5.97 だけ |
| 配布物での表示 | `README.txt` に「Actor Limit Fix(作者: KernalsEgg。skyshim.dll に内蔵)作者の許可を得て取り込んだもの」と書く。設定ファイル `ActorLimitFix.json`(作者のリポジトリのもの)を入れる |

## SKSE Menu Framework の SDK の移植(2026-12-28。`docs\BUILD.md` の 10.29)

| 参照元 | 場所 | 使い方 |
|---|---|---|
| SKSE Menu Framework SDK(Thiago Kaique、MIT) | `https://github.com/Thiago099/SKSE-Menu-Framework-SDK` のコミット `b09894e79e226809b76317bc967a5582a52d245a`。手元の `D:\work\skyrim_dev\git\SKSE-Menu-Framework-SDK` | `SKSEMenuFramework.h` を直して `sdk\menuframework\include` に入れた(変更点はファイルの先頭)。元のファイル、設定ファイル、ライセンス文は `third_party\SKSE-Menu-Framework-SDK-MIT`。SDK に本体のソースは無いので、本体(`src\menuframework`)は自作。同じフォルダの `SkyshimMenuAbi.h`(ImGui の形が合うかの確認)も自作 |
| Dear ImGui 1.92.9(docking 版、Omar Cornut、MIT)の amateras の改造版 | `amateras\ext\imgui\src`(ユーザーの指示) | 変更せずに `third_party\imgui-amateras` へ写した(`cmp` で一致)。SHA-256 の先頭 16 桁: `imgui.h` 36638f3dfd9b2494、`imgui_internal.h` 6ad7b7c9f6963464、`imgui.cpp` d0aeea27a5d97247、`imgui_draw.cpp` 3ee3f9f1f4688a96、`imgui_widgets.cpp` 7c46128294e1d7a7、`imgui_tables.cpp` 37f54ee4ccec68a3、`imgui_impl_dx11.cpp` eb11494a65005e6b、`imgui_impl_win32.cpp` d6c08aaba8eae48d。`LICENSE.txt` は `E:\work\work_github\cimgui\imgui` のもの |
| Font Awesome Free の `fa-solid-900.ttf`、`fa-regular-400.ttf`、`fa-brands-400.ttf`(SIL OFL 1.1) | 元の SDK が使うものと同じ名前のフォント。手元の SexLab++ の配布物から写した | `third_party\SKSE-Menu-Framework-SDK-MIT\fonts`。配布物の `Data\SKSE\Plugins\Fonts` に入れ、`FontAwesome-LICENSE.txt` を添える |
| `SkyrimMenuFont.ttf` | 元の SDK の配布物 | 権利が分からないので、入れない。利用者が持っていれば使う |
| SKSE Menu Framework 3(LGPL 2.1) | `https://github.com/QTR-Modding/SKSE-Menu-Framework-3` | ライセンスと、公開関数の形が違うことの確認だけ。コードは使っていない |

## Skyrim LE 用(2026-10-03 から)

| 参照元 | 場所 | 使い方 |
|---|---|---|
| SKSE 1.7.3 のソース | `E:\work\work_skyrim_backup\skse_1_07_03\src\skse`(`skse`、`skse_loader`、`steam_loader`、`loader_common`) | 1.9.32.0.8 の固定アドレス(例: `call WinMain` = 0x00F56831)、クラスの配置、ローダーの仕組みの参照。ファイルは写さない |
| SKSE のライセンス文(`skse_license.txt`) | 同上 | 「Skyrim Online チームは使用禁止」の 1 文のみ。それ以外の条件は書かれていない |
| `TESV.exe` 1.9.32.0.8 | `E:\work\work_skyrim\skyrimLE\TESV.exe`(17,455,616 バイト、Steam の DRM 無し)、`H:\game\steam\steamapps\common\Skyrim\TESV.exe`(18,024,240 バイト、`.bind` あり) | 検証に使う実行ファイル。アドレスはどちらも同じ |
| SkyUI の LE 版 | ユーザーが MO2「Skyrim LE」に入れたもの(`mod_le\mods\(system)SkyUI`。リポジトリに含めない) | 画面上の動作確認(段階 L7) |
| SKSE 1.7.3 の `PluginAPI.h`、`PluginManager.cpp`、`Hooks_Data.cpp`、`Hooks_SaveLoad.cpp`、`Hooks_Event.cpp`、`GameData.h`、`GameForms.h`、`GameEvents.h` | SKSE 1.7.3 のソース(上の行) | SKSE プラグインの読み込み(`le\plugins\`)の、構造体の配置、手順、メッセージを送る場所(固定アドレス)の参照。コードは写さず、同じ配置と手順で書いた。SE/AE 版(`src\plugins\`)の配置は、`third_party\CommonLibSSE-NG-MIT\include\SKSE\Impl\Stubs.h`(MIT) |
| LE のプリローダー `d3dx9_42.dll`(240,128 バイト) | `E:\work\work_skyrim\skyrimLE\d3dx9_42.dll`(ユーザーが置いたもの。リポジトリに含めない) | 動作の確認だけ(中の文字列 `Searching for SKSE plugins that wish to preload.`、`_preload`、`\Data\SKSE\Plugins\`) |
| SKSE 1.7.3 の `Data\scripts\Source\*.psc` と `Data\scripts\*.pex` | `E:\work\work_skyrim_backup\skse_1_07_03\Data\scripts` | 関数名と引数の確認だけに使う。Skyshim の .pex は、SE 版と同じ `scripts\` の自作の宣言から、LE の Papyrus コンパイラで作る(`docs\BUILD.md` 9 章) |
| `TESV.exe` の逆アセンブル(`dumpbin /disasm`) | 作業用の一時ファイル(リポジトリに含めない) | 割り込み先の命令列の確認(SKSE の固定アドレスの前後のバイト列が、想定どおりかを見る)。`le\scaleform\extend_data.cpp` の期待バイト列は、ここから写した |
## AE 用のビルド(1.7.104)への Engine Fixes と Bug Fixes SSE の内蔵(2026-10-05)

- Engine Fixes: 同じ取り込み元(上の表)。AE 側の ID とオフセットのうち 11 か所を、1.7.104 の実行ファイルで確かめて直した(ソースに「Skyshim: AE 側は 1.7.104 用」の注記。`docs/BUILD.md` の 10.13)。
  確かめるのに使ったもの: 起動中のゲームから取った 1.7.104 と 1.5.97 の実行ファイルのメモリ(`SKYSHIM_DUMP_IMAGE`。リポジトリには含めない)、ユーザーの Address Library の MOD にある `versionlib-1-6-1170-0.bin` と `versionlib-1-7-104-0.bin`、`tools/ef_verify/` の自作のスクリプト。1.6.1170 の実行ファイルは手元に無い。
- Bug Fixes SSE: AE 側の ID とオフセットは、作者のリポジトリの `main`(AE 用、プラグインの版 10、コミット `9060187`)の `Addresses.h` と `Shared` の `Addresses.cpp` から(`EvaluateConditions` 34062、移動速度 38019 +0xA6、売買 50951、`GetValue` 15995)。修正の中身は版 6 と同じ 4 つ。ユーザーが作者から得た許可(上の表)の範囲として扱っている。

## LE 版への内蔵(2026-10-06。`docs\BUILD.md` の 10.14)

| 参照元 | 場所 | 使い方 |
|---|---|---|
| Crash Fixes v12 のソース(meh321 作。Nexus の mod 72725) | `E:\work\work_skyrim\src\LE\Crash Fixes v12 - Source-72725-12` | 14 個のヘッダーを `le\crashfixes\src\` に、そのまま取り込んだ(ユーザーの指示)。元の `main.cpp` の代わりに `le\crashfixes\crashfixes.cpp` を書いた。ソースにライセンスの表示は無い。配布する前に、作者の許可の確認が要る |
| Crash Fixes v12 の配布物 | `C:\Users\kaiser\Downloads\Crash Fixes v12 - Beta 4-72725-12.zip` | `CrashFixPlugin.ini` の値を、設定ファイルに無い項目の既定値として `crashfixes.cpp` に書いた |
| SKSE Plugin Preloader(LE 版、mod 75795 の v3)のソース | `E:\work\work_skyrim\file_se\CDT対応\LE\D3DX9_42 - Source code v3-75795-3` | 動作の確認だけ(`GetCommandLineA` の取り込み表の項目 0x0106B214 に割り込み、`<名前>_preload.txt` の `<名前>.dll` を `LoadLibrary` する)。コードは写さず、`le\preload.cpp` に同じ働きを書いた。SE 版のプリローダーのソース(`E:\work\work_skyrim\src\LE\skse64_plugin_preloader`)は、SE 版の実装(10.7)と同じ考え方であることの確認に使った |
| SKSE 1.7.3 の `Hooks_Memory.cpp` | SKSE 1.7.3 のソース(上の表) | メモリーの設定の書き換え先(0x00687E87 + 2、0x00A4E6BE + 1)、上限、`SKSE.ini` の項目名。コードは写さず、`le\preload.cpp` に書いた |
| Load Game CTD Fix(mod 85443)の配布物 | `C:\Users\kaiser\Downloads\Load Game CTD Fix-85443-1 (1).zip` | DLL の名前(`LoadGameFix.dll`)の確認だけ。ソースは無い。働きは、ユーザーが指示した作り(ロードの間だけ 1 コアに固定)で `le\loadgamefix.cpp` に書いた |
| Bug Fixes v1 のソース(meh321 作。Nexus の mod 76747) | `E:\work\work_skyrim\file_se\CDT対応\LE\Bug Fixes v1 - Source-76747-1` | 7 個のヘッダーを `le\bugfixes\src\` に、そのまま取り込んだ(ユーザーの指示)。元に無い `plugin_header.h` は自作。ソースにライセンスの表示は無い。配布する前に、作者の許可の確認が要る |
| Bug Fixes v1 の配布物 | `E:\work\work_skyrim\file_se\CDT対応\LE\Bug Fixes v1-76747-1.zip` | `BugFixPlugin.ini` の値を、設定ファイルに無い項目の既定値として `bugfixes.cpp` に書いた。DLL の名前 `BugFixPlugin.dll` |
| Animation Loading Fix 1.1.0 のソース(mod 98204。Animation Limit Crash Fix を含む) | `E:\work\work_skyrim\file_se\CDT対応\LE\main.cpp`(同じフォルダの `AnimationLoadingFix 1.1.0 - source-98204-1-1-0-1563692722.7z` と同じもの) | 書き換え先(0x00BE6CB8、QueuedPlayer の仮想関数表 0x0107A90C の 0x13 番、0x00651232 の call)と処理の流れ。元は SKSE と別のプラグインの枠組みに依存するので、取り込まずに `le\animfix.cpp` に書き直した。プレイヤーの位置 0x01B2E8E4 は SKSE 1.7.3 の `GameAPI.cpp` の `g_thePlayer` |
| mimalloc 3.2.8(Microsoft、MIT)と oneTBB 2022.3.0 の tbbmalloc(Intel、Apache-2.0) | vcpkg で `build-le\deps` に入れた 32 ビットの静的ライブラリ | LE の割り当ての切り替え(`le\crashfixes\heap_backend.cpp`)にリンクする。ソースは写していない。配布するなら、両方のライセンスの表示を同梱する |
| Animation Queue Fix 1.0.2(Ersh、GPL-3.0 に mod 向けの例外。`E:\work\work_skyrim\src\SE\AnimationQueueFix`、GitHub ersh1/AnimationQueueFix のコミット 26b5f0f) | コードは写していない。働きと書き換え先(ID と +0x2B、+0x14 のロック)を確かめて、`src\animqueuefix` に自作した(`docs\BUILD.md` の 10.18) |
