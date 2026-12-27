## Skyshim に内蔵したもの

| 項目 | 内蔵したもの |
| :-- | :-- |
| SKSE64 | Skyshim 本体が代わりに動く。ローダー、プラグインの読み込み、SKSE と同じ時点でのメッセージ、co-save(`.skse`)、SkyUI と SexLab が使う Papyrus 関数、Scaleform への注入。SKSE の関数をすべてそろえたわけではない |
| Engine Fixes Preloader | Skyshim が `<名前>_preload.txt` を見てプリロードする。`d3dx9_42.dll` は不要 |
| SSE Engine Fixes 7.0.20 | ソース(MIT)を [src/enginefixes](src/enginefixes) に取り込んだ。外部の `EngineFixes.dll` は読み飛ばす |
| Bug Fixes SSE 6 | ソースを [src/bugfixes](src/bugfixes) に取り込んだ(作者の許可あり)。外部の DLL は読み飛ばす |
| powerofthree's Tweaks 1.16.0 | MIT の最後の版(コミット `c53dc8a`)のソースを [src/po3tweaks](src/po3tweaks) に取り込んだ。1.17 以降は GPL なので取り込まない。外部の `po3_Tweaks.dll` は読み飛ばす。ほかの MOD が EditorID を引けるように、中継用の `po3_Tweaks.dll` を `skyshim.dll` と同じフォルダに置く。1.5.97 だけ |
| Scrambled Bugs 17 | ソースを [src/scrambledbugs](src/scrambledbugs) に取り込んだ(作者の許可あり)。Skyshim の中のプラグインとして、DLL のときと同じ手順で読み込むので、セーブへの保存(co-save)も同じ。外部の `ScrambledBugs.dll` は読み飛ばす。1.5.97 だけ |
| Actor Limit Fix 5 | ソースを [src/actorlimitfix](src/actorlimitfix) に取り込んだ(作者の許可あり)。Scrambled Bugs と同じ形で読み込む。外部の `ActorLimitFix.dll` は読み飛ばす。1.5.97 だけ |
| Crash Logger | GPL なのでコードは写さず、同じ働きを [src/crash](src/crash) に自作した。ログは `Skyshim\crash-<日時>.log` |
| Animation Queue Fix | これも GPL なので [src/animqueuefix](src/animqueuefix) に自作した。外部の DLL は読み飛ばす |
| SKSE Menu Framework(v1 の SDK) | SDK(MIT)の API を [sdk/menuframework](sdk/menuframework) に移植した。SDK に本体のソースは無いので、画面を出す側は [src/menuframework](src/menuframework) に自作した。ImGui は amateras の 1.92.9 で、`skyshim.dll` と同じフォルダに置く `skyshim_menuframework.dll` に入っている。元の SDK でビルドしたプラグインは、ビルドし直す必要がある。v3 用のプラグインには対応していない。1.5.97 だけ |

Scrambled Bugs と Actor Limit Fix が使う作者の共通ライブラリ(Shared)は [src/kernalsegg_shared](src/kernalsegg_shared) にあり、元の DLL と同じく、プラグインごとに別にビルドしています。この 2 つは、`skyshim.dll` と同じフォルダに置く `skyshim_kernalsegg.dll` に入っています(DLL の読み込みの時点で Address Library を開くので、MO2 の仮想フォルダが働いてから読み込む必要があるため。docs/PROBLEMS.md の問題 61)。

AE(1.7.104)では、Engine Fixes の修正のうち構造体のメンバーを読む 26 個をまだ入れていません。powerofthree's Tweaks、Scrambled Bugs、Actor Limit Fix も AE には内蔵していません(AE では外部の DLL を読み込みます)。1.5.97 にはこれらの制限はありません。

## まだ入れていないもの

| 項目 | いまの状態 |
| :-- | :-- |
| Address Library | データのファイルなので内蔵の対象外。配布物にも入れておらず、別に入れる必要がある |
| SSE Display Tweaks | 別の DLL のまま配布物に入れている。内蔵版も入っているが、既定では無効(実機での確認が残っている) |

内蔵したプラグインは、1.5.97 で、ゲームの開始・セーブ・ロードまで通ることを自動の確認で確かめています。どのプラグインについても、ゲームの中で修正がちゃんと効いているかは、まだ確かめていません。
