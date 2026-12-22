# 内蔵 papyrusvm（Papyrus VM 調整）

Skyshim 本体にリンクされる自作モジュール。Nightfallstorm / PapyrusTweaks（GPL）のソースは含まない。

## 対応ランタイム

- **Skyrim SE 1.5.97 のみ**（`SKSE::RUNTIME_SSE_1_5_97`）
- **AE / VR は非対応**（実機検証とバイト署名が終わるまでインストール自体を拒否）

## 設定

`Data/SKSE/Plugins/SkyshimPapyrus.ini`

| キー | 意味 |
|------|------|
| `iMaxOpsPerFrame` | 0=無効。100=**パッチなし（バニラ等価）**。1–99 は読込後 **100 に正規化**。101–2000=有効 |
| `iStackDumpTimeoutMS` | -1=バニラ、0=無効、**5000=パッチなし（バニラ等価）**、その他 1–50000000 |
| `bFixToggleScriptsCommand` | **未検証のため INI true でも無視** |
| `bFixRecursionOverflow` | **未検証のため INI true でも無視** |
| `bPreferExternalPapyrusTweaks` | true かつ `PapyrusTweaks.dll` があるとき内蔵パッチを適用しない |

読込時に **適用値へ正規化**し、保存可能な場合は INI に書き戻す。`SI_FILE` かつファイル実在時はアクセス拒否等として **上書きしない**。

## 外部 `PapyrusTweaks.dll`（第5〜6回）

- `bPreferExternalPapyrusTweaks=true` かつ DLL 存在時、内蔵 max_ops / stack_dump を適用しない
- 内蔵が **コミット済み Applied** のパッチを持つとき、実行時に外部 DLL のロードをスキップ（`SetSkipped`）
- **`ShouldSkipExternalPapyrusTweaks()`** は **コミット後のスナップショットのみ**参照（未コミット時は常に false）
- `runtime.cpp` のスキップ判定は **`Install` の戻り値に依存しない**
- コミット後の `SkyshimPapyrus.log` 作成失敗・例外でもスナップショットは変わらず、重複パッチや FAILED への降格をしない

無効化: `nopapyrusvm.txt` / `SKYSHIM_NO_PAPYRUS_VM`（互換で `nopyrustweaks.txt` 等も可）。

## max_ops 実装（承認済み・27B）

| 上限 | 方式 |
|------|------|
| 0 / 100（および 1–99→100） | パッチなし |
| 101–127 | 19 バイト列の **cmp imm8 のみ**変更 |
| 128–2000 | **27 バイト cave**：`inc r14d` / `cmp r14d,imm32` / `mov r8d,10760` / `jb rel32→loopHead` / `jmp rel32→loopExit`（**汎用レジスタ非使用**） |

パッチサイトは `E9 rel32` + NOP で cave へ。全 rel32 は Prepare で範囲検証・逆算検証。トランポリンは **128 以上のときのみ**確保。既定 INI は **500**（実機性能で妥当性を評価する想定）。

## stack_dump_timeout 実装（承認済み・5B）

- `0x05` + imm32 LE の固定 5 バイト（`stack_dump_codegen`）
- **5000 ms はパッチしない**（バニラ `add eax,5000` のまま）

## パッチ安全機構

- Validate → Prepare → Apply → Verify → **Commit** → コミット後ログ
- 書込は **単一ページ内**（`SpanFitsSinglePage`）
- `WriteSpan` は `WriteIntent`（Install/Rollback）と `WriteFailure` で失敗種別を区別
- 書込前に `VirtualQuery.Protect`（修飾フラグ含む生値）を保存し、ロールバックで **元バイト + 元保護**を復元・検証
- 復元不能時 `UnrecoverablePatchState` → `HaltIfUnrecoverablePatchState`（`TerminateProcess`、失敗時 `ExitProcess`、さらに `Sleep` ループ）
- 異常判定は `patch_write_policy::ApplyOutcome` の列挙型ベース（文字列ラベル比較に依存しない）

## 自動試験

```cmd
skyshim\build-se-local.bat
skyshim\build-se\papyrusvm_codegen_test.exe
skyshim\build-se\papyrusvm_post_commit_test.exe
skyshim\build-se\papyrusvm_patch_memory_test.exe
skyshim\build-se\papyrusvm_patch_memory_fault_test.exe
```

| 試験 | 主な内容 | 第5回 | 第6回（2026-12-22 ローカル） |
|------|----------|-------|------------------------------|
| codegen | 有効値・27B cave・rel32・5B timeout・`BuildPatchSiteJmp` null 拒否・500 の 27B golden | PASS | **PASS** |
| post_commit | Commit スナップショット、未コミット skip=false、ログ失敗模擬、擬似 rollback 報告 | PASS | **PASS** |
| patch_memory | 単一ページ・保護保存/復元・Rollback | PASS | **PASS** |
| patch_memory_fault | 注入 VP/Flush/verify 失敗、本体 `WriteSpan`+`ApplyOutcome` | — | **PASS** |
| SE ビルド | `build-se-local.bat` | PASS | **PASS** |

**復元不能プロセス停止**そのものは `TerminateProcess` のため別プロセス自動試験は未実装。`ApplyOutcome` による `UnrecoverablePatchState` 設定は fault 試験でカバー。

## 実機試験（第6回 §6）

**未実施 — PASS 扱い禁止**（開発環境に SE 1.5.97 実機がないため）。

| # | 内容 | 状態 |
|---|------|------|
| 1 | 全機能 OFF 起動 | 未実施 |
| 2 | MaxOps のみ ON | 未実施 |
| 3 | StackDump のみ ON | 未実施 |
| 4 | 両方 ON（例: 500 / 15000） | 未実施 |
| 5 | セーブ・ロード・短時間プレイ | 未実施 |
| 6 | `bPreferExternalPapyrusTweaks` と外部 DLL 優先 | 未実施 |
| 7 | 旧 INI の未検証機能 true が無視されること | 未実施 |
| 8 | MaxOps 100/200/500/1000 性能（フレーム P50/P95/P99、VM 時間、スクリプト量） | 未実施 |

### ユーザー側手順（実機）

1. MO2 等で本ブランチの `skyshim.dll`、SKSE、Address Library（1.5.97）を配置
2. `Data/SKSE/Plugins/SkyshimPapyrus.ini` をケースごとに編集（全 0/無効、max のみ、stack のみ、両方）
3. 起動 → `Skyshim.log` / `SkyshimPapyrus.log` で `PAPYRUS_VM=` 行を確認
4. セーブスロットでセーブ・ロード
5. 外部 DLL ケース: `PapyrusTweaks.dll` の有無と `bPreferExternalPapyrusTweaks`
6. 性能: 同一セーブ・同一地点で Display Tweaks 等のフレーム計測と、可能なら Papyrus プロファイラで MaxOps を 100/200/500/1000 と比較

結果は上表と本節に日付付きで追記すること。